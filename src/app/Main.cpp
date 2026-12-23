#include "audio/Wasapi.h"
#include "audio/Live.h"
#include "calibration/Demo.h"
#include "ui/Player.h"
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <conio.h>
#include <cstdio>
#include <iostream>
#include <io.h>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
using namespace mono;
using Arg = std::wstring_view;
constexpr const char* names[]{"Reference Mono", "Spectral Encoding", "Head Shadow", "Stanza", "Static", "CROS", "Hybrid Stereo"};
static_assert(std::size(names) == modes.size());

void help() {
    std::cout << R"(MonoSpace 0.3 | Audio dal vivo e WAV per Windows 11
  MonoSpace                         Apre la finestra con Attiva elaborazione
  MonoSpace check-live              Verifica le uscite senza acquisire audio
  MonoSpace demo [opzioni]
  MonoSpace play ingresso.wav [opzioni]
  MonoSpace render ingresso.wav uscita.wav [opzioni]
  MonoSpace export-apo file.txt --ear left|right
  MonoSpace example stereo.wav
  MonoSpace check

  --ear left|right                  Orecchio del mix (left)
  --mode reference|spectral|shadow|room|static|cros|hybrid
  --mix-level 0..1                  Hybrid: livello del mix CROS (1)
  --direct-level 0..1               Hybrid: livello del canale opposto (0.5)
  --mix-cut 0..1                    Hybrid: riduzione acuti nel mix (0)
  --direct-cut 0..1                 Hybrid: riduzione acuti sul canale opposto (0)
  --volume 0..1                     Volume lineare (0.5)
  --intensity 0..1                  Intensita' dell'effetto (1)
  --match                           Pareggia RMS con sola attenuazione

Usa un punto per i decimali. Sono ammessi WAV PCM 16/24/32 o float32
mono e stereo a 44100 o 48000 Hz. I file esistenti non vengono sostituiti.
Controlla l'uscita stereo predefinita e parti a volume basso.
)";
}

void exportApo(const wchar_t* path, Ear ear) {
    FILE* file = nullptr;
    if (_wfopen_s(&file, path, L"wbx") != 0)
        throw std::runtime_error("Impossibile creare il preset. Scegli un nome nuovo e una cartella scrivibile.");
    const bool left = ear == Ear::left;
    const char active = left ? 'L' : 'R';
    const char opposite = left ? 'R' : 'L';
    const int written = std::fprintf(file,
        "Channel: %c\n"
        "Filter: ON PK Fc 3200 Hz Gain -10 dB Q 1.15\n"
        "Channel: all\n"
        "Copy: %c=0.5*%c+0.5*%c %c=0\n",
        opposite, active, active, opposite, opposite);
    if (std::fclose(file) != 0 || written < 0)
        throw std::runtime_error("Scrittura del preset incompleta.");
}

float number(Arg value) {
    std::string text;
    for (auto c : value) {
        if (c > 127) throw std::invalid_argument("Carattere non valido nel numero.");
        text.push_back(static_cast<char>(c));
    }
    float result{};
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
        !std::isfinite(result) || result < 0 || result > 1)
        throw std::invalid_argument("Valore atteso tra 0 e 1.");
    return result;
}

void listen(const Clip& clip, Settings settings, bool silentCheck) {
    PlaybackControl control{static_cast<Request>(settings.mode), settings.volume};
    control.mixLevel = settings.hybrid.mixLevel;
    control.directLevel = settings.hybrid.directLevel;
    control.mixCut = settings.hybrid.mixCut;
    control.directCut = settings.hybrid.directCut;
    std::jthread keyboard;
    if (!silentCheck && _isatty(_fileno(stdin))) {
        for (size_t i = 0; i < modes.size(); ++i) std::cout << i + 1 << ' ' << names[i] << "   ";
        std::cout << "+/- Volume   Esc Ferma\n" << std::flush;
        keyboard = std::jthread([&](std::stop_token stop) {
            while (!stop.stop_requested()) {
                if (_kbhit()) {
                    const int key = _getch();
                    if (key == 27) { control.command.store(Request::stop); return; }
                    if (key == '+' || key == '-') {
                        const float step = key == '+' ? .05f : -.05f;
                        const float volume = std::clamp(control.volume.load() + step, 0.f, 1.f);
                        control.volume.store(volume);
                        std::cout << "Volume " << std::lround(100 * volume) << "%\n" << std::flush;
                    }
                    if (key >= '1' && key - '1' < static_cast<int>(modes.size())) {
                        control.command.store(static_cast<Request>(key - '1'));
                        std::cout << names[key - '1'] << '\n' << std::flush;
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
        });
    }
    auto stats = play(clip, settings, control);
    if (keyboard.joinable()) { keyboard.request_stop(); keyboard.join(); }
    std::cout << "Canali " << stats.channels << " | Buffer WASAPI " << stats.bufferFrames << " frame | MMCSS "
              << (stats.mmcss ? "attivo" : "non disponibile")
              << " | Eventi con coda vuota " << stats.emptyEvents << '\n';
}
}

int wmain(int argc, wchar_t** argv) try {
    using namespace mono;
    if (argc < 2) {
        FreeConsole();
        return showPlayer();
    }
    if (Arg(argv[1]) == L"--help") {
        help();
        return 0;
    }
    const Arg action(argv[1]);
    if (action == L"export-apo") {
        if (argc != 5 || Arg(argv[2]).empty() || Arg(argv[3]) != L"--ear" ||
            (Arg(argv[4]) != L"left" && Arg(argv[4]) != L"right"))
            throw std::invalid_argument("Uso: MonoSpace export-apo file.txt --ear left|right");
        exportApo(argv[2], Arg(argv[4]) == L"left" ? Ear::left : Ear::right);
        std::cout << "Creato preset Static. Nessuna configurazione modificata.\n";
        return 0;
    }
    if (action == L"check-live" && argc == 2) {
        const auto routes = enumerateRoutes();
        if (routes.inputs.empty()) throw std::runtime_error("Manca una seconda uscita stereo compatibile.");
        for (const auto& source : routes.inputs) {
            checkRoute(source, routes.output);
            std::wcout << L"WASAPI OK | " << source.name << L" -> " << routes.output.name << L'\n';
        }
        return 0;
    }
    if (action == L"check" && argc == 2) {
        for (auto rate : {44100u, 48000u})
            listen(Clip{rate, std::vector<Frame>(rate / 4)}, {}, true);
        return 0;
    }
    if (action == L"example" && argc == 3) {
        writeWav(argv[2], demo());
        std::cout << "Creato WAV stereo di prova. Sinistra, centro, destra per tre volte.\n";
        return 0;
    }
    const bool render = action == L"render";
    const bool builtIn = action == L"demo";
    int next = render ? 4 : builtIn ? 2 : 3;
    if ((!render && !builtIn && action != L"play") || argc < next) {
        help();
        return 2;
    }
    Settings settings;
    bool match = false;
    while (next < argc) {
        const Arg option(argv[next++]);
        if (option == L"--match") { match = true; continue; }
        if (next == argc) throw std::invalid_argument("Manca il valore dell'opzione.");
        const Arg value(argv[next++]);
        if (option == L"--volume") settings.volume = number(value);
        else if (option == L"--mix-level") settings.hybrid.mixLevel = number(value);
        else if (option == L"--direct-level") settings.hybrid.directLevel = number(value);
        else if (option == L"--mix-cut") settings.hybrid.mixCut = number(value);
        else if (option == L"--direct-cut") settings.hybrid.directCut = number(value);
        else if (option == L"--intensity") settings.intensity = number(value);
        else if (option == L"--ear" && value == L"left") settings.ear = Ear::left;
        else if (option == L"--ear" && value == L"right") settings.ear = Ear::right;
        else if (option == L"--mode" && value == L"reference") settings.mode = Mode::reference;
        else if (option == L"--mode" && value == L"spectral") settings.mode = Mode::spectral;
        else if (option == L"--mode" && value == L"shadow") settings.mode = Mode::shadow;
        else if (option == L"--mode" && value == L"room") settings.mode = Mode::room;
        else if (option == L"--mode" && value == L"static") settings.mode = Mode::staticEq;
        else if (option == L"--mode" && value == L"cros") settings.mode = Mode::cros;
        else if (option == L"--mode" && value == L"hybrid") settings.mode = Mode::hybrid;
        else throw std::invalid_argument("Opzione o valore non valido. Usa --help.");
    }
    auto clip = builtIn ? demo() : readWav(argv[2]);
    std::cout << names[static_cast<size_t>(settings.mode)] << " | "
              << (settings.ear == Ear::left ? "Sinistra" : "Destra") << " | "
              << clip.rate << " Hz | " << clip.frames.size() << " frame\n";
    if (match) {
        settings.trim = matchLevels(clip.frames, clip.rate, settings);
        std::cout << "Coefficienti RMS";
        for (auto trim : settings.trim) std::cout << ' ' << trim;
        std::cout << '\n';
    }
    if (render) {
        Engine engine(clip.rate, settings);
        engine.process(clip.frames, clip.frames.size());
        writeWav(argv[3], clip);
        std::cout << "Esportazione WAV completata.\n";
    } else {
        if (builtIn) std::cout << "Sinistra, centro, destra per tre volte.\n";
        listen(clip, settings, false);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << "MonoSpace | " << e.what() << '\n';
    return 1;
}
