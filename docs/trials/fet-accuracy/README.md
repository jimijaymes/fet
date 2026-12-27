# Generic FET circuit / oversampling trial — 2026-12-27

This is a separately named VST3 trial, not a production release or a
hardware-validated 1176. Both FET and OptoFET share FetCell.h (previous
reference) and FetFeedback.h (new kernel). The target is the generic
feedback gain cell before revision-specific modelling. A future Rev F
front end with Rev A Class A line amplifier/output iron is desirable;
not implemented here because the existing output amplifier still
follows the global revision. The original amplifier/iron models are
otherwise retained.

## Circuit and control
- Same nominal bilateral square-law JFET, 27k series, provisional 1M
  load, 5mA / 3.5V device, 60mV cutoff margin. See the prior trial
  for sources and limitations. This is not an identified measured Q1,
  and junction current, capacitances and exact LN circuit are omitted.
- Solve all three channel conduction regions analytically, including
  polarity inversion. Stable quadratic formulas or passive divider;
  no iterative solve at the drain node.
- Provisional 10mV per normalized full-scale unit and 0.25 gate signal
  fraction for both plugins and all normal FET ratios/revisions.
  No claim that these are real revision-specific component values.
- Post-attenuator peak detector; HP/bell represented as an affine
  function of the candidate output with previous filter state. State
  updated once per accepted sample. Implicit negative-feedback root;
  conservative causal fallback (previous gate, then update detector)
  when opposite-polarity filter memory could produce positive feedback
  and multiple same-sample roots. LUT guard uses 10uV margin.
  This fallback is a numerical discretization choice, not a measured
  analog circuit; extreme EQ may use it frequently. Oversampling
  reduces the time-step error, not physical modelling uncertainty.
- 2048 cubic segments per ratio/knee, precomputed before audio
  callbacks. Analytic end slopes, precomputed interpolation coefficients.
  Maximum commanded GR bounded at nominal device's 37.63 dB.
- Separate attack and release scale calibrated to the previous digital
  compressor at a 12 dB step, not measured hardware timing. Different
  behavior at low/high GR is expected; especially wide knee release.
  At 192 kHz and 800us nominal attack/100ms release, reference 12dB
  step attack across 12 ratio/knee settings agrees within ~1%; release
  within ~0.15%. Other levels are not timing-matched; see CSV.
- FET Clean and ALL BUTTONS IN remain previous feedforward/ideal gain
  paths; all-buttons needs separate modelling, not an invalid inverse.
  Gain-reduction makeup, colour and line stage remain existing models.
  Switching path seeds alternate envelope; not guaranteed seamless.

## Real resampling
- FET: selectable 1/2/4/8x default 4x around whole wet nonlinear path,
  including transformers, gain reduction and output amplifier.
- OptoFET: reuse existing whole-chain 1/2/4/8x, default 4x.
- JUCE halfband polyphase IIR, integer latency, fixed reported
  latency equal to max mode; outer block chunking; allocated at prepare.
  Separate identical dry resampler when oversampling on; both branches
  receive equal delay padding. This prevents resampler phase
  cancellation with parallel mix: at 48k/4x 20kHz the old
  integer-delay-only dry blend had -11.34dB at 50% mix; matched dry
  identical to wet resampler's linear response in impulse test.
  Dry at non-1x inherits IIR phase; OS switch resets new resampler and
  is not yet verified click-free. 6 host samples max in local JUCE
  8.0.6 test; actual plugin reports measured initialization latency.
- Hoisted invariant transformer and time constants in both processors,
  plus invariant optical poles and makeup. No optical model change.
- Trial VST3 product name/bundle/code differ from production.

## Verification (isolated kernel and real JUCE resampling)
- 600,000 static comparisons vs original bisection: max drain voltage
  delta 1.51e-14V, max voltage-form KCL residual 5.68e-14V.
  60 deliberately huge raw voltage/device cases enter forward gate
  scope (not modelled). This is a numeric check, not device validation.
- 432 dynamic reference configurations (four ratios, three knees,
  two attack positions, 3 rates, 2 gate fractions, three filter
  settings up to +18dB Q=8 at 12kHz), 3.456 million samples.
  High-precision bisection and exact-control path compared to LUT path
  under same causal guard. Worst relative RMS difference -127.08dB,
  max GR error 9.15e-5dB, zero exhausted solves or forward flags.
  Prior unguarded variant had two multi-root failures at 1x; guard added.
- 432 overload cases up to 1024 normalized peak, pad .001-.03,
  48/192/384k rates, fast/slow attacks; no forward flags or exhausted
  solves in tested dynamic cases. No assertion outside tested scope.
- Coefficient precompute only: 6 million table values and 1.152
  million sine/noise feedback samples bit-identical to original
  interpolation evaluation. LUT versus analytic is NOT bit-identical.
- JUCE 8.0.6 actual IIR/FIR oversampling test: 48k stereo, 256 samples,
  fixed 1dB GR stress and dynamic 4:1 fast attack. 7kHz .5 peak
  sine, 2s settle, 0.2s coherent FFT, alias metric residual outside
  DC/7/14/21kHz relative to fundamental. Dynamic alias from rectifier
  modulation as well as nonlinear cell. See os_alias.csv; reference
  16x not a production option. CPU ns per *stereo host sample* in
  os_cpu_median.csv (median of 3 runs), includes matched dry resampler
  but excludes amplifier/iron, optical stage, host overhead and
  final dry/wet ring. Linux wall-clock, not Windows/DAW CPU.
- C++ syntax checked processors/editors using available JUCE headers;
  Windows CI and listening/DAW tests are separate. No claim to
  hardware matching. Production branches remain unchanged.

## Reproduction
From repository root, using a C++17 compiler:
```sh
D=$(mktemp -d)
T=docs/trials/fet-accuracy
for t in accuracy_test lookup_bit_test timing_test overload_test; do
  g++ -O3 -std=c++17 -ISource "$T/$t.cpp" -o "$D/$t"
  "$D/$t"
done
```
For os_test and mix_test compile against JUCE dsp, audio_formats,
audio_basics, core modules, plus core_CompilationTime.cpp; use
JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1, JUCE_USE_CURL=0,
JUCE_WEB_BROWSER=0, JUCE_USE_FLAC=0, JUCE_USE_OGGVORBIS=0,
-O3 -DNDEBUG and link pthread/dl/rt on Linux. Link each test separately.
Run os_test with raw output file argument, then
`python docs/trials/fet-accuracy/os_analyse.py os_test.csv audio.bin os_alias.csv`.
Run three repeats to compute median CPU. mix_test emits the impulse
frequency-domain matched/unmatched parallel result directly.
