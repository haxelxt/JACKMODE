#include "audio/Wasapi.h"
#include "audio/Output.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ks.h>
#include <ksmedia.h>
#include <avrt.h>
#include <wrl/client.h>
#include <algorithm>
#include <functiondiscoverykeys_devpkey.h>
#include "audio/Live.h"
#include "audio/LiveQueue.h"
#include <memory>
#include <stdexcept>
#include <cstdio>

namespace mono {
namespace {
using Microsoft::WRL::ComPtr;
static_assert(std::atomic<Request>::is_always_lock_free);
static_assert(sizeof(Frame) == 2 * sizeof(float));

void check(HRESULT hr) {
    if (FAILED(hr)) {
        char message[128];
        std::snprintf(message, sizeof(message), "Errore WASAPI 0x%08lX. Verifica le cuffie stereo predefinite.", static_cast<unsigned long>(hr));
        throw std::runtime_error(message);
    }
}
struct Apartment {
    explicit Apartment(DWORD kind = COINIT_MULTITHREADED) { check(CoInitializeEx(nullptr, kind)); }
    ~Apartment() { CoUninitialize(); }
};
struct AudioPriority {
    DWORD index{};
    HANDLE task = AvSetMmThreadCharacteristicsW(L"Audio", &index);
    ~AudioPriority() { if (task) AvRevertMmThreadCharacteristics(task); }
};

ComPtr<IMMDeviceEnumerator> enumerator() {
    ComPtr<IMMDeviceEnumerator> devices;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)));
    return devices;
}

ComPtr<IMMDevice> defaultOutput(const ComPtr<IMMDeviceEnumerator>& devices) {
    ComPtr<IMMDevice> device;
    check(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device));
    return device;
}

Endpoint describe(IMMDevice* device) {
    LPWSTR raw = nullptr;
    check(device->GetId(&raw));
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> id(raw, CoTaskMemFree);
    ComPtr<IPropertyStore> props;
    check(device->OpenPropertyStore(STGM_READ, &props));
    PROPVARIANT value{};
    check(props->GetValue(PKEY_Device_FriendlyName, &value));
    Endpoint result{raw, value.vt == VT_LPWSTR ? value.pwszVal : L"Uscita audio"};
    PropVariantClear(&value);
    return result;
}

struct Output {
    std::unique_ptr<void, decltype(&CloseHandle)> event{CreateEventW(nullptr, FALSE, FALSE, nullptr), CloseHandle};
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> sink;
    UINT32 capacity{};
    WORD channels{};
    Output(IMMDevice* device, unsigned rate) {
        if (!event) throw std::runtime_error("Evento audio non disponibile.");
        check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                               reinterpret_cast<void**>(client.GetAddressOf())));
        WAVEFORMATEX* mix = nullptr;
        check(client->GetMixFormat(&mix));
        std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> format(mix, CoTaskMemFree);
        channels = mix->nChannels;
        const DWORD mask = mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE && mix->cbSize >= 22
            ? reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix)->dwChannelMask : 0;
        if (!frontPair(channels, mask))
            throw std::runtime_error("Manca una coppia frontale sinistra/destra riconoscibile.");
        WAVEFORMATEXTENSIBLE stream{};
        const WORD stride = static_cast<WORD>(channels * sizeof(float));
        stream.Format = {WAVE_FORMAT_EXTENSIBLE, channels, rate, rate * stride, stride, 32, 22};
        stream.Samples.wValidBitsPerSample = 32;
        stream.dwChannelMask = mask ? mask : 3;
        stream.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY | AUDCLNT_STREAMFLAGS_NOPERSIST;
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &stream.Format, nullptr));
        check(client->SetEventHandle(event.get()));
        check(client->GetService(IID_PPV_ARGS(&sink)));
        check(client->GetBufferSize(&capacity));
    }
};

struct Source {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> packets;
    unsigned rate;
    std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> format{nullptr, CoTaskMemFree};
    explicit Source(IMMDevice* device) {
        check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client));
        WAVEFORMATEX* mix = nullptr;
        check(client->GetMixFormat(&mix));
        format.reset(mix);
        rate = mix->nSamplesPerSec;
        bool floating = mix->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
        if (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE && mix->cbSize >= 22) {
            auto* ext = reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix);
            floating = ext->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT &&
                       frontPair(mix->nChannels, ext->dwChannelMask);
        }
        if (mix->nChannels != 2 || !floating || mix->wBitsPerSample != 32 || mix->nBlockAlign != 8 ||
            (rate != 44100 && rate != 48000))
            throw std::runtime_error("Scegli una sorgente stereo a 44,1 o 48 kHz.");
    }
    void prepare() {
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK,
                                 500000, 0, format.get(), nullptr));
        check(client->GetService(IID_PPV_ARGS(&packets)));
    }
    void drain(LiveQueue& queue) {
        for (int i = 0; i < 32; ++i) {
            UINT32 count = 0;
            check(packets->GetNextPacketSize(&count));
            if (!count) return;
            BYTE* bytes = nullptr;
            DWORD flags = 0;
            check(packets->GetBuffer(&bytes, &count, &flags, nullptr, nullptr));
            if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) queue.reset();
            const auto* samples = reinterpret_cast<const float*>(bytes);
            for (UINT32 j = 0; j < count; ++j) {
                if (flags & AUDCLNT_BUFFERFLAGS_SILENT) queue.push({});
                else queue.push({samples[2*j], samples[2*j+1]});
            }
            check(packets->ReleaseBuffer(count));
        }
    }
};

void route(const Endpoint& source, const Endpoint& target, Settings settings,
           const PlaybackControl* control, std::atomic<LiveState>* state) {
    Apartment apartment;
    auto devices = enumerator();
    auto headphones = defaultOutput(devices);
    if (target.id.empty() || target.id != describe(headphones.Get()).id)
        throw std::runtime_error("Uscita cambiata. Premi Aggiorna e verifica le cuffie.");
    ComPtr<IMMDevice> monitor;
    check(devices->GetDevice(source.id.c_str(), &monitor));
    if (describe(monitor.Get()).id == target.id)
        throw std::runtime_error("Sorgente e cuffie devono essere dispositivi diversi.");
    Source in(monitor.Get());
    in.prepare();
    Output out(headphones.Get(), in.rate);
    if (!control) return;
    if (out.capacity > 4096) throw std::runtime_error("Buffer troppo grande per la modalita' dal vivo.");
    settings.trim = unity;
    Engine engine(in.rate, settings);
    LiveQueue queue(in.rate);
    std::vector<Frame> scratch(out.capacity);
    auto* monitorStats = control->monitor;
    if (monitorStats) monitorStats->output = target.name;
    AudioPriority priority;
    BYTE* initial = nullptr;
    check(out.sink->GetBuffer(out.capacity, &initial));
    check(out.sink->ReleaseBuffer(out.capacity, AUDCLNT_BUFFERFLAGS_SILENT));
    check(in.client->Start());
    check(out.client->Start());
    if (monitorStats) monitorStats->begin(in.rate, out.capacity, out.channels, priority.task != nullptr);
    state->store(LiveState::waiting);
    unsigned hold = 0;
    unsigned fade = in.rate / 100;
    for (;;) {
        if (WaitForSingleObject(out.event.get(), 2000) != WAIT_OBJECT_0)
            throw std::runtime_error("Uscita scollegata o non disponibile.");
        UINT32 padding = 0;
        check(out.client->GetCurrentPadding(&padding));
        const bool stop = control->apply(engine, settings.intensity) == Request::stop;
        if (monitorStats && !padding && !stop) ++monitorStats->emptyEvents;
        if (stop && !fade) {
            if (!padding) break;
            continue;
        }
        in.drain(queue);
        UINT32 count = out.capacity - padding;
        if (stop) count = std::min(count, static_cast<UINT32>(fade));
        if (!count) continue;
        auto frames = std::span(scratch).first(count);
        queue.render(engine, frames, stop ? fade : SIZE_MAX);
        if (stop) fade -= count;
        hold = hold > count ? hold - count : 0;
        for (auto f : frames)
            if (std::abs(f.left) > 1e-6f || std::abs(f.right) > 1e-6f) { hold = in.rate / 2; break; }
        BYTE* dest = nullptr;
        check(out.sink->GetBuffer(count, &dest));
        writeFront(frames, reinterpret_cast<float*>(dest), out.channels);
        check(out.sink->ReleaseBuffer(count, 0));
        if (monitorStats) monitorStats->report(engine.analysis(), count);
        state->store(hold ? LiveState::signal : LiveState::waiting);
    }
    check(out.client->Stop());
    check(in.client->Stop());
}
}

Routes enumerateRoutes() {
    Apartment apartment(COINIT_APARTMENTTHREADED);
    auto devices = enumerator();
    Routes routes{describe(defaultOutput(devices).Get()), {}};
    ComPtr<IMMDeviceCollection> collection;
    check(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection));
    UINT total = 0;
    check(collection->GetCount(&total));
    for (UINT i = 0; i < total; ++i) {
        try {
            ComPtr<IMMDevice> device;
            check(collection->Item(i, &device));
            auto endpoint = describe(device.Get());
            if (endpoint.id == routes.output.id) continue;
            Source validate(device.Get());
            routes.inputs.push_back(endpoint);
        } catch (const std::runtime_error&) {
            // Unsupported format or disconnected during enumeration.
        }
    }
    return routes;
}

void live(const Endpoint& source, const Endpoint& target, Settings settings,
          const PlaybackControl& control, std::atomic<LiveState>& state) {
    route(source, target, settings, &control, &state);
}

void checkRoute(const Endpoint& source, const Endpoint& target) {
    route(source, target, {}, nullptr, nullptr);
}

PlaybackStats play(const Clip& clip, Settings settings, const PlaybackControl& control) {
    Apartment apartment;
    auto devices = enumerator();
    auto device = defaultOutput(devices);
    Output out(device.Get(), clip.rate);
    auto* monitor = control.monitor;
    if (monitor) {
        try { monitor->output = describe(device.Get()).name; }
        catch (const std::runtime_error&) { monitor->output = L"Uscita predefinita"; }
    }
    auto& [event, client, sink, capacity, channels] = out;
    std::vector<Frame> scratch(capacity);
    Engine engine(clip.rate, settings);
    size_t cursor = 0, end = clip.frames.size();
    AudioPriority priority;
    PlaybackStats stats{capacity, channels, 0, priority.task != nullptr};
    auto submit = [&](UINT32 available) {
        if (control.apply(engine, settings.intensity) == Request::stop)
            end = std::min(end, cursor + clip.rate / 100);
        const auto count = static_cast<UINT32>(std::min<size_t>(available, end - cursor));
        if (!count) return;
        std::copy_n(clip.frames.data() + cursor, count, scratch.data());
        engine.process(std::span(scratch).first(count), end - cursor);
        BYTE* dest = nullptr;
        check(sink->GetBuffer(count, &dest));
        writeFront(std::span(scratch).first(count), reinterpret_cast<float*>(dest), channels);
        check(sink->ReleaseBuffer(count, 0));
        if (monitor) monitor->report(engine.analysis(), count);
        cursor += count;
    };
    submit(capacity);
    check(client->Start());
    if (monitor) monitor->begin(clip.rate, capacity, channels, stats.mmcss);
    for (;;) {
        if (WaitForSingleObject(event.get(), 2000) != WAIT_OBJECT_0)
            throw std::runtime_error("Il dispositivo non risponde. Riproduzione interrotta.");
        UINT32 padding = 0;
        check(client->GetCurrentPadding(&padding));
        if (cursor == end && !padding) break;
        if (!padding && cursor < end) {
            ++stats.emptyEvents;
            if (monitor) monitor->emptyEvents.store(stats.emptyEvents, std::memory_order_relaxed);
        }
        submit(capacity - padding);
    }
    check(client->Stop());
    return stats;
}
}
