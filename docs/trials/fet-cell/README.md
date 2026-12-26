# Shared FET gain-control investigation, 2026-12-26

This is an isolated numerical/circuit prototype for the FET and OptoFET
projects, not an active DSP change or an approved hardware emulation.
Do not promote until component/level calibration, integrated feedback
and oversampling, all-buttons behavior, host tests and user approval.
Both projects currently detect pre-attenuator audio and apply ideal
digital dB gain. This experiment separates the variable-resistance cell
from the feedback detector and associated control dynamics.

## Evidence and model
- Universal Audio 1176LN manual, technical section/Fig. 4:
  https://media.uaudio.com/assetlibrary/1/1/1176ln_manual.pdf#page=31
  documents a 27k series resistor, shunt FET and detector after the
  gain-reduction stage. Later low-noise revisions improve linearity.
- Siliconix AN105, Fig. 6, generic voltage-controlled resistors:
  https://bpb-us-e1.wpmucdn.com/sites.gatech.edu/dist/e/466/files/2015/01/vishay_fet_cvr_an.pdf
  shows drain-to-gate correction. It motivates comparing zero and
  half signal correction, not claiming this is the exact LN circuitry.
- Onsemi 2N5457 typical curves:
  https://www.mouser.com/datasheet/2/308/2N5457-D-33159.pdf#page=4
  illustrates a nominal 5mA/3.5V cutoff device. This trial uses that
  nominal example rather than claiming a measured 1176 Q1.
- Bilateral square-law channel, cut off at either channel endpoint.
  The gate signal fraction alpha ranges 0 to 0.5; the two channel
  endpoint voltages are solved together with node KCL. In both-end
  conduction the quadratic has a direct stable root (linear when
  perfectly compensated), otherwise bracketed Newton. 1M load, .06V
  cutoff margin, gate calibration and input pad are provisional.
  The idealized gate network omits finite gate current/parasitics and
  actual LN components; forward-bias regions are explicitly flagged.
  Fixed insertion-loss normalization only; no signal-following makeup.

## Results (isolated, not whole-plugin)
- 86,352 static node tests across both signal polarities, 14 reduction
  commands, 8 amplitudes up to 63.1 normalized peak, 3 alpha values.
  Match 80-step reference bisection to max drain-voltage delta
  9.40e-12 V, max voltage-form KCL residual 9.99e-12 V (equivalent
  current residual 3.70e-16 A), 0 exhaustions and 0 forward-bias flags.
  Mean 2.005 evaluations. Nominal maximum attenuation 37.63 dB,
  not the 48 dB permitted by the existing all-buttons command.
- At normalized .126 peak and 1 dB reduction, uncompensated THD
  changes 4.43% -> 1.57% -> 0.523% for .1/.03/.01 V per FS at the
  cell input. For 3 dB reduction those are 3.36/0.991/0.330%.
  Ideal half drain correction cancels quadratic curvature while both
  ends conduct; at greater signals near cutoff it still distorts.
  Do not calibrate simply to make THD large: measure the actual input
  attenuator/transformer and expected low-level FET signal voltage.
- Fixed-gain cell CPU timing at varied command, about 21–23 ns/sample
  vs 2.9 ns for ideal exponential gain (isolated Linux thread CPU).
- Feedback experiment: express the existing normal-ratio soft-knee
  curve as a function of post-gain detector voltage (analytic inverse
  in the knee). A guarded implicit same-sample detector solve avoids
  one-sample oscillation at 20us attack. 72 reference comparisons
  across 48/192/384k, 4 ratios, 2 gate correction fractions, 3 attack
  positions, sine and noise, overload/mute: worst relative null
  -160.62 dB versus tight bisection, zero exhaustion, all tested
  gate voltages in reverse-bias scope. 2.13 mean outer iterations.
  For unfiltered amplitude steps, static GR essentially agrees in
  normal ratios, but applying the original RC times directly makes
  transients and particularly release too fast. At ratio 4, 800us
  attack, 100ms release, the original 63% GR attack is 593.75us and
  release 110.95ms; feedback variant 270.83us and 27.74ms. Scaling
  both RCs by ratio restores the tested release but makes attack too
  slow (1072.92us). Separate attack/release calibration needed.
  Tests use ideal rectifier and no sidechain HP/bell; the implicit
  solved filter/state must be incorporated before integration.
  Feedback core CPU ~142–178ns/sample vs 11–13ns for standalone
  ideal feedforward detector. Not full plugin or DAW CPU.
- All-buttons legacy gain law can have a negative output slope
  before its cap, so it cannot be reused as a monotone static inverse.
  Needs separate ratio interaction, timing and maximum GR modelling.
- 7kHz coherent 0.5 peak fixed-command alias stress at 48k host.
  Ideal frequency-domain lowpass/decimation to 48k versus 16x
  reference (not JUCE resampling). Worst relative difference across
  tested pads, correction factors, 1/3/6dB commands:
  1x -39.84 dB, 4x -83.00 dB, 8x -101.56 dB. Actual compressor
  gain modulation, transformer and line-stage nonlinearities not
  included. Full audio-path oversampling should be added before
  character changes are released. No Windows/DAW/listening tests.

## Reproduction
From repository root, in a temporary build directory:
```sh
D=$(mktemp -d)
for test in fet_test feedback_test fet_pad_test fet_alias_cpu; do
  g++ -O3 -std=c++17 -ISource docs/trials/fet-cell/$test.cpp -o "$D/$test"
done
"$D/fet_test"
"$D/feedback_test"
"$D/fet_pad_test"
"$D/fet_alias_cpu" "$D/alias.bin"
python docs/trials/fet-cell/alias_compare.py "$D/alias.bin" "$D/alias.csv"
```
Both repositories can reuse the same header once calibrated. The
active compressor processor, revision voicings, gain staging, stereo
routing, controls and version are untouched in this investigation.
