#include "ui/Player.h"
#include "ui/View.h"
#include "audio/Live.h"
#ifdef MONOSPACE_UI_TEST
#include "audio/LiveQueue.h"
#include <chrono>
#endif
#include "calibration/Demo.h"
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <thread>
#include <format>
#include <cmath>
#include <algorithm>
#include <string>
#include <string_view>
#include <stdexcept>

#ifdef _MSC_VER
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace mono {
namespace {
constexpr UINT completed = WM_APP + 1;
static_assert(ID_MODE_LAST - ID_REF + 1 == modes.size());
constexpr float levels[]{.1f, .25f, .5f, .75f, 1.f};
constexpr const wchar_t* names[]{L"Reference Mono", L"Spectral Encoding", L"Head Shadow", L"Stanza", L"Static", L"CROS", L"Hybrid Stereo"};
constexpr const wchar_t* descriptions[]{
    L"Media stereo con protezione dalle cancellazioni in controfase.",
    L"Attenua i 3,2 kHz quando prevale il lato opposto.",
    L"Riduce gli acuti quando prevale il lato opposto.",
    L"Simula le prime riflessioni di una stanza.",
    L"Applica un EQ fisso a 3,2 kHz sul lato opposto.",
    L"Dà più peso al lato opposto quando lì il suono è più forte.",
    L"Mix CROS e canale diretto. Regola volumi e acuti nella scheda Hybrid."
};
struct HybridOption {
    int id;
    const wchar_t* label;
    std::atomic<float> PlaybackControl::*field;
    float initial;
};
constexpr HybridOption hybridOptions[]{
    {ID_MIX_LEVEL, L"Volume mix", &PlaybackControl::mixLevel, HybridSettings{}.mixLevel},
    {ID_DIRECT_LEVEL, L"Volume diretto", &PlaybackControl::directLevel, HybridSettings{}.directLevel},
    {ID_MIX_CUT, L"Riduzione acuti mix", &PlaybackControl::mixCut, HybridSettings{}.mixCut},
    {ID_DIRECT_CUT, L"Riduzione acuti diretti", &PlaybackControl::directCut, HybridSettings{}.directCut}
};
static_assert(std::size(names) == modes.size() && std::size(descriptions) == modes.size());
constexpr auto demoName = L"Demo  ·  9 secondi";
enum class Phase { idle, opening, matching, playing, waiting, signal, stopping, failed };

std::wstring percent(float v) { return std::to_wstring(std::lround(100*v)) + L" %"; }
std::wstring messageText(const std::string& error) {
    std::wstring result(error.size(), L'\0');
    result.resize(MultiByteToWideChar(CP_ACP, 0, error.data(), static_cast<int>(error.size()),
                                     result.data(), static_cast<int>(result.size())));
    return result;
}

struct Player {
    View view;
    PlaybackMonitor monitor;
    std::filesystem::path source;
    PlaybackControl control{Request::reference, .25f, &monitor};
    std::string error;
    bool closing{};
    bool streaming{};
    bool match{};
    bool reported{};
    Phase phase{};
    std::atomic<bool> analyzing{};
    std::wstring badge, liveName;
    Routes routes;
    std::atomic<LiveState> status{LiveState::starting};
    decltype(&live) runLive = live;
    decltype(&play) runLocal = play;
    bool (*confirm)(HWND, const wchar_t*) = [](HWND owner, const wchar_t* text) {
        return MessageBoxW(owner, text, L"Attiva elaborazione",
                           MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    };
    std::jthread worker;

    int mode(HWND dialog) const {
        for (int id = ID_REF; id <= ID_MODE_LAST; ++id)
            if (IsDlgButtonChecked(dialog, id)) return id - ID_REF;
        return 0;
    }

    std::wstring localName() const {
        return source.empty() ? demoName : source.filename().wstring();
    }

    void resetHybrid(HWND dialog) {
        for (auto& option : hybridOptions) {
            (control.*option.field).store(option.initial);
            SendDlgItemMessageW(dialog, option.id, CB_SETCURSEL, std::lround(option.initial * 20), 0);
        }
    }

    void showHybrid(HWND dialog) const {
        const bool right = IsDlgButtonChecked(dialog, ID_RIGHT) != 0;
        const bool selected = IsDlgButtonChecked(dialog, ID_HYBRID) != 0;
        SetDlgItemTextW(dialog, ID_MIX_TITLE, right ? L"Destro  ·  Mix CROS" : L"Sinistro  ·  Mix CROS");
        SetDlgItemTextW(dialog, ID_DIRECT_TITLE, right ? L"Sinistro  ·  Diretto" : L"Destro  ·  Diretto");
        SetDlgItemTextW(dialog, ID_HYBRID_NOTE, selected ?
            L"Hybrid Stereo selezionata. I due volumi sono percentuali del volume generale." :
            L"Queste regolazioni valgono solo per Hybrid Stereo. Il volume generale resta invariato.");
        SetDlgItemTextW(dialog, ID_USE_HYBRID, selected ? L"Torna ai controlli" : L"Usa Hybrid Stereo");
    }

    void change(Phase next, Tone tone, const wchar_t* title, const std::wstring& text) {
        phase = next;
        badge = title;
        view.status(tone, badge, text);
        view.log((tone == Tone::error ? L"Errore  ·  " : L"") + text);
    }

    void renderDetails(HWND dialog) {
        if (view.page() != ID_STATE && view.page() != ID_DEBUG) return;
        const bool running = worker.joinable();
        const bool started = monitor.started.load(std::memory_order_acquire);
        const bool liveNow = running && streaming;
        const auto frames = monitor.frames.load();
        if (view.page() == ID_STATE) {
            const bool applied = running && started;
            const auto selected = applied ? static_cast<int>(monitor.mode.load()) : mode(dialog);
            const auto gain = applied ? monitor.volume.load() : control.volume.load();
            const auto rms = liveNow ? L"Escluso dal vivo" :
                (running ? match : IsDlgButtonChecked(dialog, ID_MATCH) != 0)
                    ? (applied ? L"Attivo" : L"Selezionato") : L"Disattivato";
            view.details({
                L"Percorso audio",
                L"Sessione", badge,
                L"Flusso", !running ? L"Nessun flusso" : streaming ? L"WASAPI · Loopback" :
                    source.empty() ? L"Demo interna" : L"File WAV",
                L"Sorgente", !running ? L"—" : streaming ? liveName : localName(),
                L"Uscita", applied ? monitor.output : L"—",
                L"Orecchio del mix", IsDlgButtonChecked(dialog, ID_RIGHT) ? L"Destro" : L"Sinistro",
                applied ? L"Elaborazione in corso" : L"Impostazioni selezionate",
                L"Modalità", names[selected],
                L"Volume di MonoSpace", percent(gain),
                L"Pareggio RMS", rms,
                L"Protezione dalla controfase", applied ? L"Automatica" : L"Inattiva",
                L"Filtro DC e limitatore", applied ? L"Attivi" : L"Inattivi"
            });
        } else {
            const auto correlation = monitor.correlation.load();
            const auto dominance = monitor.dominance.load();
            const auto rescue = monitor.rescue.load();
            view.meters(correlation, dominance, rescue);
            const auto time = started ? std::format(L"{:.2f} s", static_cast<double>(frames) / monitor.rate) : L"—";
            view.details({
                L"WASAPI",
                L"Frequenza del flusso", started ? std::to_wstring(monitor.rate) + L" Hz" : L"—",
                L"Canali in uscita", started ? std::to_wstring(monitor.channels) : L"—",
                L"Buffer di uscita", started ? std::format(L"{} frame  ·  {:.1f} ms",
                    monitor.capacity, 1000. * monitor.capacity / monitor.rate) : L"—",
                L"Priorità MMCSS", !started ? L"—" : monitor.mmcss ? L"Audio" : L"Non acquisita",
                L"Eventi con buffer vuoto", started ? std::to_wstring(monitor.emptyEvents.load()) : L"—",
                !started ? L"Analisi DSP" : running ? L"Analisi DSP in tempo reale" : L"Ultima sessione DSP",
                L"Frame inviati", started ? std::to_wstring(frames) : L"—",
                L"Durata del segnale inviato", time,
                L"Correlazione stereo", started && frames ? std::format(L"{:.3f}", correlation) : L"—",
                L"Prevalenza del lato opposto", started && frames ? percent(dominance) : L"—",
                L"Intervento anticancellazione", started && frames ? percent(rescue) : L"—"
            });
        }
    }

    void reportStart(HWND dialog) {
        if (monitor.started.load(std::memory_order_acquire) && !reported) {
            reported = true;
            SetDlgItemTextW(dialog, ID_HEADPHONES, monitor.output.c_str());
            view.log(std::format(L"WASAPI  ·  {} Hz  ·  {} canali  ·  Buffer di {} frame  ·  {}",
                monitor.rate, monitor.channels, monitor.capacity, monitor.output));
        }
    }

    void tick(HWND dialog) {
        if (!worker.joinable() || control.command.load() == Request::stop) return;
        reportStart(dialog);
        if (streaming) {
            auto current = status.load();
            if (current == LiveState::signal && phase != Phase::signal)
                change(Phase::signal, Tone::on, L"Dal vivo", L"Elaborazione attiva · Segnale in uscita");
            if (current == LiveState::waiting && phase != Phase::waiting)
                change(Phase::waiting, Tone::busy, L"In attesa", L"In attesa di audio. Verifica la sorgente nel mixer.");
        } else if (reported && phase != Phase::playing) {
            change(Phase::playing, Tone::on, L"In riproduzione", L"Riproduzione  ·  " + localName());
        } else if (!reported && analyzing.load() && phase != Phase::matching) {
            change(Phase::matching, Tone::busy, L"Analisi RMS", L"Calcolo dei livelli per tutte le modalità…");
        }
        renderDetails(dialog);
    }

    void refresh(HWND dialog) {
        routes = {};
        SendDlgItemMessageW(dialog, ID_ROUTE, CB_RESETCONTENT, 0, 0);
        SetDlgItemTextW(dialog, ID_HEADPHONES, L"Nessuna uscita disponibile");
        try {
            routes = enumerateRoutes();
            SetDlgItemTextW(dialog, ID_HEADPHONES, routes.output.name.c_str());
            for (const auto& input : routes.inputs)
                SendDlgItemMessageW(dialog, ID_ROUTE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(input.name.c_str()));
            SendDlgItemMessageW(dialog, ID_ROUTE, CB_SETCURSEL, 0, 0);
            view.log(std::format(L"Uscita  ·  {}  ·  Sorgenti live disponibili: {}", routes.output.name, routes.inputs.size()));
            change(Phase::idle, Tone::neutral, L"Inattivo", routes.inputs.empty() ?
                L"Per l’audio dal vivo serve una seconda uscita stereo a 44,1 o 48 kHz." :
                L"Elaborazione disattivata. Scegli una sorgente o riproduci una prova.");
        } catch (const std::exception& e) {
            change(Phase::failed, Tone::error, L"Errore uscita", messageText(e.what()));
        }
    }

    void active(HWND dialog, bool running) const {
        for (auto id : {ID_PLAY, ID_OPEN, ID_DEMO, ID_LEFT, ID_RIGHT, ID_MATCH,
                        ID_ROUTE, ID_REFRESH, ID_LIVE})
            EnableWindow(GetDlgItem(dialog, id), !running);
        EnableWindow(GetDlgItem(dialog, ID_STOP), running);
        if (view.page() == ID_CONTROLS)
            SetFocus(GetDlgItem(dialog, running ? ID_STOP : streaming ? ID_LIVE : ID_PLAY));
        else if (GetFocus() == GetDlgItem(dialog, ID_STOP))
            SetFocus(GetDlgItem(dialog, view.page()));
    }

    void selectFile(HWND dialog) {
        std::wstring name(32768, L'\0');
        OPENFILENAMEW picker{};
        picker.lStructSize = sizeof(picker);
        picker.hwndOwner = dialog;
        picker.lpstrFilter = L"Audio WAV\0*.wav\0\0";
        picker.lpstrFile = name.data();
        picker.nMaxFile = static_cast<DWORD>(name.size());
        picker.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
        if (GetOpenFileNameW(&picker)) {
            source = name.c_str();
            SetDlgItemTextW(dialog, ID_SOURCE, source.filename().c_str());
            change(Phase::idle, Tone::neutral, L"Inattivo", L"File selezionato  ·  " + localName());
        }
    }

    bool updateVolume(HWND dialog) {
        const auto level = SendDlgItemMessageW(dialog, ID_GAIN, CB_GETCURSEL, 0, 0);
        if (level < 0 || static_cast<size_t>(level) >= std::size(levels)) return false;
        control.volume.store(levels[level], std::memory_order_relaxed);
        return true;
    }

    void start(HWND dialog, bool useLive) {
        if (worker.joinable()) return;
        Endpoint input;
        if (useLive) {
            auto index = SendDlgItemMessageW(dialog, ID_ROUTE, CB_GETCURSEL, 0, 0);
            if (index < 0 || static_cast<size_t>(index) >= routes.inputs.size()) {
                view.log(L"Avvio annullato  ·  Nessuna sorgente dal vivo selezionata");
                MessageBoxW(dialog, L"Collega una seconda uscita stereo a 44,1 o 48 kHz e premi Aggiorna.",
                            L"MonoSpace", MB_ICONINFORMATION);
                return;
            }
            input = routes.inputs[static_cast<size_t>(index)];
            const auto prompt = L"Sorgente  ·  " + input.name + L"\nCuffie  ·  " + routes.output.name +
                L"\n\nMonoSpace elabora tutto l'audio inviato alla sorgente, senza salvarlo. "
                L"Usa un'uscita da cui non esce suono, per esempio un monitor senza altoparlanti "
                L"e con la presa cuffie libera. Altrimenti sentirai anche l'originale."
                L"\n\nIl pareggio RMS è disattivato dal vivo. La scelta resta valida per demo e WAV."
                L"\n\nInizia a volume basso. Confermi che la sorgente è fisicamente silenziosa e vuoi attivare?";
            if (!confirm(dialog, prompt.c_str())) {
                view.log(L"Attivazione dal vivo annullata");
                return;
            }
        }
        streaming = useLive;
        liveName = input.name;
        Settings s;
        if (IsDlgButtonChecked(dialog, ID_RIGHT)) s.ear = Ear::right;
        s.mode = modes[mode(dialog)];
        if (!updateVolume(dialog)) return;
        s.volume = control.volume.load();
        s.hybrid = control.hybrid();
        match = !useLive && IsDlgButtonChecked(dialog, ID_MATCH) != 0;
        control.command.store(static_cast<Request>(s.mode));
        monitor.reset();
        monitor.mode = control.command.load();
        monitor.volume = s.volume;
        reported = false;
        analyzing = false;
        error.clear();
        status.store(LiveState::starting);
        view.log(std::format(L"{}  ·  {}  ·  {}  ·  {}  ·  RMS {}",
            useLive ? liveName : localName(), names[mode(dialog)],
            s.ear == Ear::left ? L"Sinistro" : L"Destro", percent(s.volume), match ? L"selezionato" : L"escluso"));
        change(Phase::opening, Tone::busy, L"Avvio", streaming ? L"Apertura dispositivi…" : L"Preparazione prova locale…");
        worker = std::jthread([this, dialog, s, input]() mutable {
            try {
                if (streaming) {
                    runLive(input, routes.output, s, control, status);
                } else {
                    auto clip = source.empty() ? demo() : readWav(source);
                    if (match && control.command.load() != Request::stop) {
                        analyzing = true;
                        s.trim = matchLevels(clip.frames, clip.rate, s);
                        analyzing = false;
                    }
                    if (control.command.load() != Request::stop) runLocal(clip, s, control);
                }
            } catch (const std::exception& e) { error = e.what(); }
            PostMessageW(dialog, completed, 0, 0);
        });
        SetTimer(dialog, 1, 200, nullptr);
        active(dialog, true);
    }
};

INT_PTR CALLBACK process(HWND dialog, UINT message, WPARAM w, LPARAM l) try {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        auto& player = *reinterpret_cast<Player*>(l);
        player.view.init(dialog);
        CheckRadioButton(dialog, ID_LEFT, ID_RIGHT, ID_LEFT);
        CheckRadioButton(dialog, ID_REF, ID_MODE_LAST, ID_REF);
        for (auto label : {L"10 %", L"25 %", L"50 %", L"75 %", L"100 %"})
            SendDlgItemMessageW(dialog, ID_GAIN, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        SendDlgItemMessageW(dialog, ID_GAIN, CB_SETCURSEL, 1, 0);
        for (auto& option : hybridOptions) {
            for (int i = 0; i <= 20; ++i) {
                const auto label = std::to_wstring(i * 5) + L" %";
                SendDlgItemMessageW(dialog, option.id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            }
        }
        player.resetHybrid(dialog);
        EnableWindow(GetDlgItem(dialog, ID_STOP), FALSE);
        SetDlgItemTextW(dialog, ID_MODE_HINT, descriptions[0]);
        SetDlgItemTextW(dialog, ID_SOURCE, demoName);
        player.refresh(dialog);
        return TRUE;
    }
    auto* player = reinterpret_cast<Player*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (!player) return FALSE;
    auto& view = player->view;
    if (message == WM_ERASEBKGND || message == WM_PRINTCLIENT) {
        view.paint(reinterpret_cast<HDC>(w));
        SetWindowLongPtrW(dialog, DWLP_MSGRESULT, TRUE);
        return TRUE;
    }
    if (message == WM_DRAWITEM && (w == ID_BADGE || (w >= ID_CORRELATION && w <= ID_RESCUE))) {
        view.indicator(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
        SetWindowLongPtrW(dialog, DWLP_MSGRESULT, TRUE);
        return TRUE;
    }
    if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLORBTN)
        return reinterpret_cast<INT_PTR>(view.colors(reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l)));
    if (message == WM_DPICHANGED) PostMessageW(dialog, WM_APP+2, 0, 0);
    if (message == WM_APP+2) {
        view.fonts();
        RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        return TRUE;
    }
    if (message == WM_TIMER && w == 1) {
        player->tick(dialog);
        return TRUE;
    }
    if (message == completed) {
        KillTimer(dialog, 1);
        player->worker.join();
        if (player->closing) { EndDialog(dialog, 0); return TRUE; }
        player->reportStart(dialog);
        player->active(dialog, false);
        if (player->monitor.started.load()) {
            view.log(std::format(L"Fine flusso  ·  {} frame  ·  {} eventi con buffer vuoto",
                player->monitor.frames.load(), player->monitor.emptyEvents.load()));
        }
        if (player->error.empty()) player->change(Phase::idle, Tone::neutral, L"Inattivo", player->streaming ?
            L"Disattivata. Per tornare all’ascolto normale, ripristina l’uscita dell’app nel mixer." : L"Prova terminata");
        else player->change(Phase::failed, Tone::error, L"Errore", messageText(player->error));
        player->renderDetails(dialog);
        return TRUE;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        if (!player->worker.joinable()) EndDialog(dialog, 0);
        else {
            player->closing = true;
            player->control.command.store(Request::stop);
            player->change(Phase::stopping, Tone::busy, L"Chiusura", L"Chiusura in corso…");
            player->renderDetails(dialog);
        }
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    const auto id = LOWORD(w);
    if (HIWORD(w) == CBN_CLOSEUP || HIWORD(w) == CBN_SELCHANGE)
        InvalidateRect(GetDlgItem(dialog, id), nullptr, FALSE);
    if (HIWORD(w) == CBN_SELCHANGE) {
        for (auto& option : hybridOptions) {
            if (id != option.id) continue;
            const auto index = SendDlgItemMessageW(dialog, id, CB_GETCURSEL, 0, 0);
            if (index < 0 || index > 20) return FALSE;
            const float value = static_cast<float>(index) / 20.f;
            (player->control.*option.field).store(value);
            view.log(std::format(L"Hybrid  ·  {}  ·  {}", option.label, percent(value)));
            return TRUE;
        }
    }
    if (id == ID_GAIN && HIWORD(w) == CBN_SELCHANGE) {
        if (player->updateVolume(dialog))
            view.log(L"Volume  ·  " + percent(player->control.volume.load()));
        return TRUE;
    }
    if (id == ID_ROUTE && HIWORD(w) == CBN_SELCHANGE) {
        auto index = SendDlgItemMessageW(dialog, ID_ROUTE, CB_GETCURSEL, 0, 0);
        if (index >= 0 && static_cast<size_t>(index) < player->routes.inputs.size())
            view.log(L"Sorgente dal vivo  ·  " + player->routes.inputs[index].name);
        return TRUE;
    }
    if (HIWORD(w) != BN_CLICKED) return FALSE;
    if (id >= ID_HYBRID_TAB && id <= ID_LOG) {
        if (id == ID_HYBRID_TAB) player->showHybrid(dialog);
        view.select(id);
        player->renderDetails(dialog);
    } else if (id == ID_HYBRID_RESET) {
        player->resetHybrid(dialog);
        view.log(L"Hybrid  ·  Volumi e filtri ripristinati");
    } else if (id == ID_USE_HYBRID) {
        view.select(ID_CONTROLS);
        if (!IsDlgButtonChecked(dialog, ID_HYBRID))
            SendDlgItemMessageW(dialog, ID_HYBRID, BM_CLICK, 0, 0);
        SetFocus(GetDlgItem(dialog, ID_HYBRID));
    } else if (id == ID_COPY) view.copy();
    else if (id == ID_CLEAR) view.clear();
    else if (id == ID_MIXER) {
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(dialog, L"open", L"ms-settings:apps-volume",
                                                  nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
            view.log(L"Errore  ·  Mixer di Windows non disponibile");
            MessageBoxW(dialog, L"Apri Impostazioni > Sistema > Audio > Mixer volume.", L"MonoSpace", MB_OK);
        } else view.log(L"Apertura mixer di Windows");
    } else if (id == ID_STOP && player->worker.joinable()) {
        player->control.command.store(Request::stop);
        player->change(Phase::stopping, Tone::busy, L"Arresto", L"Arresto in corso…");
        player->renderDetails(dialog);
    } else if (id >= ID_REF && id <= ID_MODE_LAST) {
        if (player->control.command.load() != Request::stop)
            player->control.command.store(static_cast<Request>(id - ID_REF));
        SetDlgItemTextW(dialog, ID_MODE_HINT, descriptions[id-ID_REF]);
        view.log(std::wstring(L"Modalità  ·  ") + names[id-ID_REF]);
    } else if (!player->worker.joinable()) {
        if (id == ID_LEFT || id == ID_RIGHT)
            view.log(id == ID_LEFT ? L"Orecchio  ·  Sinistro" : L"Orecchio  ·  Destro");
        if (id == ID_MATCH) view.log(IsDlgButtonChecked(dialog, ID_MATCH) ?
            L"Pareggio RMS selezionato per demo e WAV" : L"Pareggio RMS disattivato");
        if (id == ID_REFRESH) player->refresh(dialog);
        if (id == ID_LIVE || id == ID_PLAY) player->start(dialog, id == ID_LIVE);
        if (id == ID_OPEN) player->selectFile(dialog);
        if (id == ID_DEMO) {
            player->source.clear();
            SetDlgItemTextW(dialog, ID_SOURCE, demoName);
            player->change(Phase::idle, Tone::neutral, L"Inattivo", L"Demo  ·  Sinistra, centro, destra per tre volte");
        }
    }
    return TRUE;
} catch (const std::exception& e) {
    MessageBoxA(dialog, e.what(), "MonoSpace", MB_ICONERROR);
    return TRUE;
}
}

int showPlayer() {
    Player player;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(ID_PLAYER),
                                        nullptr, process, reinterpret_cast<LPARAM>(&player));
    if (result == -1) {
        MessageBoxW(nullptr, L"Impossibile aprire la finestra.", L"MonoSpace", MB_ICONERROR);
        return 1;
    }
    return 0;
}
#ifdef MONOSPACE_UI_TEST
int testPlayer() {
    Player state;
    HWND dialog = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(ID_PLAYER),
                                    nullptr, process, reinterpret_cast<LPARAM>(&state));
    if (!dialog) return 1;
    auto click = [&](int id) { SendDlgItemMessageW(dialog, id, BM_CLICK, 0, 0); };
    auto choose = [&](int id, int index) {
        SendDlgItemMessageW(dialog, id, CB_SETCURSEL, index, 0);
        SendMessageW(dialog, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(GetDlgItem(dialog, id)));
    };
    auto textOf = [&](int id) {
        auto child = GetDlgItem(dialog, id);
        std::wstring text(GetWindowTextLengthW(child) + 1, L'\0');
        text.resize(GetWindowTextW(child, text.data(), static_cast<int>(text.size())));
        return text;
    };
    auto shown = [&](int id) {
        return (GetWindowLongPtrW(GetDlgItem(dialog, id), GWL_STYLE) & WS_VISIBLE) != 0;
    };
    bool ok = IsDlgButtonChecked(dialog, ID_LEFT) && IsDlgButtonChecked(dialog, ID_REF)
        && IsWindowEnabled(GetDlgItem(dialog, ID_LIVE)) && IsWindowEnabled(GetDlgItem(dialog, ID_MIXER))
        && !IsDlgButtonChecked(dialog, ID_RIGHT) && !IsDlgButtonChecked(dialog, ID_MATCH)
        && SendDlgItemMessageW(dialog, ID_GAIN, CB_GETCURSEL, 0, 0) == 1
        && !IsWindowEnabled(GetDlgItem(dialog, ID_STOP)) && !state.worker.joinable();
    ok = ok && shown(ID_PLAY) && !shown(ID_HISTORY) && !shown(ID_DETAILS);
    click(ID_STATE);
    ok = ok && shown(ID_DETAILS) && !shown(ID_PLAY) && shown(ID_STOP)
        && textOf(ID_DETAILS+4) == L"Nessun flusso" && textOf(ID_DETAILS+13) == L"Reference Mono"
        && textOf(ID_DETAILS+15) == L"25 %" && textOf(ID_DETAILS+21) == L"Inattivi";
    click(ID_DEBUG);
    ok = ok && textOf(ID_DETAILS+2) == L"—" && textOf(ID_DETAILS+13) == L"—";
    click(ID_CONTROLS);
    click(ID_RIGHT);
    click(ID_SPECTRAL);
    ok = ok && IsDlgButtonChecked(dialog, ID_RIGHT) && !IsDlgButtonChecked(dialog, ID_LEFT)
        && IsDlgButtonChecked(dialog, ID_SPECTRAL) && state.control.command == Request::spectral;
    click(ID_SHADOW);
    ok = ok && !IsDlgButtonChecked(dialog, ID_REF) && state.control.command == Request::shadow;
    click(ID_ROOM);
    ok = ok && !IsDlgButtonChecked(dialog, ID_SHADOW) && state.control.command == Request::room;
    click(ID_MATCH);
    ok = ok && IsDlgButtonChecked(dialog, ID_MATCH) && !state.worker.joinable();
    state.routes = {{L"output", L"Headphones"}, {{L"source", L"Monitor"}}};
    SendDlgItemMessageW(dialog, ID_ROUTE, CB_RESETCONTENT, 0, 0);
    SendDlgItemMessageW(dialog, ID_ROUTE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Monitor"));
    SendDlgItemMessageW(dialog, ID_ROUTE, CB_SETCURSEL, 0, 0);
    state.confirm = [](HWND, const wchar_t*) { return false; };
    click(ID_LIVE);
    ok = ok && !state.worker.joinable();
    state.confirm = [](HWND, const wchar_t* prompt) {
        return std::wstring_view(prompt).find(L"RMS è disattivato dal vivo") != std::wstring_view::npos;
    };
    state.runLive = [](const Endpoint& input, const Endpoint& target, Settings s,
                       const PlaybackControl& control, std::atomic<LiveState>& signal) {
        if (input.id != L"source" || target.id != L"output" || s.mode != Mode::room || s.ear != Ear::right
            || s.trim != unity)
            throw std::runtime_error("Wrong route");
        LiveQueue queue(48000);
        for (int i = 0; i < 960; ++i) queue.push({i % 2 ? .4f : -.4f, 0});
        std::array<Frame, 480> frames{};
        Engine engine(48000, s);
        queue.render(engine, frames);
        if (frames.back().left != 0 || frames.back().right == 0) throw std::runtime_error("DSP routing failed");
        control.monitor->output = target.name;
        control.monitor->begin(48000, 960, 2, true);
        control.monitor->report(engine.analysis(), 480);
        signal.store(LiveState::signal);
        for (int i = 0; i < 2000 && control.command.load() != Request::stop; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    click(ID_LIVE);
    for (int i = 0; i < 500 && state.status != LiveState::signal; ++i) Sleep(1);
    SendMessageW(dialog, WM_TIMER, 1, 0);
    wchar_t label[128]{};
    GetDlgItemTextW(dialog, ID_STATUS, label, 128);
    ok = ok && std::wstring(label).starts_with(L"Elaborazione attiva")
        && state.worker.joinable() && IsWindowEnabled(GetDlgItem(dialog, ID_STOP)) && !IsWindowEnabled(GetDlgItem(dialog, ID_LIVE))
        && !IsWindowEnabled(GetDlgItem(dialog, ID_ROUTE)) && !IsWindowEnabled(GetDlgItem(dialog, ID_PLAY));
    ok = ok && IsWindowEnabled(GetDlgItem(dialog, ID_GAIN)) && state.control.volume == .25f;
    click(ID_STATE);
    ok = ok && textOf(ID_DETAILS+2) == L"Dal vivo" && textOf(ID_DETAILS+6) == L"Monitor"
        && textOf(ID_DETAILS+8) == L"Headphones" && textOf(ID_DETAILS+10) == L"Destro"
        && textOf(ID_DETAILS+13) == L"Stanza" && textOf(ID_DETAILS+17) == L"Escluso dal vivo";
    click(ID_DEBUG);
    ok = ok && textOf(ID_DETAILS+2) == L"48000 Hz" && textOf(ID_DETAILS+6) == L"960 frame  ·  20.0 ms"
        && textOf(ID_DETAILS+13) == L"480" && textOf(ID_DETAILS+19) == L"100 %";
    click(ID_LOG);
    auto events = textOf(ID_HISTORY);
    SendMessageW(dialog, WM_TIMER, 1, 0);
    ok = ok && events == textOf(ID_HISTORY) && events.find(L"Elaborazione attiva") != std::wstring::npos;
    state.status = LiveState::waiting;
    SendMessageW(dialog, WM_TIMER, 1, 0);
    ok = ok && textOf(ID_BADGE) == L"In attesa" && textOf(ID_HISTORY).find(L"In attesa di audio") != std::wstring::npos;
    click(ID_CONTROLS);
    SendDlgItemMessageW(dialog, ID_GAIN, CB_SETCURSEL, 3, 0);
    SendMessageW(dialog, WM_COMMAND, MAKEWPARAM(ID_GAIN, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(GetDlgItem(dialog, ID_GAIN)));
    ok = ok && state.control.volume == .75f && state.control.command == Request::room;
    click(ID_REF);
    ok = ok && state.control.command == Request::reference && !IsDlgButtonChecked(dialog, ID_ROOM);
    click(ID_ROOM);
    ok = ok && state.control.command == Request::room && !IsDlgButtonChecked(dialog, ID_REF);
    click(ID_STATIC_EQ);
    ok = ok && state.control.command == Request::staticEq && !IsDlgButtonChecked(dialog, ID_ROOM)
        && IsDlgButtonChecked(dialog, ID_STATIC_EQ);
    click(ID_CROS);
    ok = ok && state.control.command == Request::cros && !IsDlgButtonChecked(dialog, ID_STATIC_EQ)
        && IsDlgButtonChecked(dialog, ID_CROS) && textOf(ID_MODE_HINT) == descriptions[ID_CROS-ID_REF];
    click(ID_HYBRID_TAB);
    ok = ok && shown(ID_MIX_LEVEL) && shown(ID_DIRECT_CUT) && !shown(ID_PLAY) && shown(ID_STOP)
        && textOf(ID_MIX_TITLE).starts_with(L"Destro") && textOf(ID_DIRECT_TITLE).starts_with(L"Sinistro")
        && state.control.command == Request::cros && state.control.directLevel == .5f;
    choose(ID_MIX_LEVEL, 12);
    choose(ID_DIRECT_LEVEL, 15);
    choose(ID_MIX_CUT, 5);
    choose(ID_DIRECT_CUT, 0);
    click(ID_USE_HYBRID);
    ok = ok && state.control.command == Request::hybrid && IsDlgButtonChecked(dialog, ID_HYBRID)
        && !IsDlgButtonChecked(dialog, ID_CROS) && !shown(ID_MIX_LEVEL) && shown(ID_PLAY)
        && state.control.mixLevel == .6f && state.control.directLevel == .75f
        && state.control.mixCut == .25f && state.control.directCut == 0.f;
    click(ID_CROS);
    click(ID_DEBUG);
    click(ID_STOP);
    ok = ok && state.control.command == Request::stop && textOf(ID_BADGE) == L"Arresto";
    auto finish = [&] {
        MSG msg{};
        for (int i = 0; i < 500 && state.worker.joinable(); ++i) {
            if (PeekMessageW(&msg, dialog, completed, completed, PM_REMOVE)) DispatchMessageW(&msg);
            else Sleep(1);
        }
    };
    finish();
    ok = ok && textOf(ID_DETAILS+11) == L"Ultima sessione DSP" && textOf(ID_DETAILS+13) == L"480";
    ok = ok && !state.worker.joinable() && IsWindowEnabled(GetDlgItem(dialog, ID_LIVE))
        && IsWindowEnabled(GetDlgItem(dialog, ID_MATCH)) && IsDlgButtonChecked(dialog, ID_MATCH);
    click(ID_CONTROLS);
    state.runLive = [](const Endpoint&, const Endpoint&, Settings, const PlaybackControl&, std::atomic<LiveState>&) {
        throw std::runtime_error("Errore di prova");
    };
    click(ID_LIVE);
    finish();
    click(ID_LOG);
    ok = ok && textOf(ID_BADGE) == L"Errore" && textOf(ID_HISTORY).find(L"Errore di prova") != std::wstring::npos;
    click(ID_CLEAR);
    ok = ok && textOf(ID_HISTORY).empty() && !IsWindowEnabled(GetDlgItem(dialog, ID_COPY));
    click(ID_CONTROLS);
    for (int i = 0; i < 201; ++i) state.view.log(std::format(L"Evento {}", i));
    click(ID_LOG);
    events = textOf(ID_HISTORY);
    ok = ok && events.find(L"Evento 0\r\n") == std::wstring::npos && events.ends_with(L"Evento 200\r\n")
        && std::count(events.begin(), events.end(), L'\n') == 200;
    click(ID_CONTROLS);
    click(ID_MATCH);
    state.runLocal = [](const Clip& clip, Settings s, const PlaybackControl& control) {
        if (s.hybrid.mixLevel != .6f || s.hybrid.directLevel != .75f || s.hybrid.mixCut != .25f)
            throw std::runtime_error("Hybrid settings lost");
        Engine engine(clip.rate, s);
        control.monitor->output = L"Cuffie";
        control.monitor->begin(clip.rate, 512, 2, false);
        for (int i = 0; i < 2000 && control.apply(engine, s.intensity) != Request::stop; ++i)
            Sleep(1);
        return PlaybackStats{512, 2, 0, false};
    };
    click(ID_PLAY);
    for (int i = 0; i < 500 && !state.monitor.started; ++i) Sleep(1);
    SendMessageW(dialog, WM_TIMER, 1, 0);
    click(ID_STATE);
    ok = ok && textOf(ID_DETAILS+2) == L"In riproduzione" && textOf(ID_DETAILS+4) == L"Demo interna"
        && textOf(ID_DETAILS+8) == L"Cuffie" && textOf(ID_DETAILS+17) == L"Disattivato"
        && textOf(ID_DETAILS+13) == L"CROS";
    click(ID_CONTROLS);
    click(ID_HYBRID);
    for (int i = 0; i < 500 && state.monitor.mode != Request::hybrid; ++i) Sleep(1);
    click(ID_STATE);
    ok = ok && textOf(ID_DETAILS+13) == L"Hybrid Stereo";
    click(ID_HYBRID_TAB);
    click(ID_HYBRID_RESET);
    ok = ok && state.control.mixLevel == 1.f && state.control.directLevel == .5f
        && state.control.mixCut == 0.f && state.control.directCut == 0.f && state.control.volume == .75f;
    click(ID_USE_HYBRID);
    click(ID_SPECTRAL);
    for (int i = 0; i < 500 && state.monitor.mode != Request::spectral; ++i) Sleep(1);
    click(ID_STATE);
    ok = ok && textOf(ID_DETAILS+13) == L"Spectral Encoding";
    click(ID_STOP);
    finish();
    ok = ok && !state.worker.joinable() && textOf(ID_DETAILS+4) == L"Nessun flusso";
    DestroyWindow(dialog);
    return ok ? 0 : 2;
}
#endif
}
