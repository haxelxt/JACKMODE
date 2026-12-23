# Preliminary findings · Phase 0

## What the experiment can establish

1. **Content recovery** is an electrical measurement. Verify that an isolated far-channel event survives and that a null in the arithmetic sum does not erase a sustained inverted pair.
2. **Learned direction recognition** is a classification task. A listener might recognize a deliberately altered timbre without hearing a sound on that side.
3. **Subjective spatial impression** requires separate reports of distance, lateralization and externalization. A pleasant or wide sound need not be accurate.
4. **Localization** needs known source angles, blinded responses and error distributions on unseen material. Stereo pan is a mix parameter. It does not specify a unique physical azimuth.

One transducer cannot deliver independently controlled interaural delays or levels to two ears. No medical, rehabilitation or localization benefit has been demonstrated for MonoSpace.

## Scientific evidence and implications

- [Van Wanrooij and Van Opstal, Contribution of Head Shadow and Pinna Cues to Chronic Monaural Sound Localization](https://pmc.ncbi.nlm.nih.gov/articles/PMC6729291/) examined level and outer-ear spectral information in chronic monaural hearing. Source level can masquerade as direction. The [supplementary analysis](https://www.mbfys.ru.nl/~johnvo/papers/vanwanrooij_jns_suppl.pdf) illustrates substantial errors with varying intensity. Compare a broad high-frequency attenuation against a local notch, with level roving independent of target.
- [Towards a Unified Testing Framework for Single-Sided Deafness Studies](https://karger.com/aud/article/21/6/391/44535/Towards-a-Unified-Testing-Framework-for-Single) discusses spectral brightness, level and localization stimuli. Include broadband and band-limited trials. A narrow-band source can entirely miss the proposed cue.
- [Localization training results in individuals with unilateral severe to profound hearing loss](https://pubmed.ncbi.nlm.nih.gov/25457655/) describes a pilot with 11 participants and five sessions. Eight improved on at least one measure and three did not. This supports tracking individual outcomes. It does not establish transfer to a single headphone channel.
- [Updating spatial hearing abilities through multisensory and motor cues](https://pubmed.ncbi.nlm.nih.gov/32717425/) studied temporary occlusion in hearing adults. Separate acute adaptation and auditory spatial remapping experiments from evidence in long-term unilateral loss. Feedback belongs in training only.
- [Contralateral routing of signals disrupts monaural level and spectral cues](https://www.sciencedirect.com/science/article/pii/S0378595516306098) highlights the possibility that routing changes useful cues. Stereo program audio differs from a pair of ear microphones. Test intelligibility and naturalness as potential costs.
- [Sound Externalization, a review](https://journals.sagepub.com/doi/10.1177/2331216520948390) discusses the roles of binaural, spectral, room and movement cues. Monaural HRTF processing or reflections alone cannot be assumed to yield out-of-head sound. Keep externalization a separate endpoint.

Search themes included single-sided deafness spatial audio, unilateral hearing loss sound localization, monaural auditory spatial perception and directional hearing, spectral cues, auditory spatial remapping, sensory substitution, perceptual learning, stereo to mono spatial encoding, monaural HRTF processing and sound externalization. This is a targeted technical review, not a systematic review. Findings use public documentation, accessible article text and abstracts. No effect size is assigned to our algorithms.

## Existing technology and source inspection

| Reference | Observation | Implication |
|---|---|---|
| [Equalizer APO](https://sourceforge.net/projects/equalizerapo/) · [FilterEngine.cpp](https://sourceforge.net/p/equalizerapo/code/ci/main/tree/FilterEngine.cpp) | Separate initialization and processing, configuration transitions over frames. The project flags exclusive and ASIO limitations. | Prepare filters ahead of playback and fade changes. Independent implementation. |
| [HeSuVi](https://sourceforge.net/projects/hesuvi/) · [unit1.pas](https://sourceforge.net/projects/hesuvi/files/source/unit1.pas/) · [setup](https://sourceforge.net/p/hesuvi/wiki/Help/) | Pascal code emits channel matrices and selects convolution files for different rates. Depends on Equalizer APO and aims at binaural surround. | Preserve explicit channel roles. A later one-ear experiment needs the selected receiver from each direction, with independently licensed data. |
| [Microsoft SysVAD](https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/sysvad-virtual-audio-device-driver-sample/) · [WaveRT stream](https://github.com/microsoft/Windows-driver-samples/blob/main/audio/sysvad/EndpointsCommon/minwavertstream.cpp) | Simulated DMA, generated capture tone and render data save path. | A real bridge needs clocking and bounded memory transfer. Exclude all file capture and protect content. |
| [SwapAPO source](https://github.com/microsoft/Windows-driver-samples/blob/main/audio/sysvad/APO/SwapAPO/swapaposfx.cpp) · [APO implementation](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects) | Process lock, connection buffers, silent flags and channel handling illustrate an in-process effect. Current source lives under APO/SwapAPO. | Never block the audio thread. Validate negotiated layout and silent buffers. |
| [VB-CABLE](https://vb-audio.com/Cable/) · [license](https://shop.vb-audio.com/en/win-apps/11-vb-cable.html) | Public documentation describes forwarding a render endpoint to a recording endpoint. No vendor implementation source identified. | Useful routing model. No dependency, bundling or assumption of clock synchronization. |
| [APO architecture](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/audio-processing-object-architecture) · [WASAPI loopback](https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording) | Inline effects and copies of a render mix have different semantics. | See [routing decision](ARCHITECTURE.md). |

Other open projects reviewed for design options include [VisualAudioOverlay](https://github.com/mike-s-zaugg/VisualAudioOverlay) for visual sensory substitution, [OpenAL Soft](https://github.com/kcat/openal-soft) for spatial rendering and [libmysofa](https://github.com/hoene/libmysofa) for SOFA access. Visual feedback could teach an arbitrary cue but would invalidate a blinded trial. No source or data imported.

## Experiments worth funding next

Compare Static, adaptive Spectral and Reference on the same passages with centered speech and an independent lateral event. Include cases with little energy near 3200 Hz. Ask listeners to identify the original pan and separately rate speech clarity and timbre. The [measured attenuation](TEST_PLAN.md) describes the electrical signal only.

Test whether a personalized notch carries category information at a lower cost to central speech than broad head-shadow filtering. Measure novel stimuli and repeated days separately. Then test a small bank of single-receiver HRIRs at ±90°, ±45° and 0° with rear controls. Compare direct FIR with partitioned convolution and measure delay before adding reflections or phase changes. Reject an algorithm if recognition depends on loudness alone or speech quality deteriorates. Defer machine learning until held-out improvement over deterministic rules can be measured. See [test plan](TEST_PLAN.md) and [licenses](THIRD_PARTY_LICENSES.md).
