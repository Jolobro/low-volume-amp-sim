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
4. **Voice curve.** The amp's speaker + mic + room voice from the Pro-Q curve, for the selected input channel, then the change made by the selected speakers.
5. **Low Cut and High Cut.** User filters with variable slope (Off, 6–48 dB/oct). They replace the voice curve's own cuts rather than stacking on them, and default to the Refined voice's cut settings, so the default sound is still exactly the curve. (Added early, during Phase 2.)
6. **Master Volume.** Output level only.

Mono in, mono out for the tube amps. The JC-40 can run in stereo later if its chorus is added.

## Amp lineup and controls

Version 1 ships the four owned amps. Each one shows only the tone controls its real panel has. A Mid knob appears only on amps that really have one; amps without one rely on the shared filters or an external EQ.

| Amp | Circuit | Tone controls | Artifacts character | Voice source |
|---|---|---|---|---|
| Vox AC30TB (Greenbacks, or Alnico Blues) | Tube, EL84, no negative feedback | Treble, Bass, Cut (Top Boost channel) | Most sag and bloom; spongy | Your Pro-Q curves |
| Fender Deluxe Reverb | Tube, 6V6, tube rectifier | Treble, Bass | Medium sag; soft attack | Your Pro-Q curves |
| Fender Deluxe 85 | Solid state | Confirm from manual or schematic | Minimal; stiff | Your Pro-Q curves |
| Roland JC-40 | Solid state, stereo | Treble, Middle, Bass, Bright switch | Near zero; very stiff | Your Pro-Q curves |
| Fender Twin Reverb (not owned) | Tube, 6L6GC x4, solid state rectifier, strong feedback | Treble, Middle, Bass, Bright switch | Little sag; stiff for a tube amp | Your Deluxe Reverb curve + circuit differences |
| Mesa/Boogie Trem-O-Verb, Clean mode (not owned) | Tube, 6L6 x4, tube rectifiers, strong feedback | Treble, Mid, Bass, Presence | A little more sag than the Twin | Your Deluxe Reverb curve + circuit and speaker differences |
| Fender Hot Rod DeVille 212, Normal channel (not owned) | Tube, 6L6GC x2, solid state rectifier, light feedback | Treble, Middle, Bass, Presence, Bright switch | A little more give than the Twin | Your Deluxe Reverb curve + circuit and speaker differences |
| Mesa/Boogie TriAxis + Strategy 500, Rhythm Green mode (not owned) | Tube rack preamp and power amp, six output tubes a side, solid state rectifier | Treble, Middle, Bass, Presence | The least sag of the tube amps | Your Deluxe Reverb curve + circuit and speaker differences |
| Gallien-Krueger 800RB + Ampeg SVT 8x10, for bass (not owned) | Solid state, 300 W | Treble, Hi-Mid, Lo-Mid, Bass, Contour and Hi Boost switches | Near zero; stiff | Published speaker data + the mic and room of your Deluxe Reverb curve |
| Marshall 1962 "Bluesbreaker" combo (not owned) | Tube, 5881 x2, GZ34 tube rectifier, moderate feedback | Treble, Middle, Bass, Presence | Between the DeVille and the Deluxe Reverb | Your Deluxe Reverb curve + circuit and speaker differences |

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

## Speakers (AC30)

Built 2026-12-16: Greenback (the default) or Alnico Blue, chosen by a menu on the grille. It works on every channel.

- **Greenback** is what the curves were recorded with, so it changes nothing: the audio is bit-for-bit the same as without the choice.
- **Alnico Blue** has no measurement of your own. It adds the smoothed difference between Celestion's published curves for the Blue and the G12M Greenback (`Tools/celestion_curves.json`, read off the graphs on their product pages), fitted with `Tools/derive_speaker.py`. Your mic, room and amp stay in the sound. The main changes are a stronger 2.5 kHz peak, less at 3-4 kHz, more at 5-8 kHz and about 1 dB less below 150 Hz.
- **Level:** the published curves make the Blue about 1.5 dB louder. That's levelled out, so the two can be compared fairly.
- **Not modelled:** any difference in how the two speakers compress. Artifacts is the same for both.
- **Vintage 30** (added 2026-12-19) is made the same way, from Celestion's curve (T3903) minus the Greenback's. Against the Greenback it has about 3 dB more at 1.5 kHz, 2-4 dB less from 3.5 to 6 kHz and up to 2 dB less around 100 Hz.
- Speakers are listed in the amp's JSON file (`speakers`); the first is the one recorded. `AmpTool speakers` runs the checks. A recording of the AC30 through Blues would replace the approximation.

## Every speaker on every amp

Added 2026-12-20. All 13 speakers (12, then the Ampeg SVT 8x10 on 2026-12-21) are in every amp's menu, each tagged with the amp it belongs to, such as "Vintage 30 (Trem-O-Verb)" (`from` in the JSON files). `Tools/derive_all_speakers.py` adds whichever ones an amp lacks, after those already there, so saved projects keep their choice and existing entries keep their sound.

- **How:** the same as before: the published difference from the speaker the amp was recorded or built with, and the output stage's effect where it's modelled, levelled to the same loudness.
- **Fender Special Design (Deluxe 85):** the user's photo shows a blue Fender label with no maker's code. Eminence's Legend 1258 still stands in for it. Through the SM57 preset, the amp's recording is within 2.0 dB rms of that curve from 100 Hz to 3.5 kHz. A code on the frame starting with 67 would confirm Eminence.
- **Roland Heavy-Duty (JC-40):** no published curve was found, so this is an estimate: the JC-40 presets (Center and Side averaged), less its circuit, less the mic and room. Those come from the Deluxe Reverb's SM57 preset. Only the broad shape from 100 Hz to 6 kHz is used. It's 5 to 10 dB brighter than an average guitar speaker at 3-6 kHz, some of which may be mic position. Tune by ear.
- **Which mic:** the user thinks an SM57 was used for the Deluxe 85 and JC-40. Of the SM57, RE20, Beta 58A and AT4033, it gives the most believable speaker for all seven presets checked, by about 1 dB rms over the RE20. That supports it but doesn't prove it.
- **Not modelled:** cabinets. The JC-40's 10-inch pair in a Twin still sounds like the Twin's cabinet and room.
- **CPU:** only the selected speaker runs (and the old one during a crossfade), so the longer list costs nothing.

## Vintage 30 on every amp

Added 2026-12-19. The AC30, Deluxe Reverb and Twin Reverb each have it in their speaker menu, and the Trem-O-Verb's voice was already built with it, so that amp had no menu until 2026-12-20.

- **Deluxe 85:** its own speaker (the default: the recording, untouched) was first listed as Original. The original speaker isn't known for sure. A repairer of one took it for an Eminence of the Legend type, so Eminence's published Legend 1258 curve (`Tools/eminence_curves.json`) stands in for it. Because it's a stand-in, only the broad difference is used (0.3 octave smoothing), without the Legend's own steep drop at 4 kHz. If the label on the speaker says otherwise, rerun `Tools/derive_speaker.py` from the right curve.
- Needs tuning by ear, the Deluxe 85 most of all.

## Deluxe Reverb

Built 2026-12-19 from your own recording (`Tools/derive_deluxe.py`). Two input jacks choose the channel: Vibrato (the default) or Normal.

- **Vibrato voice:** your refined curve (`RE20 Deluxe Vib.ffp`), band for band, with only its level changed (-3.2 dB, to be as loud as the AC30). Low Cut and High Cut start at the curve's own cuts (97 Hz, 10.09 kHz).
- **Open on top (2026-12-21):** the treble the voices take away themselves (the bells marked `rollOff` in the amp's JSON) is tied to High Cut. At its default and below, the sound is exactly the recorded curve. Turned up from there, those bells fade out, and at 20 kHz or with the slope off they're gone: both channels are then level with the mids above 5 kHz. The other speakers' own roll-off stays. `AmpTool rolloff` checks it.
- **Normal voice:** the Vibrato voice plus the smoothed difference between your Normal and Vibrato presets, averaged over the RE20, SM57 and Beta 58A pairs (`Tools/derive_channel.py`) and levelled to match. The three pairs agree to within about 1 dB. Against Vibrato it has 4 dB less at 2.5 kHz, 10 dB less at 6.5 kHz and 1 dB more bass, before levelling. The Vibrato channel's 47 pF bright capacitor, with Volume at 5, explains a bit more than half of that; how the knobs were set for the recordings isn't known. `AmpTool channels` runs the checks.
- **Tone controls:** Treble and Bass, solved from the AB763 drawing: the Twin's network with a fixed 6.8k where its Middle pot is. The real amp has no Middle or Bright control on either channel. One pair of knobs serves both channels here; the real amp has a pair for each. Both references are at 5, since the settings used for the recording are unknown.
- **Speakers:** the same list as the Twin. Jensen C12K is the default and changes nothing; it's assumed to be what was recorded. The others are the published differences from it, worked out with the Deluxe's own output stage, which has less feedback.
- **Artifacts:** between the AC30 and the Hot Rod DeVille (sag 4.2 dB). These amounts are estimates and need tuning by ear.
- **Left out:** reverb and tremolo.

## Twin Reverb

Built 2026-12-16 without any recording of a Twin (`Tools/derive_twin.py`). Needs tuning by ear.

- **Voice:** your refined Deluxe Reverb curve (`RE20 Deluxe Vib.ffp`) plus what differs between Fender's AB763 drawings for the two amps: the Twin's 10k Middle pot instead of a fixed 6.8k, no always-on 47 pF bright capacitor, and a stiffer output stage. The rest of the Vibrato channel uses the same parts.
- **Open on top (2026-12-16):** the voice has no treble roll-off of its own. It is all in the High Cut knob's default (4.39 kHz, 12 dB/oct), which matches the derived curve to within 3 dB (0.9 dB rms). Turning High Cut up, or its slope off, leaves the highs level with the mids.
- **Assumed:** your Deluxe Reverb is a '65 Reissue (a reissue bought in 2024) with its stock Jensen C12K, and both amps' knobs were at noon. If the speaker was something else, put that one first in `SPEAKERS` in the script and rerun it.
- **Tone controls:** solved from the AB763 Twin drawing, with 38k of tube impedance driving the stack. Treble and Middle use 30% pots. The Bright switch (120 pF, off by default) depends on the real Volume knob; here that is taken to be at 5, which gives about +10 dB at 5 kHz.
- **Speakers:** Jensen C12K (the '65 Reissue's, default), Jensen C12N (1960s-70s), Celestion V-Type, Jensen N12K (Tone Master) and Celestion Vintage 30 (added 2026-12-19; never stock). The V-Type stands in for the '68 Custom's G12V-70, an OEM model without published data that is widely said to be the same speaker. Curves are the makers' own. All of Jensen's share a dip at 400 Hz from their test baffle, whatever the speaker's size, so that is taken out.
- **Left out:** the JBL D120F (a 1960s option) and Oxford 12T6 (also stock then), because no response curve for either could be found. Reverb and tremolo aren't modelled, nor is the second speaker's effect on the bass (the Deluxe has one).

## Mesa/Boogie Trem-O-Verb (Clean)

Built 2026-12-16 without any recording of one (`Tools/derive_mesa.py`). Needs tuning by ear. Only the Orange channel's Clean mode is modelled. It's here for Ed O'Brien's Radiohead sounds, though no source found says he used this mode on *OK Computer*.

- **Voice:** your refined Deluxe Reverb curve, minus the Deluxe's circuit, plus the Mesa's. Both are solved from their drawings, stage by stage (Mesa's is RR-1E, whose switching table shows what Clean turns on and off). The fit is within 1.5 dB from 75 Hz to 9 kHz, worst at 6 kHz.
- **Speaker:** Celestion Vintage 30, from Celestion's published curve (T3903). Mesa's support page names it; which speakers Ed's amps had wasn't confirmed.
- **Open on top:** as on the Twin, the treble roll-off is all in the High Cut knob's default (3.98 kHz, 18 dB/oct).
- **Presence** is a fourth tone control. It does little from 0 to 5 and a lot from 8 to 10, as the circuit's linear pot does: up to +11 dB at 3 kHz.
- **Assumed:** every knob at noon, but Master at 3 and Reverb off. The Gain setting matters most, since its bright capacitors add more treble the lower it is. The tone pots' tapers (the drawing doesn't give them) and the output stage's gain are estimates too.
- **Left out:** Gain (its tone is fixed at 5), reverb, tremolo, the other three modes, Spongy/Bold and the rectifier switch.

## Fender Hot Rod DeVille 212 (Normal channel)

Built 2026-12-19 without any recording of one (`Tools/derive_deville.py`). Needs tuning by ear. Only the Normal (clean) channel is modelled.

- **Voice:** made like the Trem-O-Verb's: your refined Deluxe Reverb curve, minus the Deluxe's circuit, plus the DeVille's, from Fender's drawing for the III (0079604000 rev. B). The fit is within 1.3 dB from 75 Hz to 9 kHz (0.4 dB rms).
- **Checked against the drawing's test voltages:** the tone stack's level at 1 kHz comes out 1.3 dB from the one measured, inside the 20% the drawing allows. The output stage's gain is taken from them, which gives about 4 dB of feedback.
- **Speakers:** Celestion A-Type (the IV's, default), Celestion V-Type (the DeVille ML's) and Vintage 30 (never stock). The A-Type's curve is Celestion's (T5925). It drops steeply at 5 kHz, so both others are much brighter there.
- **Mixed versions:** the circuit is the III's and the default speaker and the look are the IV's, because no drawing of the IV's "modified preamp" was found.
- **Open on top:** as on the Twin, the general treble roll-off is the High Cut knob's default (3.20 kHz, 12 dB/oct). The A-Type's own dip near 5.5 kHz stays when it's opened.
- **Presence** is gentle: +2.7 dB at most, -0.8 dB at 0. **Bright** adds 3 dB at 2 kHz and 6 dB at 8 kHz; unlike the Twin's it doesn't depend on the Volume knob.
- **Look:** from Fender's photos of the IV: ivory pointer knobs, plain black panel, aged silver cloth. The real knobs go from 1 to 12 and Bright is a push button; here they're 0 to 10 and a slide switch, like the other amps.
- **Assumed:** every knob at noon and Reverb off. The Artifacts amounts are estimates.
- **Left out:** the Drive and More Drive channels, reverb, the effects loop, the 4x10 version, and the Eminence (II) and G12P-80 (III) speakers.

## Mesa/Boogie TriAxis + Strategy 500 (Rhythm Green)

Built 2026-12-19 without any recording of one (`Tools/derive_triaxis.py`). Needs tuning by ear. It's here for the clean verse of Smashing Pumpkins' "Bullet With Butterfly Wings". No source confirms what that part was played through: Eddie Clark (YouTube) says the TriAxis was "most likely" Billy Corgan's clean preamp on *Mellon Collie*.

- **Voice:** made like the Trem-O-Verb's: your refined Deluxe Reverb curve, minus the Deluxe's circuit, plus the rack's. The fit is within 2 dB from 75 Hz to 9 kHz (0.5 dB rms), worst near 6 kHz.
- **Preamp:** from Mesa's TriAxis drawing. Rhythm Green is the mode the manual calls an "old Black Face" style circuit: the Twin's tone network with 120 pF always across the Gain control. Gain is fixed at 5 and Dynamic Voice at 0, where the manual says it's flat.
- **Output stage:** from the Strategy 400's drawing, because none of the 500 was found. Both have six output tubes a side. It comes out at about 9 dB of feedback.
- **Speakers:** Celestion G12M-70 (default), G12T-75 and Vintage 30. The first two are traced from the graphs in Celestion's 1994 catalogue (`Tools/celestion_1994_curves.json`), to about 1 dB. Those graphs are small, so fine detail is uncertain. Celestion's current G12T-75 graph looks quite different and isn't used.
- **Presence** is the TriAxis's, in the preamp: -5 dB to +3 dB at 8 kHz.
- **Open on top:** as on the Twin, the general treble roll-off is the High Cut knob's default.
- **Assumed:** the drawing doesn't give the controls' resistances or tapers, so the Twin's are used, and Presence's are estimates. It also doesn't say whether the Treble Shift and Bright switches are on in this mode; they're taken to be off. The Artifacts amounts are estimates.
- **Left out by choice (2026-12-19):** compression, which the real part has a lot of, and the effect of a closed-back cabinet.
- **Also left out:** the other seven modes, Dynamic Voice, and the Strategy's Deep, Half Drive and Presence. Eddie Clark says Corgan ran Deep and Half Drive on, so more low end may be needed.
- **Look:** a black rack panel. The real unit has buttons and numeric displays, so the large knobs here have red LED readouts. It wasn't drawn from a photo.

## Roland JC-40

Built 2026-12-19 from your own presets. Mono, without the chorus, reverb and distortion.

- **Voice:** your `Normal Center` preset (Bright off), brought down from 22 bands to 9 by `AmpTool reduce` (0.63 dB rms). It's turned down 3.5 dB to sit level with the other amps; the Deluxe 85 is still about 3 dB louder than most.
- **Tone controls:** from the circuit diagram in Roland's JC-120UT service notes (2000), channel 2. No JC-40 diagram was found, but Roland says it's based on the JC-120. Treble and Middle are linear pots, Bass is a 15% log pot.
- **Bright switch:** that circuit's 220 pF capacitor across the volume pot. The volume setting isn't a guess: the difference between your Bright and Normal presets fits it to about 0.6 dB rms, and Center and Side give the same setting, 0.65 of 10. The line-out presets fit the same capacitor too (0.2 dB rms, volume at 4.25). At so low a volume the effect is strong: +8 dB at 2 kHz and +16 dB at 8 kHz. `Tools/derive_jc40.py` repeats the fit.
- **Bright, switched on,** matches your `Bright Center` preset within 2 dB from 80 Hz to 8 kHz, apart from overall level.
- **Assumed:** Treble, Middle and Bass at noon for the recordings. The Artifacts amounts are estimates, the lowest of any amp.
- **Speakers:** its own 10-inch pair is the default and changes nothing. The others are measured against an estimate of it (see Every speaker on every amp).
- **Not used:** the Side, Distorted and line-out presets, except to check Bright.
- **Look:** from Roland's photos. The gold section holds the chorus controls on the real amp; here it holds Artifacts and Master. Bright is a push button on the real one.

## Gallien-Krueger 800RB + Ampeg SVT 8x10

Built 2026-12-21 without any recording of one (`Tools/derive_gk.py`). Needs tuning by ear, on bass. It's Colin Greenwood's amp for *OK Computer*, going by Mixdown's gear rundown, which gives no source, and Reverb's. Neither says how it was miked, how it was set, or whether a DI was used too.

- **Voice:** the head is taken as flat with its knobs at 5, as GK's manual describes. The speaker is Eminence's Legend B810, sold as the replacement for sealed 8x10 cabinets, from the 201 points in its datasheet's graph. No curve of Ampeg's own Eminences was found. The mic and room are your Deluxe Reverb curve's, less that amp's circuit and speaker, and only from 300 Hz up. The fit is within 0.4 dB rms from 75 Hz to 9 kHz (2.8 dB at worst, on the steep drop above 5 kHz).
- **Bass:** Low Cut's default (58 Hz, 18 dB/oct) is Ampeg's own figures for the SVT-810E: -3 dB at 58 Hz, -10 dB at 40 Hz. That's an octave lower than the guitar amps go.
- **Tone controls:** filters set to GK's published ranges and frequencies, not solved from a drawing, because none was legible. The ranges are from a forum post quoting GK for the 400RB "and 800". The width of the two mids is a guess. Treble's printed frequency is 4 kHz, but the quoted range is at 7 kHz, so it does about 12 dB at 4 kHz.
- **Contour** scoops 10 dB out at 500 Hz. **Hi Boost** adds 3 dB at 2 kHz and 9 dB at 10 kHz; that figure is the 400RB's Presence.
- **Left out:** Lo Cut (use the shared one), Boost, the crossover and bi-amping, and the Ampeg GV22 combo and Shin-Ei fuzz he used for distorted sounds, since nothing here distorts.
- **Look:** the head from a photo in Brainworx's 800RB manual, over a silver and black weave that wasn't drawn from a photo.
- **Assumed:** the Artifacts amounts.

## Marshall 1962 "Bluesbreaker"

Built 2026-12-22 without any recording of one (`Tools/derive_bluesbreaker.py`). Needs tuning by ear. Two input jacks choose the channel: I (the default) or II.

- **Voice:** made like the DeVille's: your refined Deluxe Reverb curve, minus the Deluxe's circuit, plus the Marshall's, from Marshall's drawing of the 1962 Reissue (issue 4, 1993, at drtube.com). The fit is within 1.3 dB from 75 Hz to 9 kHz (0.3 dB rms).
- **Channel I** is the bright one: about 5 dB brighter at 3.6 kHz than your AC30's bright channel, though less so than the JC-40. Two capacitors do most of it: 100 pF across the volume pot and 220 pF across the mixing resistor. On the real amp the lower the volume, the brighter it is; here both volumes are taken to be at 5.
- **Channel II** has the first capacitor but not the second, which here leads to the other volume control and takes treble away. It's about 8 dB darker at 3.6 kHz. Both channels are levelled to the same loudness and share one set of knobs, as on the real amp.
- **Speakers:** Celestion Greenbacks, the default: Marshall's product page lists the G12M-25. It's the curve already used for the AC30, so its menu entry now reads "Greenbacks (AC30, Bluesbreaker)" on every amp. The other 12 are there too.
- **Presence** adds up to 7 dB at 2 kHz and 8 dB at 8 kHz above its middle setting, and takes about 3 dB away at 0.
- **Output stage:** its gain is an estimate from the tubes' bias and 30 W, which gives about 11 dB of feedback.
- **Open on top:** as on the Twin, the general treble roll-off is the High Cut knob's default (5.05 kHz, 12 dB/oct). Channel II's extra darkness stays when it's opened.
- **Assumed:** every knob at noon and the other channel's volume at 0. The Artifacts amounts are estimates.
- **Left out:** the tremolo (Channel II only on the real amp), linking the two channels with a patch cable, and the 1960s versions' differences from the reissue.
- **Look:** from Marshall's photos: gold panel, black knobs with gold caps, black and white cloth with white piping.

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
- **Each amp keeps its own settings:** switching amps brings back that amp's knobs. The host sees one shared set of parameters (since 2026-12-21) whose names follow the selected amp: Knob 1 is Treble, Knob 2 the mids, Knob 3 Bass, and Knob 4 the amp's extra knob (Cut, Presence or Lo-Mid). `Tests/PluginTest.cpp` runs the checks.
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
   - GUI built (2026-12-16): each amp's control panel above a strip of its grille cloth, drawn in code (`Source/AmpLook.cpp`). An amp picks its style with `look` in its JSON file. Mockups are in `Design/gui-ideas/`. The Twin and the Trem-O-Verb were redrawn from photos of the real amps on 2026-12-17 (`blackPanel` and `mesaPanel`): the Twin has numbered black knobs with silver caps that turn under a pointer, a white panel outline, a slide switch and silver cloth; the Mesa has domed chrome knobs, a plain black panel and a black basket-weave grille. The red knobs (`fenderPanel`) are the Deluxe 85's only. A button swaps the grille for the live EQ curve (`Source/EqView.cpp`), computed from the same filters as the audio, with the input's and output's live spectra behind it (from a copy, so no latency). Master volume is in (per amp, off to +12 dB, 0 dB at the middle). Still to do: presets.
   - Check: settings save and recall with the Logic project; automation works; CPU stays low with 10 instances.
6. **Remaining owned amps.** Deluxe Reverb (built 2026-12-19), Deluxe 85 (built) and JC-40, using the AC30 as the template.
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
- [ ] Deluxe 85 panel controls, to confirm the tone controls
- [ ] Which amps you don't own to add after version 1
- [ ] Whether any built-in effects (Deluxe Reverb spring reverb, JC chorus) belong in a later version
- [ ] The Deluxe 85's speaker (a Legend-type Eminence is assumed; a 67- code on its frame would confirm the maker)
- [ ] The mic used for the Deluxe 85 and JC-40 presets (an SM57 is likely)
- [ ] The Deluxe Reverb's speaker (a C12K is assumed), and any recording of a Twin, D120F or 12T6
- [ ] A few DI + miked track pairs for listening tests
