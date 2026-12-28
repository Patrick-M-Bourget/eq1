# Bell bandwidth and treble comparison

[eq1 #376](https://github.com/Patrick-M-Bourget/eq1/issues/376) · [Plugkit #639](https://github.com/Patrick-M-Bourget/plugkit/pull/639)

## Translating a setting

For a static 12 dB/oct Bell near 1 kHz, start with **Pro-Q 4 Q ≈ eq1 Q × √2**. Going the other way, divide the Pro-Q value by √2. For example, Pro-Q 4 at Q 1 corresponds to eq1 at about 0.707. The existing eq1 Q scale stays in place. This is a measured conversion for the tested settings. It does not apply to every Shape or guarantee matching curves near Nyquist.

We measured bandwidth between the two frequencies at half the requested gain in dB. At 1 kHz across the three rates, five Q settings and four gains below, dividing Frequency by bandwidth gave Pro-Q 4 between 0.70696 and 0.70742 times eq1's measured Q with equal dials. With the conversion the ratio was 0.99816 to 1.00016. A 1 kHz +6 dB Bell at 48 kHz and Q 1 gave +1.885 dB at 500 Hz in eq1. Pro-Q measured +2.830 dB at Q 1 and +1.884 dB at Q √2.

## What changed

The former design matched the requested gain at Frequency but the actual peak could fall below that frequency. For a +6 dB, Q 1 Bell at 48 kHz the observed peak locations in Hz were

| Frequency | Before | Updated | Pro-Q 4 at Q √2 |
|---:|---:|---:|---:|
| 1,000 | 1,000 | 1,000 | 1,000 |
| 8,000 | 7,922 | 7,999 | 7,995 |
| 12,000 | 11,711 | 12,000 | 11,984 |
| 16,000 | 15,223 | 16,000 | 15,981 |
| 20,000 | 18,220 | 20,000 | 19,861 |

**Existing sessions can sound different on high Bells.** The stored settings, parameter ranges and latency are unchanged. At 16 kHz in this example, the change moves the 12 kHz reading from +4.988 to +4.434 dB and the 20 kHz reading from +4.456 to +4.634 dB. Pro-Q 4 gave +4.370 and +5.008 dB. Use the measured response for close comparisons near Nyquist.

## Accuracy against the analog target

The [analog Bell](filter-design.md) is the design reference per ADR 0001. Every measurement below compares against that same target at eq1's stated Q. Values are maximum absolute errors in dB over 20 Hz through 20 kHz across 100 settings per rate. The Pro-Q column uses the conversion above.

| Rate | Before | Updated | Pro-Q 4 |
|---:|---:|---:|---:|
| 44.1 kHz | 2.714 | 0.861 | 0.914 |
| 48 kHz | 2.032 | 0.802 | 0.535 |
| 96 kHz | 0.359 | 0.280 | 0.161 |
| Mean of all 300 per-setting maxima | 0.391 | 0.213 | 0.131 |

With a 0.001 dB comparison tolerance, 130 per-setting maxima improved, 78 were unchanged and 92 increased. The largest increase was 0.092 dB at 44.1 kHz, 16 kHz, Q 4, 12 dB magnitude. The updated design improves the worst case and peak location, while Pro-Q still has the lower mean error in this band. The comparison covers static magnitude only. It establishes neither phase equivalence nor listening preference.

## Reproduce

The [original](../../tools/filter-lab/evidence/before.csv) and [updated](../../tools/filter-lab/evidence/eq1.csv) eq1 VST3s used eq1 5cec9b8 with Plugkit 455802b and f6f30aa (merged as 4cfcc59) respectively. The [reference](../../tools/filter-lab/evidence/pro-q.csv) was FabFilter Pro-Q 4 v4.13. Runs used Apple silicon Release, JUCE 9.0.3, LTO off, Python 3.12, NumPy 2.6.0 and Pedalboard 0.9.26. No proprietary files are included.

From the eq1 root, check the committed evidence with only Python's standard library. The second command runs the wider analog lab.

```sh
python3 tools/filter-lab/check_bell.py
python3 tools/filter-lab/filterlab.py bell --q 0.025 0.1 0.71 1 2 10 40
```

For fresh measurements use a clean build and empty output folder. Keep FETCHCONTENT_SOURCE_DIR_PLUGKIT unset to test the repo pin. For a specific prior checkout, configure a separate build with -DFETCHCONTENT_SOURCE_DIR_PLUGKIT pointing to that directory. Run each VST3 in its own process to avoid sharing identifiers. Use your authorized local Pro-Q installation for reference recapture or omit that command and the --pro-q argument to reuse the saved reference.

```sh
cmake -S . -B build-bell -G Ninja -DCMAKE_BUILD_TYPE=Release -DEQ1_LTO=OFF
cmake --build build-bell --target eq1_VST3 eq1_engine_tests
build-bell/tests/eq1_engine_tests
python3.12 -m venv build-bell/venv
source build-bell/venv/bin/activate
python -m pip install numpy==2.6.0 pedalboard==0.9.26
(cd tools/filter-lab && python -m unittest test_bell)
python tools/filter-lab/vst_bell.py eq1 build-bell/plugin/eq1_artefacts/Release/VST3/eq1.vst3 build-bell/eq1.csv
python tools/filter-lab/vst_bell.py pro-q "/Library/Audio/Plug-Ins/VST3/FabFilter Pro-Q 4.vst3" build-bell/pro-q.csv
python tools/filter-lab/check_bell.py --eq1 build-bell/eq1.csv --pro-q build-bell/pro-q.csv
```

* Use a single static stereo Bell in Zero Latency with Auto Gain off. Test 1, 8, 12, 16 and 20 kHz at Q 0.5, 1, 2, 4 and 10, Gain ±6 and ±12 dB. Run each rate above. Pro-Q runs twice per setting, with equal and converted Q.
* Each reset receives one second of stereo samples, with a 0.125 impulse at index 8192 and 512-frame blocks. The host checks the parameter writes, stereo agreement, finite samples and tail decay. A one-second FFT normalized to impulse amplitude gives 1 Hz bins. Inspect startup state and normalized controls if plugin versions change.
* CSV scale multiplies the base Q. control_q is the displayed value. width_q uses interpolated half-gain crossings and stays blank if the upper crossing lies outside the spectrum. extreme_hz is the strongest boost or cut bin. max_error_db spans DC through Nyquist. audio_error_db covers 20 Hz through 20 kHz.
* check_bell.py requires complete grids, gain accuracy within 0.001 dB, agreement with the Python model at eight probes within 0.001 dB, 1 kHz bandwidth agreement within 0.5%, and an extremum within 1 Hz from 0.35 to 0.91 Nyquist. The updated grid must stay within 1 dB of the target in the audio band and within 10% of the absolute gain across the full spectrum. The wider C++ suite has separate tolerances. Use the [shared regression procedure](https://github.com/Patrick-M-Bourget/plugkit/blob/4cfcc5941ed4979a70fcbff0a1f4f37eec14fab1/docs/BELL-RESPONSE.md) to verify the filter independently.
