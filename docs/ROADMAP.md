# Roadmap

Static adds a fixed far-channel EQ alongside Stanza and the original modes. Spectral and Shadow now measure dominance in their respective bands. The player supports volume changes during playback and fades on live interruptions. Electrical tests cover these changes. Listening and physical endpoint validation remain open.

0.3 adds Stanza as an opt-in early reflection experiment after an informal negative live listening report for all three original modes. Perceptual validation remains open.

0.2 adds a separate opt-in two-device WASAPI experiment before Phase 4. It requires manual per-app routing to a physically silent second endpoint. System-wide interception, automatic restoration and a signed virtual device remain pending.

| Phase | Status | Exit criteria and next work |
|---|---|---|
| 0 · Research | Initial review complete | Source inspections, scientific limits, licenses, measurements and routing alternatives recorded. Architecture B remains provisional. |
| 1 · DSP prototype | Implemented and tested on Windows x64 | Offline demo, WAV input/output, Win32 test player, WASAPI, selectable ear, seven modes including software CROS and Hybrid Stereo, optional finite-source RMS matching, automatic tests and benchmark. Physical listening and quality validation pending. |
| 2 · Perceptual lab | Planned | Blind trials, independent randomization and level controls, 360° motion, varied and unseen stimuli, calibration, A/B statistics, history, CSV/JSON. Add accessible themed dashboard and settings. |
| 3 · Advanced DSP | Band analysis implemented for two modes | Evaluate lag/phase, onset and speech estimates, individualized spectral parameters, licensed single-receiver SOFA/HRIR, FIR tests, temporal effects, true-peak measurement and user profiles. |
| 4 · System integration | Blocked by validation gate | Confirm product architecture after DSP and perceptual testing. Prototype supported routing in isolation. Add multichannel input, device manager, recovery and drift control. No driver implementation started. |
| 5 · Optimization | Baseline only | Profile end-to-end, test 96 kHz, soak, hotplug, suspension, latency and independent hardware compatibility. |
| 6 · Distribution | Portable development build only | Signed binaries, single installer, supported driver lifecycle if adopted, clean uninstall, tray, optional startup, persistent profiles and release QA. |

All runtime components operate natively on Windows. The optional Equalizer APO text export requires no external software and leaves system settings unchanged. Applying a preset externally is outside MonoSpace's scope. HeSuVi and virtual cable utilities remain outside the runtime design. Two-device loopback remains experimental.
