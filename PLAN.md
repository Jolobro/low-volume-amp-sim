# Low-volume amp sim: build plan

Source: Claude Doc https://claude.ai/artifact/VCf9R8JrF4P3xyukfcvKdw (copied 2026-12-14). The doc is the master copy; keep this file in step with it.

## Concept

The plugin is an Audio Unit for Logic Pro that recreates clean amps miked at the lowest volume setting: no distortion, only the amp's EQ voice and its dynamic "artifacts." Each amp is built around a measured voice curve (made by matching EQ to real miked recordings), not a gain-driven model.

Design principles:

- **No clipping anywhere.** Every stage is either a linear filter or a slow, level-dependent gain change.
- **The voice curve is the ground truth.** With the tone controls at the reference setting, the plugin must match the voice curve exactly.
- **Controls copy the real amp.** Each amp shows the tone controls its real panel has (for example, Cut on the Vox), plus a shared set of plugin controls.
- **Shared controls on every amp:** Artifacts, Master Volume, Low Cut and High Cut. (The Real / Refined switch was removed on 2026-12-16: only the Refined curve is used.)
- **Owned amps are measured; other amps are approximated.** Amps the user doesn't own get voice curves built from published speaker and mic data, then tuned by ear.

## Signal flow

Audio passes through six stages in the same order as a real amp, speaker and mic:

1. **Input trim and meter.** Sets the guitar level the Artifacts stage reacts to. Calibrated so a typical DI peaks around -12 dBFS.
2. **Tone-control delta.** The modeled tone stack's response at the current knob settings, divided by its response at the reference setting. Neutral (flat) when the knobs are at the reference.
3. **Artifacts.** Sag, bloom, low-end give and transient softening. It sits after the tone stack, where the real power section sits.
4. **Voice curve.** The amp's speaker + mic + room voice from the Pro-Q curve, for the selected input channel.
5. **Low Cut and High Cut.** User filters with variable slope (Off, 6–48 dB/oct). They replace the voice curve's own cuts rather than stacking on them, and default to the Refined voice's cut settings, so the default sound is still exactly the curve. (Added early, during Phase 2.)
6. **Master Volume.** Output level only.

Mono in, mono out for the tube amps. The JC-40 can run in stereo later if its chorus is added.

## Amp lineup and controls

Version 1 ships the four owned amps. Each one shows only the tone controls its real panel has. A Mid knob appears only on amps that really have one; amps without one rely on the shared filters or an external EQ.

| Amp | Circuit | Tone controls | Artifacts character | Voice source |
|---|---|---|---|---|
| Vox AC30TB (Greenbacks) | Tube, EL84, no negative feedback | Treble, Bass, Cut (Top Boost channel) | Most sag and bloom; spongy | Your Pro-Q curves |
| Fender Deluxe Reverb | Tube, 6V6, tube rectifier | Treble, Bass | Medium sag; soft attack | Your Pro-Q curves |
| Fender Deluxe 85 | Solid state | Confirm from manual or schematic | Minimal; stiff | Your Pro-Q curves |
| Roland JC-40 | Solid state, stereo | Treble, Middle, Bass; Bright switch to confirm | Near zero; very stiff | Your Pro-Q curves |

Not in version 1: built-in reverb and chorus. (The AC30's vibrato and tremolo were added on 2026-12-16.) Amps you don't own come after version 1 (see the build phases).

## Voice curves

Each amp's voice is rebuilt as a cascade of minimum-phase filters from its exact Pro-Q band values. Zero latency, light CPU, and the right phase behavior for a speaker and mic.

- **Source data:** for every Pro-Q band, the type, frequency, gain, Q and slope, plus the output gain. Take them from the Pro-Q preset files or by reading each band off the plugin. Screenshots aren't precise enough.
- **Filter design:** Pro-Q's filters don't "cramp" near the top of the audio range the way textbook biquads do. Use a matched design (for example, Vicanek-style matched biquads) or oversample, so the response holds up above 10 kHz at 44.1 and 48 kHz.
- **Reference render:** bounce a single-sample impulse through each Pro-Q preset in Logic at 48 kHz. That gives the exact target response, without needing any guitar recordings. Phase 1 compares the plugin against it.
- **Pro-Q 4 bell shapes (worked out with the Deluxe 85):** bells store a Slope that makes them flat-topped. The formula is now known and built in (`proQBell` in `Source/VoiceCurve.cpp`): it predicts the AC30 bounces to within 0.1 dB rms (40 Hz-10 kHz) with nothing fitted. So voices are built straight from the preset and a bounce is only a cross-check. The AC30 Refined voice still uses its earlier fit to the bounce (`AmpTool fitbounce`). The preset's Output Level is part of the voice.
- **One voice per input channel,** from the Refined (smoothed) curve. The Real curves were dropped on 2026-12-16; they're still in git history and the presets.
- **Stored as data:** curves live in a JSON file per amp. New amps or revised curves need no code changes.

## Input channels (AC30)

Built 2026-12-16: Brilliance, Normal and Vib-Trem, chosen by the input jacks. Each amp lists its channels in its JSON file (`channels`); an amp without a list has one.

- **Brilliance** is the original Refined curve, unchanged, and the default.
- **Normal** is the Refined curve plus the smoothed difference between your Normal and Bright presets (Center and Side averaged), built with `Tools/derive_channel.py` and levelled to the same loudness. Treble and Bass work on every channel, by choice (2026-12-16): on most AC30s they belong to the Top Boost circuit, which only Brilliance goes through. At 5 they change nothing on any channel.
- **Vib-Trem** has no measurement. It uses the Normal voice plus the published circuit (`Source/Vibrato.cpp`, from M. Zollner, *Physics of the Electric Guitar*, 10.8.2): two all-pass networks at 1040 and 4700 Hz with the oscillator crossfading between them, or one of them alone for tremolo, then a high-pass. A Vib + Trem mode runs both from the same oscillator (an extra; the real amp has one or the other). Speed is 0.5-12 Hz (the real amp's is about 4-12). Depth stands in for the amp's internal trimmer; how far that is usually set is unknown, so its default (7) needs tuning by ear.
- **Presets against the circuit:** with a 500 pF Bright coupling capacitor, a 220 pF bright capacitor and Top Boost at 5/5, the JMI circuit predicts the Normal-minus-Bright difference of the presets to within about 2.5 dB from 60 Hz to 15 kHz. That also supports noon as the Treble and Bass reference.
- `AmpTool vibrato` runs the checks.

## Tone controls and reference settings

Tone knobs apply only the *change* from the setting the voice curve was captured at, so the curve is always reproduced exactly at the default knob positions.

**How the delta works**

- The real tone stack (plus the Cut and Bright circuits) is modeled from the amp's schematic as a small passive filter. Component values come from the schematic and must be double-checked.
- The plugin computes the circuit's response at the current knobs and at the reference knobs, then applies the difference.
- Each knob's default position is the reference setting, so a freshly loaded preset sounds exactly like the voice curve.
- Avoid reference settings at a knob's extreme (fully down), because the circuit can have deep notches there that can't be cleanly undone.

**Reference settings: centered knobs**

The knob settings used for the AC30 curves are unknown, so each knob's reference is a nominal position chosen to match typical use, and the knob's default always means "exactly as recorded."

- **Treble and Bass:** reference at noon. The default position reproduces the curve, and turning either way changes the tone as the real circuit would from noon.
- **Cut:** reference near the low end (around 8–9 o'clock). The recorded curve keeps a strong presence lift out to about 7 kHz, which suggests Cut was low, so the knob mostly has room to darken.
- **As built for the AC30 (Phase 3):** component values come from the 1961 JMI drawing OS/010 (50 pF, 100k, 2 x .022 uF, 10k, 1M log pots), and the model matches a published simulation of the same circuit. References are Treble 5, Bass 5, Cut 1.5 (0-10 scale), stored in `Amps/ac30.json`. The pot tapers (10% at half rotation) and the Cut wiring are assumptions. `AmpTool tone` runs the checks.
- **Deluxe 85 (approximation):** its schematic couldn't be found, so Treble, Mid and Bass use the standard Fender passive network (250 pF, 100k, 0.1 uF, 0.047 uF, 250k/250k/10k) with all references at 5. Replace it if the schematic turns up.
- **One set of knobs per amp:** every amp has its own tone and cut parameters, so switching amps keeps each amp's settings.
- **Other amps:** use the real settings where they're known; otherwise apply the same rule (noon, or a position suggested by the curve).

The cost of a nominal reference is only that a knob's range may be slightly off from the real amp's, for example a little more room to turn up than the real Treble has. The default sound is never affected. If more precision is wanted later, the reference can be estimated by fitting the modeled tone stack, plus published Greenback and mic responses, to the curve's broad shape. That's optional and not planned for version 1.

## Artifacts knob

Artifacts is a non-linear compressor made of four distortion-free behaviors. One knob scales all four, and each amp has its own voicing.

| Behavior | What it does | How it's built |
|---|---|---|
| Sag | Level drops briefly after hard hits, then recovers | Envelope follower driving gain reduction, with a slow, program-dependent release (roughly 50–400 ms) |
| Bloom | Note settles after the attack, then swells back | Second slower envelope that lifts gain slightly as sag recovers |
| Low-end give | Bass compresses more than mids on heavy picking | Two-band split (around 150–250 Hz); extra gain reduction on the low band |
| Transient softening | Sharpest pick attacks are rounded off | Fast peak-sensitive gain reduction, a few milliseconds, applied gently |

Rules:

- Gain only moves slowly or gently, so no audible distortion is added.
- All behavior is driven by the input level after the input trim, not by Master Volume.
- Artifacts at 0 is fully transparent and bypasses the stage.
- Per-amp voicing is stored with the voice curve: the AC30 gets the most sag and bloom, the Deluxe Reverb a medium amount, and the solid-state amps very little.
- A later version can add an advanced panel exposing the four amounts separately.
- **As built (Phase 4):** `Source/Artifacts.cpp`, with each amp's four amounts in its JSON file. The knob defaults to 0, where the audio is bit-for-bit untouched. Slight distortion is acceptable when the knob is up (decided 2026-12-15); as built, the loudest added harmonic of a steady note is below -130 dB. A shared Sensitivity knob shifts the level the stage reacts to without changing the audio, and takes the place of the input trim; the meter marks the -12 dBFS target. Voicing still needs tuning by ear on real DI tracks. `AmpTool artifacts` runs the checks.

## Tech stack and project setup

The plugin is built with JUCE and CMake in C++ on a Mac, as an Audio Unit (AUv2) for Logic Pro.

- **Machine:** your Mac with Xcode and its command-line tools installed. Claude Code runs there.
- **Framework:** JUCE (current release), set up with CMake. JUCE provides the AU wrapper, parameters, GUI and DSP helpers.
- **Formats:** AU for Logic. A Standalone app build is also useful for quick testing. VST3 is optional.
- **Architecture:** universal binary (Apple Silicon and Intel).
- **Validation:** Apple's `auval` tool must pass before every test in Logic.
- **Signing:** not needed for personal use on your own Mac.
- **Project layout:** `Source/` for code, `Amps/` for one JSON file per amp (voice curves, reference settings, Artifacts voicing), `Tests/` for offline response tests.
- **Version control:** a git repository from day one, so every change Claude Code makes can be reviewed and undone.

## Build phases

Seven phases, each ending with a check that must pass before the next one starts. The AC30 is built first, all the way through, as the template for the other amps.

1. **Empty plugin.** A JUCE AU that passes audio unchanged.
   - Check: `auval` passes; it loads on a guitar track in Logic and nulls against the dry signal.
2. **AC30 voice curves.** Real and Refined curves from the exact Pro-Q band values, with the voice switch (since replaced by input channels).
   - Check: the plugin's response matches the Pro-Q impulse bounce within 0.5 dB from 40 Hz to 16 kHz, at 44.1, 48 and 96 kHz.
3. **AC30 tone controls.** Treble, Bass and Cut as deltas from the reference setting.
   - Check: at default knobs the response is identical to phase 2; turning each knob moves the curve the way the modeled circuit predicts; no clicks when knobs move.
4. **Artifacts.** Sag, bloom, low-end give and transient softening, voiced for the AC30.
   - Check: at 0 the plugin nulls against phase 3; at maximum, a sine test shows no added harmonics above the noise floor; your ears approve on real DI tracks.
5. **Shared controls and GUI.** Input trim and meter, Low Cut, High Cut, Master Volume, a simple panel per amp, and presets.
   - GUI built (2026-12-16): each amp's control panel above a strip of its grille cloth, drawn in code (`Source/AmpLook.cpp`). An amp picks its style with `look` in its JSON file. Mockups are in `Design/gui-ideas/`. A button swaps the grille for the live EQ curve (`Source/EqView.cpp`), computed from the same filters as the audio, with the input's and output's live spectra behind it (from a copy, so no latency). Master volume is in (per amp, off to +12 dB, 0 dB at the middle). Still to do: presets.
   - Check: settings save and recall with the Logic project; automation works; CPU stays low with 10 instances.
6. **Remaining owned amps.** Deluxe Reverb, Deluxe 85 and JC-40, using the AC30 as the template.
   - Check: the same checks as phases 2–4 for each amp.
7. **Amps you don't own.** Voice curves from published speaker and mic data, tone stacks from schematics, tuned by your ears.
   - Check: you're happy with them in A/B listening against reference recordings you trust.

## Testing

Every change is checked offline by measuring responses, and finally by ear in Logic.

- **Response tests:** a small command-line tool renders each amp's frequency response at chosen knob settings and compares it to the targets. Claude Code runs these after every change.
- **Null tests:** with Artifacts at 0, the plugin minus a pure EQ version should cancel to silence.
- **Distortion check:** run a sine sweep through Artifacts at maximum and confirm no new harmonics appear.
- **Sample rates:** 44.1, 48, 88.2 and 96 kHz.
- **Stability:** fast knob sweeps and automation produce no clicks, zipper noise or level jumps.
- **Listening:** A/B the plugin on your own DI tracks against the matching miked tracks, level-matched. Describe any differences in plain terms (for example, "too much 3k") and Claude Code adjusts.

## Open questions and inputs needed

- [ ] Pro-Q preset files (or exact band values) for every curve, Real and Refined
- [ ] Knob settings for the Fender and Roland curves, if known (the AC30 uses centered references)
- [ ] Impulse bounces through each Pro-Q preset at 48 kHz
- [ ] Which AC30TB channel the curves use (Top Boost assumed)
- [ ] Deluxe 85 and JC-40 panel controls, to confirm the tone controls
- [ ] Which amps you don't own to add after version 1
- [ ] Whether any built-in effects (Deluxe Reverb spring reverb, JC chorus) belong in a later version
- [ ] A few DI + miked track pairs for listening tests
