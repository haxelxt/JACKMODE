# Stereo prototype

## Signal contract

Engine consumes in-place float32 L/R frames at 44100 or 48000 Hz. One owner updates parameters between blocks. Cues keeps filter histories and Room keeps reflection histories. Allocation, decoding, coefficient setup, optional RMS analysis and WASAPI negotiation happen before rendering. Processing uses fixed state without locks, FFT, lookahead, file or network operations. PlaybackControl carries a mode or stop request and a separate volume target in lock-free atomics. The render thread reads them between blocks for finite and live playback.

- Map the selected ear to near input n and the opposite to far input f. Zero nonfinite and tiny inputs, clamp to ±1. The input labels are mix channels, not independent sources.
- Track exponentially weighted N = E[n²], F = E[f²] and C = E[nf] with a 12 ms time constant. Mid and side powers are (N + F ± 2C)/4. Zero-lag correlation is C divided by sqrt(NF + 1e-24). The side signal contains differences of both inputs.
- Use full-band power and correlation for the cancellation guard in every mode. Separately track each channel's band powers with the same 12 ms time constant. Compute D = clamp((Fband − Nband)/(Fband + Nband + 1e-12), 0, 1) independently for each adaptive mode. Analysis.farDominance reports D for the selected adaptive mode and the broadband ratio otherwise.
- For Spectral, subtract the 3200 Hz notch output from the input to obtain a band-pass. For Shadow, subtract the 1800 Hz low-pass output from the input to obtain a high-pass. Use identical filters with separate histories on the two channels. Only the far-channel residual enters the mix. Equal band powers give zero adaptive cue. A louder source in the same band can still color shared material.

## Algorithms

Reference Mono begins at (n + f)/2. A rescue weight is the product of two clamped linear ramps. Negative correlation from 0.60 to 0.95 in magnitude and cancellation index −2C/(N + F + 1e-12) from 0.75 to 0.98 enable a blend toward n/2. With exact sustained anti-phase, the output retains one attenuated input. This also applies to the experimental modes. Partial cancellation, local spectral nulls, level modulation and brief loss during changes remain possible. For the later perceptual experiment include an additional pure arithmetic sum control to isolate the effect of this safeguard.

Spectral Encoding and Head Shadow add D times intensity times a filtered difference to f before summation. The near path has no spectral cue. At full dominance and intensity the modified far channel is

- **Spectral Encoding** · 28% dry plus 72% second-order notch at 3200 Hz, Q 1.15. Coefficients are normalized with alpha = sin(w)/(2Q), w = 2πf0/sampleRate.
- **Head Shadow** · 22% dry plus 78% one-pole low-pass with pole exp(−2π·1800/sampleRate). This is a fixed spectral approximation, without measured HRIR or directional geometry.

**Static** uses an RBJ peaking EQ on f alone at 3200 Hz, −10 dB, Q 1.15. With w and alpha as above and A = 10^(−10/40), the numerator is [1 + alpha·A, −2 cos(w), 1 − alpha·A] and the denominator is [1 + alpha/A, −2 cos(w), 1 − alpha/A]. Normalize both by the first denominator coefficient. Before cancellation rescue, the mix is 0.5·n + 0.5·((1 − intensity)·f + intensity·EQ(f)). This can color centered audio even when D is zero.

All filters keep running through switches. Mode weights, volume and trim slew by at most 1/(0.010·rate) per sample. Startup and finite-stream ending fades last about 10 ms each. Normal stop schedules an ending fade. Abrupt device failure may prevent it. An 8 Hz DC blocker precedes the 0.8 headroom multiplier, volume, fade-in, optional attenuation and ±0.95 sample clamp. The final fade cannot increase peaks. A hard clamp can distort transients. True-peak metering and loudness calibration are pending. Reference is a mono bypass of coloration. In modes 1–6 the opposite output is exactly zero after the transition.

## CROS · adaptive stereo routing

The selected ear receives both inputs. Compute broadband dominance D = clamp((F − N)/(F + N + 1e-12), 0, 1) from the existing 12 ms power estimates. With the ramped CROS intensity t, set w = 0.25·t·D. Before cancellation rescue, the mix is (0.5 − w)·n + (0.5 + w)·f. The weights sum to one. Equal inputs, near-dominant passages and zero intensity give the Reference mix. At full intensity a sustained far-only signal reaches 1.5 times the Reference amplitude. During switches, CROS keeps using broadband dominance even if the new mode reports band dominance.

The 75% maximum is an experimental mix choice. Dominant noise can also receive more weight, and the balance can vary with the programme. This routing uses stereo input channels without ambient microphones, extra delay, clinical fitting or a bone transducer model.

## Hybrid Stereo

The selected output uses CROS including cancellation rescue. The opposite output receives only f, independent of dominance, rescue and intensity. Each path maintains its own DC blocker and a one-pole low-pass with pole exp(−2π·1800/sampleRate). The cut control blends the DC-blocked signal toward the low-pass output. Both cuts start at zero. Independent linear level multipliers default to 1 for the mix and 0.5 for the direct signal. All four settings use the standard ramp and stay in [0,1]. Both paths share the master volume, fades and mode trim. Each sample is clamped separately. Live activity is detected on either output so opposite polarities cannot hide an active stream.

## Stanza · early reflections

The room experiment uses two virtual speaker paths and one receiver. The direct signal is the protected mono mix. Each reflected path removes a one-pole 220 Hz low-pass estimate, then applies 5.5 kHz one-pole damping. The far path input is scaled by one minus the cancellation rescue weight. Both input histories run continuously, including during other modes, to support live switches.

| Input relative to selected ear | Delays in ms, rounded to the nearest sample |
|---|---|
| Near | 5.2, 10.7, 16.3, 24.9, 33.1 |
| Far | 7.6, 12.8, 19.9, 28.2, 36.7 |

Each path uses tap gains of 0.28, 0.20, 0.14, 0.10 and 0.08. At full intensity, add half the sum of the two reflected paths to 94% of the direct signal before DC removal and output protection. Zero intensity gives the direct mix with the selected trim. There is no feedback or added delay on the direct path. Finite renders keep the original duration and fade at the end, truncating any remaining reflections.

The delays and gains are experimental presets. There is no measured room response, individual ear model or head tracking. Reflections also affect centered material and can introduce coloration or an audible echo. Judge perceived distance and externalization separately.

## Comparison

For demo and WAV, matchLevels runs all seven algorithms across the whole input and accumulates L² + R² in double precision. The lowest energy of modes 1–6 defines the target so Hybrid settings cannot affect mono comparisons. Modes above target receive sqrt(target energy / mode energy). A silent or near-zero target leaves all trims at unity. Source data is never modified during measurement. Trims never raise gain. Volume and EQ changes during playback leave these initial trims unchanged. Matching is approximate when limiting or switching and cannot compensate for hearing sensitivity or time-local differences. Live playback always uses unity trims.

The WAV player maps only front L/R on 2-, 6- and 8-channel Windows layouts and writes zero to all other slots. Windows handles shared-mode rate conversion. This does not decode surround inputs. The event thread uses MMCSS Audio when available. It counts events with no queued frames before completion. This is diagnostic information, not a dropout detector. Loss of device or a 2 s event timeout aborts playback. No automatic switching is attempted.
