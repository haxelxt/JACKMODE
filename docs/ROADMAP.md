# Roadmap

0.3 adds Stanza as an opt-in early reflection experiment after an informal negative live listening report for all three original modes. Perceptual validation remains open.

0.2 adds a separate opt-in two-device WASAPI experiment before Phase 4. It requires manual per-app routing to a physically silent second endpoint. System-wide interception, automatic restoration and a signed virtual device remain pending.

| Phase | Status | Exit criteria and next work |
|---|---|---|
| 0 · Research | Initial review complete | Source inspections, scientific limits, licenses, measurements and routing alternatives recorded. Architecture B remains provisional. |
| 1 · DSP prototype | Implemented and tested on Windows x64 | Offline demo, WAV input/output, Win32 test player, WASAPI, selectable ear, three modes, optional RMS matching, automatic tests and benchmark. Physical listening and quality validation pending. |
| 2 · Perceptual lab | Planned | Blind trials, independent randomization and level controls, 360° motion, varied and unseen stimuli, calibration, A/B statistics, history, CSV/JSON. Add accessible themed dashboard and settings. |
| 3 · Advanced DSP | Planned | Per-band analysis, lag/phase, onset and speech estimates, individualized spectral parameters, licensed single-receiver SOFA/HRIR, FIR tests, temporal effects, true-peak measurement and user profiles. |
| 4 · System integration | Blocked by validation gate | Confirm product architecture after DSP and perceptual testing. Prototype supported routing in isolation. Add multichannel input, device manager, recovery and drift control. No driver implementation started. |
| 5 · Optimization | Baseline only | Profile end-to-end, test 96 kHz, soak, hotplug, suspension, latency and independent hardware compatibility. |
| 6 · Distribution | Portable development build only | Signed binaries, single installer, supported driver lifecycle if adopted, clean uninstall, tray, optional startup, persistent profiles and release QA. |

All shipped runtime components must operate natively on Windows without external audio hosts. No Equalizer APO, HeSuVi, virtual cable utility or persistent loopback workaround is part of the design.
