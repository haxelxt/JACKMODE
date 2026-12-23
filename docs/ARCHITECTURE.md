# Audio routing decision · Windows 11 x64

The local player decodes a WAV or synthesizes a demo in memory, optionally analyzes levels, then processes it through the same DSP for WAV export or [shared WASAPI rendering](https://learn.microsoft.com/en-us/windows/win32/coreaudio/rendering-a-stream). No microphone, recording service, installation or registry changes.

## Optional preset export

`MonoSpace export-apo <file> --ear left|right` creates a new text file exclusively at the chosen path. It writes the opposite channel's Static EQ and a stereo copy matrix. The command runs without opening audio devices, loading Equalizer APO or editing any installation. The preset omits MonoSpace's cancellation rescue, gain stages, DC blocker, fades and limiter. The inline APO discussed in option A below is a separate possible future system component.

## Optional live experiment

Option C is available only as a two-device experiment. The user manually moves an app to a physically silent stereo output in the [Windows mixer](https://learn.microsoft.com/en-us/windows/apps/develop/launch/launch-settings). Physical silence must be confirmed by the listener. Windows loopback does not suppress the original. Capture starts only on confirmation and includes all shared audio routed to that source. No audio is persisted. Keep the system default on the headphones. Endpoint IDs must differ, and a default change before activation requires refresh. Streaming uses explicit endpoint IDs. A device error stops the stream without intentional rerouting. Windows may independently reroute applications. On exit restore the app's original output manually. MonoSpace never sets device volume, session mute or default devices.

The render event drives polling of the other endpoint's loopback packets. A bounded 8192-frame queue targets at least 20 ms of fill before consumption. Linear interpolation corrects slow drift by at most 0.2%. Overflow drops stale data. WASAPI handles rate conversion at the output. This experiment requires two endpoints and has no low-latency guarantee. The confirmation dialog explains that RMS matching only applies to demo and WAV.

On DATA_DISCONTINUITY, LiveQueue discards the old buffer. On underrun, it renders the valid prefix of the block. In both cases the last rendered sample decays linearly to zero over about 4 ms. This envelope runs after DSP so residual filter output and room reflections cannot break silence. New data waits in the queue until fade-out and refill complete. A second 4 ms ramp fades in the resumed output. Ramp state persists across render events, even with immediate refill. A pending stop shortens the fade to fit the remaining frames.

## Options for Phase 4

| Concern | A · inline APO | B · virtual WaveRT endpoint + user-mode renderer | C · loopback + separate render |
|---|---|---|---|
| Added latency | No extra queue required for causal filters | Virtual period, bounded bridge, possible resampling, physical render period | Capture period plus queue and render period |
| Stability and performance | One clock, little copying. Faults affect the audio engine | Extra transfers and clock control. DSP faults isolated in user mode. Kernel defects can affect the OS | Extra transfers, independent clocks, invalidation of either device |
| Compatibility and apps | Shared paths invoking the effect on each configured endpoint. Graph and vendor dependent | Shared clients routed to virtual device. Physical sink independent of client | Observes eligible shared mixes. Cannot intercept or replace the original |
| Development | COM, format negotiation, real-time constraints, per-device packaging, coexistence with vendor effects | Highest complexity. WDK, transport, access control, device service and recovery | Lowest for a lab. Production routing problem remains |
| Distribution, privilege and signing | Supported driver/extension INF deployment generally elevated, signed packages, validate CAPX and HLK | Elevated signed driver install, Microsoft submission and testing. Standard user DSP after install | Ordinary app. No kernel signing or elevation for ordinary shared playback |
| Device changes | Revalidate registration and format on each endpoint | Keep virtual source stable. Reopen only an approved physical endpoint | Reopen both streams, check graph on each change |
| Feedback and duplicate sound | Low inline risk. Avoid applying twice at different stages | No dry path through virtual sink. Reject self-routing and monitor paths. Direct physical app output may coexist | Same endpoint may recapture output. Another audible endpoint still plays dry sound |
| Crash, disable and uninstall | Effect failure can bypass processing. Preserve vendor configuration, remove owned registrations only | Fail silent on renderer loss. Watchdog and visible recovery. Restore previous routes conditionally before driver removal | Close clients. Original path remains audible |

**Provisional recommendation** is B for broad device independence and one controllable rendered path. Its major risks are signing, kernel maintenance, silent failure and two clocks. Gate development on validated DSP, a feasible supported installation path, consent for routing and a wired latency budget. Reconsider A for managed hardware if B cannot meet the budget. Reject C for general release whenever the original is audible. Loopback on a dedicated silent source could support a controlled prototype only.

### Proposed integration contract

- Input supplies timestamped frames with rate and channel mask. Only stereo L/R enters this prototype. Future 5.1 and 7.1 adapters must explicitly map center, LFE, side and rear positions before encoding. Do not truncate to the first two channels.
- Routing owns the virtual-to-physical topology. Restrict bridge access to the authorized renderer, zero stale buffers and deny protected paths that cannot be handled correctly. Kernel code transports audio only. No user audio on disk.
- Use bounded single-producer/single-consumer storage, timestamp and fill-level drift estimation, bounded asynchronous sample-rate correction and counters for over/underruns. Fade to silence on starvation, discard stale frames on overflow and re-prime before fade-in. Consider MMCSS for the dedicated event thread. Keep settings, diagnostics, calibration, training and UI off this path.
- Track device notifications, wireless loss, default changes and resume. Stop, flush, renegotiate and fade only onto a confirmed headphone endpoint. No surprise fallback to speakers. Keep prior endpoint IDs per role with consent. Offer documented Windows controls for routing. Never depend on private default-device APIs. On crash/restart/uninstall, restore only app-owned changes still in effect. Respect intervening user changes. Test removal with the prior endpoint missing.

### Coverage boundaries

Browsers, YouTube, Spotify, Steam, games, Discord, media players and system sounds are **test candidates** when using shared Windows audio on the selected path. Communications and multimedia defaults can differ. Apps pinned to other devices bypass B. ASIO and exclusive WASAPI can bypass shared processing. Hardware offload, raw streams and disabled effects require per-path validation. Protected content can restrict capture or processing. Never bypass these protections. USB, analog and Bluetooth require separate checks including headset profile switches. Windows mono accessibility, enhancements, spatial audio and downstream hardware can remix nominally silent channels.

References include [Windows 11 APO requirements](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/windows-11-apis-for-audio-processing-objects), [driver signing](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-reqs), [low latency audio](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/low-latency-audio) and [loopback restrictions](https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording). Recheck current signing and certification terms at the distribution gate.
