#include "ui/Player.h"
#include "ui/Controls.h"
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
#include <string>
#include <string_view>
#include <stdexcept>

#ifdef _MSC_VER
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace mono {
namespace {
constexpr UINT completed = WM_APP + 1;
static_assert(ID_STATIC_EQ - ID_REF + 1 == modes.size());
constexpr float levels[]{.1f, .25f, .5f, .75f, 1.f};
struct Player {
    std::filesystem::path source;
    PlaybackControl control;
    std::string error;
    bool closing{};
    bool streaming{};
    Routes routes;
    std::atomic<LiveState> status{LiveState::starting};
    decltype(&live) runLive = live;
    bool (*confirm)(HWND, const wchar_t*) = [](HWND owner, const wchar_t* text) {
        return MessageBoxW(owner, text, L"Attiva elaborazione",
                           MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    };
    std::jthread worker;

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
            SetDlgItemTextW(dialog, ID_STATUS, routes.inputs.empty() ?
                L"Serve una seconda uscita stereo a 44,1 o 48 kHz." : L"Elaborazione disattivata");
        } catch (const std::exception& e) { SetDlgItemTextA(dialog, ID_STATUS, e.what()); }
    }

    void active(HWND dialog, bool running) const {
        for (auto id : {ID_PLAY, ID_OPEN, ID_DEMO, ID_LEFT, ID_RIGHT, ID_MATCH,
                        ID_ROUTE, ID_REFRESH, ID_LIVE})
            EnableWindow(GetDlgItem(dialog, id), !running);
        EnableWindow(GetDlgItem(dialog, ID_STOP), running);
        SetFocus(GetDlgItem(dialog, running ? ID_STOP : streaming ? ID_LIVE : ID_PLAY));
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
            SetDlgItemTextW(dialog, ID_STATUS, L"File selezionato");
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
            if (!confirm(dialog, prompt.c_str())) return;
        }
        streaming = useLive;
        Settings s;
        if (IsDlgButtonChecked(dialog, ID_RIGHT)) s.ear = Ear::right;
        for (int id = ID_REF; id <= ID_STATIC_EQ; ++id)
            if (IsDlgButtonChecked(dialog, id)) s.mode = modes[id - ID_REF];
        if (!updateVolume(dialog)) return;
        s.volume = control.volume.load();
        const bool match = !useLive && IsDlgButtonChecked(dialog, ID_MATCH) != 0;
        control.command.store(static_cast<Request>(s.mode));
        error.clear();
        status.store(LiveState::starting);
        SetDlgItemTextW(dialog, ID_STATUS, streaming ? L"Apertura dispositivi…" : L"Elaborazione prova locale…");
        worker = std::jthread([this, dialog, s, match, input]() mutable {
            try {
                if (streaming) {
                    runLive(input, routes.output, s, control, status);
                } else {
                    auto clip = source.empty() ? demo() : readWav(source);
                    if (match && control.command.load() != Request::stop)
                        s.trim = matchLevels(clip.frames, clip.rate, s);
                    if (control.command.load() != Request::stop) play(clip, s, control);
                }
            } catch (const std::exception& e) { error = e.what(); }
            PostMessageW(dialog, completed, 0, 0);
        });
        if (streaming) SetTimer(dialog, 1, 200, nullptr);
        active(dialog, true);
    }
};

INT_PTR CALLBACK process(HWND dialog, UINT message, WPARAM w, LPARAM l) try {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        CheckRadioButton(dialog, ID_LEFT, ID_RIGHT, ID_LEFT);
        CheckRadioButton(dialog, ID_REF, ID_STATIC_EQ, ID_REF);
        for (auto label : {L"10 %", L"25 %", L"50 %", L"75 %", L"100 %"})
            SendDlgItemMessageW(dialog, ID_GAIN, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        SendDlgItemMessageW(dialog, ID_GAIN, CB_SETCURSEL, 1, 0);
        EnableWindow(GetDlgItem(dialog, ID_STOP), FALSE);
        reinterpret_cast<Player*>(l)->refresh(dialog);
        SetDlgItemTextW(dialog, ID_SOURCE, L"Demo  ·  Sinistra, centro, destra  ×  3");
        return TRUE;
    }
    auto* player = reinterpret_cast<Player*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (!player) return FALSE;
    if (message == WM_TIMER && player->worker.joinable() && player->streaming &&
        player->control.command.load() != Request::stop) {
        const auto status = player->status.load();
        if (status != LiveState::starting)
            SetDlgItemTextW(dialog, ID_STATUS, status == LiveState::signal ?
                L"Elaborazione attiva · Segnale in uscita" :
                L"In attesa di audio. Verifica l'uscita di Spotify nel mixer.");
        return TRUE;
    }
    if (message == completed) {
        KillTimer(dialog, 1);
        player->worker.join();
        if (player->closing) { EndDialog(dialog, 0); return TRUE; }
        player->active(dialog, false);
        if (player->error.empty()) SetDlgItemTextW(dialog, ID_STATUS, player->streaming ?
            L"Disattivata. Per tornare all'ascolto normale, ripristina Spotify nel mixer." : L"Prova terminata");
        else SetDlgItemTextA(dialog, ID_STATUS, player->error.c_str());
        return TRUE;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        if (!player->worker.joinable()) EndDialog(dialog, 0);
        else {
            player->closing = true;
            player->control.command.store(Request::stop);
            SetDlgItemTextW(dialog, ID_STATUS, L"Chiusura in corso…");
        }
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    const auto id = LOWORD(w);
    if (id == ID_GAIN && HIWORD(w) == CBN_SELCHANGE) {
        player->updateVolume(dialog);
        return TRUE;
    }
    if (HIWORD(w) != BN_CLICKED) return FALSE;
    if (id == ID_MIXER) {
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(dialog, L"open", L"ms-settings:apps-volume",
                                                  nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            MessageBoxW(dialog, L"Apri Impostazioni > Sistema > Audio > Mixer volume.", L"MonoSpace", MB_OK);
    } else if (id == ID_STOP) {
        player->control.command.store(Request::stop);
        SetDlgItemTextW(dialog, ID_STATUS, L"Arresto in corso…");
    } else if (id >= ID_REF && id <= ID_STATIC_EQ) {
        if (player->control.command.load() != Request::stop)
            player->control.command.store(static_cast<Request>(id - ID_REF));
    } else if (!player->worker.joinable()) {
        if (id == ID_REFRESH) player->refresh(dialog);
        if (id == ID_LIVE || id == ID_PLAY) player->start(dialog, id == ID_LIVE);
        if (id == ID_OPEN) player->selectFile(dialog);
        if (id == ID_DEMO) {
            player->source.clear();
            SetDlgItemTextW(dialog, ID_SOURCE, L"Demo  ·  Sinistra, centro, destra  ×  3");
            SetDlgItemTextW(dialog, ID_STATUS, L"Pronto");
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
    bool ok = IsDlgButtonChecked(dialog, ID_LEFT) && IsDlgButtonChecked(dialog, ID_REF)
        && IsWindowEnabled(GetDlgItem(dialog, ID_LIVE)) && IsWindowEnabled(GetDlgItem(dialog, ID_MIXER))
        && !IsDlgButtonChecked(dialog, ID_RIGHT) && !IsDlgButtonChecked(dialog, ID_MATCH)
        && SendDlgItemMessageW(dialog, ID_GAIN, CB_GETCURSEL, 0, 0) == 1
        && !IsWindowEnabled(GetDlgItem(dialog, ID_STOP)) && !state.worker.joinable();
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
    click(ID_STOP);
    ok = ok && state.control.command == Request::stop;
    MSG msg{};
    for (int i = 0; i < 500 && state.worker.joinable(); ++i) {
        if (PeekMessageW(&msg, dialog, completed, completed, PM_REMOVE)) DispatchMessageW(&msg);
        else Sleep(1);
    }
    ok = ok && !state.worker.joinable() && IsWindowEnabled(GetDlgItem(dialog, ID_LIVE))
        && IsWindowEnabled(GetDlgItem(dialog, ID_MATCH)) && IsDlgButtonChecked(dialog, ID_MATCH);
    DestroyWindow(dialog);
    return ok ? 0 : 2;
}
#endif
}
