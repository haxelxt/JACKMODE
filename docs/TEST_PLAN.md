# Verification record and next experiments

## Hybrid Stereo · 2026-12-23

Windows x64 Release passed 19/19 CTest tests. The 44.1 and 48 kHz DSP checks cover both ear assignments, CROS parity, channel isolation, independent level and high-frequency attenuation, switching, sample limits, block boundaries and RMS matching with anti-phase input. The hidden dialog exercises both simulated live and local controls. CLI tests compare seven distinct matched renders.

At 48 kHz and master volume 0.25 with matching disabled, the mix in each Hybrid demo agreed sample for sample with the corresponding CROS PCM16 export over 432,000 frames. The direct channel was silent for events panned solely to the mix side. Physical headphone output and perceived direction remain unverified.

## Software CROS · 2026-12-23

Windows x64 Release passed 18/18 CTest tests. At 44.1 and 48 kHz, the CROS test checks both ears, near-only, centered and asymmetric inputs, three intensity settings and playback mode changes. The hidden dialog selects CROS during simulated live playback and verifies the mode on local playback. The CLI test compares six distinct matched renders.

Separate 48 kHz PCM16 demo exports at volume 0.25 without matching gave far-to-near RMS ratios of 1.50007 for left output and 1.49993 for right output. The centered event was within 0.01% of the near event. All 432,000 samples on each unused channel were zero. Listening and physical output measurements remain open.

## Static and live controls · 2026-12-23

The starting Stanza build passed 13/13 tests. The updated Windows x64 Release build passed 17/17 with `scripts\build.cmd`. Run `mono_tests.exe bands` from the Release directory to print the measured changes. DSP tests run at both supported rates.

| Test | Coverage |
|---|---|
| static | Far-only gain at 3200 Hz for full, half and zero intensity, unmodified near input, centered input at zero dominance, both ears and a transition from Reference |
| bands | 500 Hz at amplitude 0.3 on both inputs plus a far-only tone at amplitude 0.15. Compare its amplitude with Reference using sine and cosine projections over the final 100 ms of a 250 ms clip. No RMS matching. |
| volume | Change the atomic target up and down between blocks and check the sample ramp against a full-volume render |
| live_fades | Exercise the reset used for DATA_DISCONTINUITY and a mid-block underrun, each with immediate and delayed refill. Check a split fade-out, silence, split fade-in, inactive channel and stop during recovery. |

| Far tone and mode | Threshold vs Reference | 44.1 kHz | 48 kHz |
|---|---|---|---|
| 3200 Hz · Spectral | ≤ −7 dB | −8.58 dB | −8.57 dB |
| 9000 Hz · Shadow | ≤ −3 dB | −4.59 dB | −4.64 dB |

Left and right selections gave the same ratios. Routing, cancellation, block splitting, RMS and distinct CLI renders cover all five modes. The hidden dialog checks Static selection, live volume changes and the RMS notice with the local checkbox retained. CLI tests compare both exported text files with the expected channel, filter and copy lines, reject invalid arguments and verify existing files survive.

On one run of the 128-frame benchmark, mean DSP time across the five modes and two rates ranged from 5.49 to 6.00 µs per block. The largest observed p99 was 11.3 µs. This excludes device latency. No physical listening, external channel measurements, actual WASAPI packet loss or preset loading in Equalizer APO was tested for this revision.

## 0.3 Stanza · 2026-12-23

Release x64 passed 13/13 tests. At 44.1 and 48 kHz, the room test checks direct onset, five delayed arrivals per input, decay, centered input, zero intensity and switching with recent history. Routing, cancellation, block splitting, RMS matching and CLI export covered the four modes available at the time. The hidden dialog started a simulated live session in Stanza and switched to Reference and back. The separate check-live command initialized both endpoints without streaming. No listening result for Stanza yet.

On the 128-frame benchmark Stanza took 4.35 µs on average at 44.1 kHz and 4.34 µs at 48 kHz. The p99 was 4.4 µs for each. These times measure DSP work only.

## 0.2 live prototype verification

12/12 Release x64 tests passed. The added live_queue test runs synthetic audio at both rates through the bounded queue and DSP, including drift, overflow, starvation and reset. The dialog test declines then accepts activation using a test-only prompt handler and an in-memory source and sink. It checks channel isolation, the active status and stop command. No Spotify session, physical listening or live end-to-end delay was tested. The check-live command initialized the stereo loopback and headphone render clients without starting either stream. No system volume changes. SHELL32 is now also imported to open Windows Settings.

### First informal live listening report · 2026-12-23

One listener tried Reference Mono, Spectral Encoding and Head Shadow with live audio. The sound remained clearly at the left ear with no reported sense of 3D space in any mode. This is a negative result for perceived externalization in this session. The report does not establish whether the listener could identify the original stereo pan. No blinded trials or physical output measurements were reported.

For the next comparison, replay the same short passage at comparable perceived loudness. Ask where the sound seems to be (at the ear, inside the head or outside the head) before revealing the mode. Record perceived distance separately from any change in tone or level.

## 0.1 Windows run · 2026-12-23

Release x64, Windows 11 build 26300, MSVC 19.44.35230, Windows SDK 10.0.19041.0, CMake 3.31.6. CTest passed 11/11. The native dialog test creates a hidden dialog and checks defaults, ear selection, mode requests and RMS checkbox. It does not evaluate visual layout, screen readers or human listening.

| Test | Scope |
|---|---|
| routing | Both inputs separately, both ears, all three modes, exact unused-channel silence in 2/6/8 output buffers |
| cancellation | Anti-phase retention, mid/side powers, recovery to correlated mono |
| filters | 3200 Hz rejection, 9 kHz attenuation, low-frequency and identical-channel preservation |
| transitions | Mode and mute transitions, terminal zero and consistent startup fade at two volumes |
| protection | Invalid rate, NaN, infinity, large inputs, DC decay, peak clamp |
| blocks | Same output with whole clip and irregular final block |
| match | RMS parity on a known tone, no boost, silence |
| wave, malformed | PCM and float, extensible, mono expansion, PCM16 export, no replacement, padding, malformed chunk sizes and fields |
| dialog, cli | Native controls, demo creation, distinct matched renders, invalid options and original-file integrity |

Run the build procedure in the README. MonoSpace.exe check separately sent only zeros at both rates through shared WASAPI on the default eight-channel endpoint (mask 1599). MMCSS was active. Buffer capacities were 1036 and 1056 frames respectively. No empty-queue events were observed in the two 250 ms runs. These are capacities and short smoke tests. Physical channel isolation, switching under load and end-to-end delay remain unverified.

Release import inspection with dumpbin /dependents found only ole32, AVRT, COMDLG32, USER32 and KERNEL32. No external DSP host or separately installed MSVC runtime is required by these imports. A clean-machine test is still required.

### Sample throughput run

mono_bench times 10,000 calls after 100 warm-ups per condition on a repeated 128-frame stereo block with stronger right input. Values below are elapsed microseconds per block. Scheduling and timer noise affect the results.

| Rate | Mode | Mean | p99 | Max |
|---|---|---:|---:|---:|
| 44100 | Reference | 3.21 | 4.5 | 15.7 |
| 44100 | Spectral | 3.19 | 3.2 | 13.1 |
| 44100 | Shadow | 3.19 | 3.2 | 14.5 |
| 48000 | Reference | 3.19 | 3.2 | 9.0 |
| 48000 | Spectral | 3.20 | 3.2 | 15.0 |
| 48000 | Shadow | 3.20 | 3.2 | 8.6 |

No explicit DSP lookahead. CPU time per block was below the 5 ms target on this run. Block duration, filter phase delay, system queues and driver/transport latency are separate quantities. The wired added-latency target below 20 ms remains untested.

## Release gates still open

1. Measure impulse offset relative to an unprocessed path with external wired instrumentation. Report median, p95 and worst-case over rates, device periods and CPU load. Measure Bluetooth separately by codec and profile. No automatic recording of user content.
2. Verify actual left/right isolation with synthetic signals, Windows mono and enhancements on/off, USB, analog and wireless endpoints. Verify resume, disconnect, hotplug, output changes, default-role changes, underruns, overflow, clock skew and a long soak. Check process termination and safe route recovery once system routing exists.
3. Test shared browser, streaming, voice, game and system sounds individually with exact versions and routes. Record bypasses for exclusive, ASIO, offload, pinned and protected streams. No compatibility claim without evidence.
4. Check keyboard navigation, Narrator, visual scaling and contrast. Test on a clean Windows x64 installation without development tools. Check future installer rollback and signed driver removal in an isolated test system.

## Blinded perceptual protocol for Phase 2

Obtain consent. Start at a low comfortable level. Stop on discomfort. Separate feedback training from evaluation. Counterbalance algorithms and include arithmetic mono and protected Reference Mono. Randomize a balanced left/center/right set with no visible target, independent level variation, equal envelopes and held-out recordings. Include untrained participants or a pre-training baseline, retest on another day and log training exposure. Report results per listener and sound class.

Record target, response, condition, seed, clip ID, reaction time and independent ratings for naturalness, fatigue, externalization and lateralization. Export CSV/JSON summaries without audio. Report a confusion matrix, accuracy with uncertainty against 1/3 chance and paired changes against mono. For known 360° targets use shortest circular error and front/back confusions. Do not equate label accuracy with real-world localization. Retain null results and track adverse effects. This blinded protocol has yet to be run.
