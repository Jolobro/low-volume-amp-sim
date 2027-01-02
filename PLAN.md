# Low-volume amp sim: build plan

Source: Claude Doc https://claude.ai/artifact/VCf9R8JrF4P3xyukfcvKdw (copied 2026-12-14). The doc is the master copy; keep this file in step with it.

## Concept

The plugin is an Audio Unit for Logic Pro that recreates clean amps miked at the lowest volume setting: no distortion, only the amp's EQ voice and its dynamic "artifacts." Each amp is built around a measured voice curve (made by matching EQ to real miked recordings), not a gain-driven model.

Design principles:

- **No clipping unless Drive is up.** With Drive at 0, where every real amp starts (the made-up ones don't), each stage is either a linear filter or a slow, level-dependent gain change. (Until 2026-12-24 nothing in the plugin could distort.)
- **The voice curve is the ground truth.** With the tone controls at the reference setting, the plugin must match the voice curve exactly.
- **Controls copy the real amp.** Each amp shows the tone controls its real panel has (for example, Cut on the Vox), plus a shared set of plugin controls.
- **Shared controls on every amp:** Drive, Artifacts, Master Volume, Low Cut and High Cut. (The Real / Refined switch was removed on 2026-12-16: only the Refined curve is used.)
- **Owned amps are measured; other amps are approximated.** Amps the user doesn't own get voice curves built from published speaker and mic data, then tuned by ear.

## Signal flow

Audio passes through seven stages in the same order as a real amp, speaker and mic:

1. **Input trim and meter.** Sets the guitar level the Artifacts stage reacts to. Calibrated so a typical DI peaks around -12 dBFS.
2. **Tone-control delta.** The modeled tone stack's response at the current knob settings, divided by its response at the reference setting. Neutral (flat) when the knobs are at the reference.
3. **Artifacts.** Sag, bloom, low-end give and transient softening. It sits after the tone stack, where the real power section sits.
   With Drive up, the amp's own stages run around the tone controls, before this (see Drive).
4. **Voice curve.** The amp's speaker + mic + room voice from the Pro-Q curve, for the selected input channel, then the change made by the selected speakers.
5. **Low Cut and High Cut.** User filters with variable slope (Off, 6–48 dB/oct). They replace the voice curve's own cuts rather than stacking on them, and default to the Refined voice's cut settings, so the default sound is still exactly the curve. (Added early, during Phase 2.)
6. **Reverb, tremolo and chorus,** on the amps that have them (see Reverb, Tremolo, and JC-40 chorus and vibrato).
7. **Master Volume.** Output level only.

The plugin loads as mono, as mono in and stereo out, or as stereo. From a mono input both sides are the same, except with the JC-40's chorus on or a reverb set to Stereo. On a stereo track each side goes through an amp of its own.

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
| Hiwatt Custom 50 (not owned) | Tube, EL34 x2, strong feedback | Treble, Middle, Bass, Presence | About like the Twin; stiff | Your Deluxe Reverb curve + circuit and speaker differences |
| Marshall Studio Vintage SV20 (not owned) | Tube, EL34 x2, 20 W, moderate feedback | Treble, Middle, Bass, Presence | A little stiffer than the Bluesbreaker | Your Deluxe Reverb curve + circuit and speaker differences |
| Marshall JCM900 4100, Channel A (not owned) | Tube power amp, mixed preamp, 5881 x4, light feedback | Treble, Middle, Bass, Presence | A little more give than the Twin | Your Deluxe Reverb curve + circuit and speaker differences |
| Marshall Valvestate 8080, Normal channel on Clean (not owned) | Solid state, 80 W | Treble, Middle, Bass | Minimal; stiff | Your Deluxe Reverb curve + circuit and speaker differences |
| Vox AC50 Mk III (not owned) | Tube, EL34 x2, no feedback | Treble, Bass | Between the DeVille and the AC30 | Your Deluxe Reverb curve + circuit and speaker differences |
| Orange OR120 (not owned) | Tube, EL34 x4, strong feedback | Treble, Bass, HF Drive, FAC | About like the Twin | Your Deluxe Reverb curve + circuit and speaker differences |
| Fender Blues Junior III (not owned) | Tube, EL84 x2, moderate feedback | Treble, Middle, Bass | Close to the Bluesbreaker | Your Deluxe Reverb curve + circuit and speaker differences |
| Demeter TGP-3 + VHT Classic, clean channel (not owned) | Tube rack preamp and EL34 power amp; an approximation, since neither circuit is published | Treble, Middle, Bass, Presence | A little more give than the TriAxis | Your Deluxe Reverb curve + estimated circuit, speaker and cabinet differences |
| Gretsch 6150 (not owned) | Tube, one 6V6, 5Y3 tube rectifier, no feedback | Volume | Between the Deluxe Reverb and the AC30 | Your Deluxe Reverb curve + circuit and speaker differences |
| Vox AC100 + 4x12 with horns (not owned) | Tube, EL34 x4, no feedback | Treble, Bass | A little stiffer than the AC50 | Two inputs: your Deluxe Reverb curve or your AC30 curve, each + circuit and speaker differences, with the horns estimated |
| Marshall JCM800 2203 + closed 4x12 (not owned) | Tube, EL34 x4, 100 W, moderate feedback | Treble, Middle, Bass, Presence | About like the JCM900 | Your Deluxe Reverb curve + circuit, speaker and cabinet differences |
| Skywave Receiver (made up; yours) | A formula, tanh(Drive x) / Drive, and the pedal page's room | Bite, Mud, Warmth | A small tube amp's, as a guess | The Skywave pedal's web page and video |
| Hadal Lantern (made up) | tanh, with the bass giving way first | Glint, Pressure, Abyss | A lot of bloom | Chosen |
| Caldera Forge (made up) | tanh twice, the second off centre | Flare, Core, Magma | Stiff | Chosen |
| Vacancy Motel (made up) | tanh, well off centre | Neon, Dust, Highway | Loose | Chosen |
| Substation 8 (made up) | tanh twice, then hard clipping | Arc, Load, Ground | Very stiff | Chosen |
| Roller Rink (made up) | tanh, hardly driven | Glitter, Groove, Bump | Stiff | Chosen |
| Hen House (made up) | tanh, off centre | Cluck, Yolk, Straw | A loud, clean tube amp's | Chosen |
| Whispering Parlour (made up) | tanh, off centre, well driven | Candle, Medium, Grave | Slow, with the most bloom | Chosen |
| Derelict Satellite (made up) | Hard clipping | Beacon, Drift, Gravity | Slow to let go | Chosen |
| Insert Coin (made up) | Driven to a square wave | Pixel, Combo, Boss | None to speak of | Chosen |

The amps' own effects weren't planned for version 1. The AC30's vibrato and tremolo were added on 2026-12-16, and the JC-40's chorus, the reverbs and the other tremolos on 2026-12-27. Amps you don't own come after version 1 (see the build phases).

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

Added 2026-12-20. All 16 speakers (12, then the Ampeg SVT 8x10 on 2026-12-21, the Fane F70 and 8-inch Jensen C8R on 2026-12-23, and the AC100's Alnico Blue + horns on 2026-12-24) are in every amp's menu (a made-up amp's own speaker is made up too, so it's only on that amp), each tagged with the amp it belongs to, such as "Vintage 30 (Trem-O-Verb)" (`from` in the JSON files). `Tools/derive_all_speakers.py` adds whichever ones an amp lacks, after those already there, so saved projects keep their choice and existing entries keep their sound.

- **How:** the same as before: the published difference from the speaker the amp was recorded or built with, and the output stage's effect where it's modelled, levelled to the same loudness.
- **Fender Special Design (Deluxe 85):** the user's photo shows a blue Fender label with no maker's code. Eminence's Legend 1258 still stands in for it. Through the SM57 preset, the amp's recording is within 2.0 dB rms of that curve from 100 Hz to 3.5 kHz. A code on the frame starting with 67 would confirm Eminence.
- **Roland Heavy-Duty (JC-40):** no published curve was found, so this is an estimate: the JC-40 presets (Center and Side averaged), less its circuit, less the mic and room. Those come from the Deluxe Reverb's SM57 preset. Only the broad shape from 100 Hz to 6 kHz is used. It's 5 to 10 dB brighter than an average guitar speaker at 3-6 kHz, some of which may be mic position. Tune by ear.
- **Which mic:** the user thinks an SM57 was used for the Deluxe 85 and JC-40. Of the SM57, RE20, Beta 58A and AT4033, it gives the most believable speaker for all seven presets checked, by about 1 dB rms over the RE20. That supports it but doesn't prove it.
- **Not modelled:** the cabinet a speaker comes from. The JC-40's 10-inch pair in a Twin still sounds like the Twin's cabinet and room. A closed 4x12 can be chosen separately (see Closed 4x12 cabinet).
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
- **Reverb and tremolo** are on the Vibrato channel only, as on the real amp (see Reverb and Tremolo).

## Twin Reverb

Built 2026-12-16 without any recording of a Twin (`Tools/derive_twin.py`). Needs tuning by ear.

- **Voice:** your refined Deluxe Reverb curve (`RE20 Deluxe Vib.ffp`) plus what differs between Fender's AB763 drawings for the two amps: the Twin's 10k Middle pot instead of a fixed 6.8k, no always-on 47 pF bright capacitor, and a stiffer output stage. The rest of the Vibrato channel uses the same parts.
- **Open on top (2026-12-16):** the voice has no treble roll-off of its own. It is all in the High Cut knob's default (4.39 kHz, 12 dB/oct), which matches the derived curve to within 3 dB (0.9 dB rms). Turning High Cut up, or its slope off, leaves the highs level with the mids.
- **Assumed:** your Deluxe Reverb is a '65 Reissue (a reissue bought in 2024) with its stock Jensen C12K, and both amps' knobs were at noon. If the speaker was something else, put that one first in `SPEAKERS` in the script and rerun it.
- **Tone controls:** solved from the AB763 Twin drawing, with 38k of tube impedance driving the stack. Treble and Middle use 30% pots. The Bright switch (120 pF, off by default) depends on the real Volume knob; here that is taken to be at 5, which gives about +10 dB at 5 kHz.
- **Speakers:** Jensen C12K (the '65 Reissue's, default), Jensen C12N (1960s-70s), Celestion V-Type, Jensen N12K (Tone Master) and Celestion Vintage 30 (added 2026-12-19; never stock). The V-Type stands in for the '68 Custom's G12V-70, an OEM model without published data that is widely said to be the same speaker. Curves are the makers' own. All of Jensen's share a dip at 400 Hz from their test baffle, whatever the speaker's size, so that is taken out.
- **Left out:** the JBL D120F (a 1960s option) and Oxford 12T6 (also stock then), because no response curve for either could be found. Nor is the second speaker's effect modelled on the bass (the Deluxe has one).

## Mesa/Boogie Trem-O-Verb (Clean)

Built 2026-12-16 without any recording of one (`Tools/derive_mesa.py`). Needs tuning by ear. Only the Orange channel's Clean mode is modelled. It's here for Ed O'Brien's Radiohead sounds, though no source found says he used this mode on *OK Computer*.

- **Voice:** your refined Deluxe Reverb curve, minus the Deluxe's circuit, plus the Mesa's. Both are solved from their drawings, stage by stage (Mesa's is RR-1E, whose switching table shows what Clean turns on and off). The fit is within 1.5 dB from 75 Hz to 9 kHz, worst at 6 kHz.
- **Speaker:** Celestion Vintage 30, from Celestion's published curve (T3903). Mesa's support page names it; which speakers Ed's amps had wasn't confirmed.
- **Open on top:** as on the Twin, the treble roll-off is all in the High Cut knob's default (3.98 kHz, 18 dB/oct).
- **Presence** is a fourth tone control. It does little from 0 to 5 and a lot from 8 to 10, as the circuit's linear pot does: up to +11 dB at 3 kHz.
- **Assumed:** every knob at noon, but Master at 3 and Reverb off. The Gain setting matters most, since its bright capacitors add more treble the lower it is. The tone pots' tapers (the drawing doesn't give them) and the output stage's gain are estimates too.
- **Left out:** Gain (its tone is fixed at 5), the other three modes, Spongy/Bold and the rectifier switch.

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
- **Left out:** the Drive and More Drive channels, the effects loop, the 4x10 version, and the Eminence (II) and G12P-80 (III) speakers.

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

Built 2026-12-19 from your own presets, without the distortion. The chorus was added later (see the next section), and so was the reverb.

- **Voice:** your `Normal Center` preset (Bright off), brought down from 22 bands to 9 by `AmpTool reduce` (0.63 dB rms). It's turned down 3.5 dB to sit level with the other amps; the Deluxe 85 is still about 3 dB louder than most.
- **Tone controls:** from the circuit diagram in Roland's JC-120UT service notes (2000), channel 2. No JC-40 diagram was found, but Roland says it's based on the JC-120. Treble and Middle are linear pots, Bass is a 15% log pot.
- **Bright switch:** that circuit's 220 pF capacitor across the volume pot. The volume setting isn't a guess: the difference between your Bright and Normal presets fits it to about 0.6 dB rms, and Center and Side give the same setting, 0.65 of 10. The line-out presets fit the same capacitor too (0.2 dB rms, volume at 4.25). At so low a volume the effect is strong: +8 dB at 2 kHz and +16 dB at 8 kHz. `Tools/derive_jc40.py` repeats the fit.
- **Bright, switched on,** matches your `Bright Center` preset within 2 dB from 80 Hz to 8 kHz, apart from overall level.
- **Assumed:** Treble, Middle and Bass at noon for the recordings. The Artifacts amounts are estimates, the lowest of any amp.
- **Speakers:** its own 10-inch pair is the default and changes nothing. The others are measured against an estimate of it (see Every speaker on every amp).
- **Not used:** the Side, Distorted and line-out presets, except to check Bright.
- **Look:** from Roland's photos. The gold section holds the chorus controls on the real amp; here it holds Drive, Artifacts and Master, and the chorus is in the row below. Bright is a push button on the real one.

## JC-40 chorus and vibrato

Built 2026-12-27 (`Source/Chorus.cpp`). It isn't tuned by ear yet, and its figures aren't from a JC-40.

- **What it does:** the left speaker plays the amp's own sound, and the right a copy that's a few milliseconds late. How late keeps changing, which bends the copy's pitch up and down. Which side is which comes from Roland's JC-40 manual. On Vibrato both sides play the copy; the manual doesn't say so, but Guitar World says the JC-120 does that.
- **The switch** has the real one's four positions: Vibrato, Chorus off (where it starts), Manual chorus and Fixed chorus. Speed and Depth do nothing on Fixed, as on the amp, so they're dimmed there. They start where Manual sounds the same as Fixed.
- **Stereo:** load the plugin as Mono to Stereo in Logic. Loaded as mono, it mixes the two sides, as the amp's L/MONO line out does.
- **Its figures** are the Boss CE-1's, because Roland gives none for the JC-40 and the CE-1 is the JC-120's effect in a pedal (`Tools/derive_chorus.py`). The delay moves between 1.43 and 4.39 ms as a triangle wave. Vibrato bends a note up to 57 cents either way. Both come from the CE-1 in the Guitar Pedal Emulator project, which is solved from Roland's factory drawing. The copy loses treble above 4 kHz, from the same drawing. Fixed is 0.77 Hz, which the JC-120's service notes are quoted as saying.
- **Speed** goes from 0.5 to 12 Hz because the AC30's vibrato shares the control. The JC-40's own range isn't known.
- **Left out:** the hiss and slight distortion of a real delay chip.
- **CPU:** about 0.1% of one core. With the chorus off, all 21 amps render byte for byte as before it was added.
- `AmpTool chorus` runs the checks.

**Measuring your own JC-40.** Its line outs carry the two sides separately, so one 3-minute recording gives the real figures:

1. Play `Tests/Bounces/jc40 chorus test.wav` from Logic into the amp's INPUT L/MONO, starting with the level low. (`AmpTool chorustest OUT.wav` makes the file again; it's too big for git.)
2. Record LINE OUT L/MONO and R together on one stereo track, L on the left, from before the test starts until it ends.
3. Set Bright and Distortion off, Reverb at 0, and Treble, Middle and Bass at 5. Leave them and Volume alone throughout.
4. The test is bursts of noise with 8 seconds between them. Use each gap to set the amp up for the next burst:

| Starts at | VIB/CHORUS | SPEED | DEPTH |
|---|---|---|---|
| 0:08 | OFF | any | any |
| 0:24 | FIXED | any | any |
| 0:40 | MANUAL | 0 | 10 |
| 0:56 | MANUAL | 5 | 10 |
| 1:12 | MANUAL | 10 | 10 |
| 1:28 | MANUAL | 5 | 5 |
| 1:44 | MANUAL | 5 | 0 |
| 2:00 | VIB | 0 | 10 |
| 2:16 | VIB | 5 | 10 |
| 2:32 | VIB | 10 | 10 |
| 2:48 | VIB | 5 | 5 |

`AmpTool chorusread RECORDING.wav` then prints how late each side is, how that moves, and what the effect does to the tone. Those go into `Tools/derive_chorus.py`.

## Gallien-Krueger 800RB + Ampeg SVT 8x10

Built 2026-12-21 without any recording of one (`Tools/derive_gk.py`). Needs tuning by ear, on bass. It's Colin Greenwood's amp for *OK Computer*, going by Mixdown's gear rundown, which gives no source, and Reverb's. Neither says how it was miked, how it was set, or whether a DI was used too.

- **Voice:** the head is taken as flat with its knobs at 5, as GK's manual describes. The speaker is Eminence's Legend B810, sold as the replacement for sealed 8x10 cabinets, from the 201 points in its datasheet's graph. No curve of Ampeg's own Eminences was found. The mic and room are your Deluxe Reverb curve's, less that amp's circuit and speaker, and only from 300 Hz up. The fit is within 0.4 dB rms from 75 Hz to 9 kHz (2.8 dB at worst, on the steep drop above 5 kHz).
- **Bass:** Low Cut's default (58 Hz, 18 dB/oct) is Ampeg's own figures for the SVT-810E: -3 dB at 58 Hz, -10 dB at 40 Hz. That's an octave lower than the guitar amps go.
- **Tone controls:** filters set to GK's published ranges and frequencies, not solved from a drawing, because none was legible. The ranges are from a forum post quoting GK for the 400RB "and 800". The width of the two mids is a guess. Treble's printed frequency is 4 kHz, but the quoted range is at 7 kHz, so it does about 12 dB at 4 kHz.
- **Contour** scoops 10 dB out at 500 Hz. **Hi Boost** adds 3 dB at 2 kHz and 9 dB at 10 kHz; that figure is the 400RB's Presence.
- **Left out:** Lo Cut (use the shared one), Boost, the crossover and bi-amping, and the Ampeg GV22 combo and Shin-Ei fuzz he used for distorted sounds, since only the clean amp was built then. (Drive now distorts, but it doesn't model either.)
- **Look:** the head from a photo in Brainworx's 800RB manual, over a silver and black weave that wasn't drawn from a photo.
- **Assumed:** the Artifacts amounts.

## Marshall 1962 "Bluesbreaker"

Built 2026-12-22 without any recording of one (`Tools/derive_bluesbreaker.py`). Needs tuning by ear. Two input jacks choose the channel: I (the default) or II.

- **Voice:** made like the DeVille's: your refined Deluxe Reverb curve, minus the Deluxe's circuit, plus the Marshall's, from Marshall's drawing of the 1962 Reissue (issue 4, 1993, at drtube.com). The fit is within 1.3 dB from 75 Hz to 9 kHz (0.3 dB rms).
- **Channel I** is the bright one: about 5 dB brighter at 3.6 kHz than your AC30's bright channel, though less so than the JC-40. Two capacitors do most of it: 100 pF across the volume pot and 220 pF across the mixing resistor. On the real amp the lower the volume, the brighter it is; here both volumes are taken to be at 5.
- **Channel II** has the first capacitor but not the second, which here leads to the other volume control and takes treble away. It's about 8 dB darker at 3.6 kHz. Both channels are levelled to the same loudness and share one set of knobs, as on the real amp.
- **Speakers:** Celestion Greenbacks, the default: Marshall's product page lists the G12M-25. It's the curve already used for the AC30, so its menu entry now reads "Greenbacks (AC30, Bluesbreaker)" on every amp. The others are there too.
- **Presence** adds up to 7 dB at 2 kHz and 8 dB at 8 kHz above its middle setting, and takes about 3 dB away at 0.
- **Output stage:** its gain is an estimate from the tubes' bias and 30 W, which gives about 11 dB of feedback.
- **Open on top:** as on the Twin, the general treble roll-off is the High Cut knob's default (5.05 kHz, 12 dB/oct). Channel II's extra darkness stays when it's opened.
- **Assumed:** every knob at noon and the other channel's volume at 0. The Artifacts amounts are estimates.
- **Tremolo** is on Channel II only, as on the real amp (see Tremolo).
- **Left out:** linking the two channels with a patch cable, and the 1960s versions' differences from the reissue.
- **Look:** from Marshall's photos: gold panel, black knobs with gold caps, black and white cloth with white piping.

## Noel Gallagher's amps

Built 2026-12-23 without any recording of one (`Tools/derive_gallagher.py`). All seven need tuning by ear. The list came from a Google search answer. The AC30 and the Bluesbreaker, whose circuit is nearly the JTM45's, were already here. "8050-era" Vox in that answer matches no Vox amp found (8050 isn't one of theirs), so it was left out.

All are made like the Bluesbreaker: your refined Deluxe Reverb curve, minus the Deluxe's circuit and speaker, plus the other amp's, solved from its drawing. Every knob is taken to be at noon.

| Amp | Drawing | Default speaker | Left out or uncertain |
|---|---|---|---|
| Hiwatt Custom 50 | Hiwatt's own (July 1979) and Mark Huss's redrawing | Fane F70, for the 1970s purple-backed Fanes | The Custom 100 has the same preamp and isn't separate |
| Marshall SV20 | Marshall's 1959SLP: the SV20's own drawing was behind a paywall | V-Type, for its 10-inch V-Type | The high-treble input is very bright and thin at noon, as the 1959's large bright capacitor makes it |
| Marshall JCM900 | Marshall's 4100/4500 preamp and 4100 power amp | G12T-75 | Channel B and its distortion |
| Valvestate 8080 | Marshall's 8080/8100 | G12T-75, a stand-in: the real one wasn't found | Crunch, the Boost channel, Contour |
| Vox AC50 | Jennings OS/072 (Mk III, 1965) | Alnico Blue, for the silver Celestion T1088s, which were in the early 2x12 cabinets | The Brilliant switch is off; the cabinet's horn |
| Orange OR120 | "Graphic MkII" with parts list, after 1974 | Greenbacks (assumed) | The real FAC is a six-way switch |
| Blues Junior | Fender's III, rev. D | A-Type, which is the IV's | Fat, which is mostly just louder |

- **Checked against measurements:** the Blues Junior's drawing gives test voltages. The solved Master section is 0.4 dB from them, the tone stack 1.2 dB and the Volume section 2.0 dB (the drawing allows 20%, which is 1.6 dB). The output stage's gain is taken from them. The other output stages' gains are estimates.
- **FAC and HF Drive:** the FAC cuts bass in steps from 0 to 10, two apart; here it glides between them. It starts at 2, its second position. HF Drive works on the feedback and adds up to 11 dB at 3 kHz.
- **Fane F70** is the 14th speaker, on every amp, traced from the graph on Fane's product page (`Tools/fane_curves.json`).
- **Known limits:** a speaker has one level for both inputs. On the AC50 the Jensen C12K and N12K and the Fane, and on the SV20 the Fender and Roland speakers, are 1.2 to 2.2 dB too quiet on one input and as much too loud on the other. The Ampeg on the AC50 is 0.53 dB off at 16 kHz at 44.1 kHz (the limit is 0.5). `AmpTool speakers` reports all of these as failures.
- **New filter:** the networks of the Hiwatt, SV20, Valvestate and Orange have zeros that swap places as knobs turn, which would click in biquads. They run as one-pole filters side by side instead (`NetworkFilter` in `Source/ToneStack.cpp`).
- **Looks:** the Hiwatt and Orange have their own, and the JCM900 and Valvestate have the Bluesbreaker's gold panel over black cloth. They were drawn without close photos. The other three reuse existing looks. `PluginTest images DIR` draws them all.

## Dean DeLeo's amps

Built 2026-12-23 without any recording of one (`Tools/derive_deleo.py`). Both need tuning by ear. His AC30 with Alnico Blues was already here. His distorted sounds aren't, since nothing here distorted before Drive: these are the rigs' clean voices.

- **Demeter TGP-3 + VHT Classic (an approximation).** His main rack from about 1990 until he replaced both with Steve Fryette's gear (Guitar World, 2025). Neither circuit is published. People who have opened one, or its amp version, say the clean channel is a tweaked tweed Bassman, with a 220-270 pF treble capacitor and a 33k slope resistor (ampgarage.com, topic 21819). The other tone parts are the Bassman 5F6-A's. The Marshall 1959's output stage and Presence stand in for the VHT's, and its Depth control is left out. The fit is within 1.1 dB from 75 Hz to 9 kHz (0.4 dB rms), but the real uncertainty is the circuit.
- **Its speakers:** Vintage 30s, from Premier Guitar's gear list (2018), in a closed 4x12. DeLeo himself only says "30-watt speakers".
- **Gretsch 6150:** from Valco's drawing (el34world.com). It's said, second-hand, to be his favorite of the small amps on *Tiny Music*. Its only control is Volume, with a capacitor that makes it brighter the lower it's set, so the knob changes level and tone as the real one does. It starts at 7, an assumption: at noon it's very thin. That capacitor's label is smudged and read as .001 uF.
- **Its speaker:** Jensen's C8R, from the data on their product page, stands in for an 8-inch one the drawing only calls "550-10". The fit is within 2.4 dB (0.7 dB rms). The small output transformer's loss of bass is left out.
- **Known limits:** as with Gallagher's amps, `AmpTool speakers` reports the C8R on the AC50 as 1.6 dB too quiet on one input and too loud on the other. The Ampeg on the Gretsch is 0.56 dB off at 16 kHz at 44.1 kHz.
- **Looks:** the TriAxis's rack panel and the DeVille's panel, not drawn from photos.

## Vox AC100 with horns

Built 2026-12-24 without any recording of one (`Tools/derive_ac100.py`). Needs tuning by ear. It's the head and tall cabinet Vox made for the Beatles' louder shows.

- **Deluxe input (the default):** made like Gallagher's amps: your refined Deluxe Reverb curve, minus the Deluxe's circuit and speaker, plus the AC100/2's (Jennings OS/036, June 1965, at voxac100.org.uk). The fit is within 1.3 dB from 75 Hz to 9 kHz (0.5 dB rms). The real amp has one channel, and its two jacks differ only in level: here they choose between the two voices instead.
- **Cabinet:** four Celestion T1088s, for which the Alnico Blue stands in, and two Goodmans Midax horns, each fed through 2 uF. It starts on Closed 4x12: the real one's outside size comes to the same 150 litres. That its back is closed is an assumption.
- **The horns are an estimate.** No response curve or sensitivity of a Midax was found, only its range (650-8000 Hz) and impedance (15 ohms). They're taken to be as loud as the cones' mids before the capacitor, and the mic to hear both. With that capacitor they add little below 5 kHz (about 1 dB), 4 dB at 6 kHz and more above, where the cones drop away. If they're too strong or weak by ear, change `HORN_LEVEL` in the script.
- **AC30 input** (`Tools/compare_ac100.py --add`): the same head and cabinet, built from your AC30's Brilliance voice instead. Its Normal voice leads to the same AC100 (0.6 dB rms from 100 Hz to 6 kHz), but both are over 4 dB rms from the Deluxe input: 5 to 6 dB more at 200-250 Hz, 5 to 7 dB less at 500 Hz-1 kHz, 4 to 6 dB less at 3-4 kHz, and far less below 100 Hz, where the AC30 curve has a steeper low cut. Which is closer to a real AC100 is unknown. The inputs share the Low Cut and High Cut knobs, so this voice is fitted around the Deluxe input's cuts (within 0.6 dB from 50 Hz to 10 kHz). `AmpTool render` makes audio of an amp's first input.
- **To rebuild it:** `derive_ac100.py`, `derive_all_speakers.py ac100`, `compare_ac100.py --add`, `derive_cabinet.py ac100`, `derive_all_speakers.py --level ac100`.
- **To hear it without horns,** choose Alnico Blue in the speaker menu. "Alnico Blue + horns" is the 16th speaker, on every amp; only its broad shape is used there.
- **Tone controls:** the AC30's Top Boost network, without Cut. Both pots are log, as drawn. Every knob is taken to be at noon.
- **Known limits:** the two inputs differ so much that a speaker can't be equally loud on both, so each is levelled halfway. `AmpTool speakers` reports the C12K and N12K as 1.1 dB off and the C8R as 1.5 dB off, quiet on Deluxe and loud on AC30 (the limit is 1). The Ampeg is 0.504 dB off at 16 kHz at 44.1 kHz (the limit is 0.5).
- **Look:** a grey panel with black diamond cloth, the cloth from a photo at voxshowroom.com. The panel's exact shade wasn't checked against one.
- **Assumed:** the Artifacts amounts.

## Marshall JCM800

Built 2026-12-24 without any recording of one (`Tools/derive_jcm800.py`). Needs tuning by ear. It's the 100 W Master Volume head, the 2203, through its High input.

- **Voice:** made like Gallagher's amps: your refined Deluxe Reverb curve, minus the Deluxe's circuit and speaker, plus the Marshall's, from Marshall's own drawings (1981 and 1988, at drtube.com). The fit is within 1.7 dB from 75 Hz to 9 kHz (0.5 dB rms).
- **Very bright and lean at noon:** about 16 dB more at 3 kHz than at 500 Hz, close to the Bluesbreaker's channel I, with less bass. Three capacitors do it: 470 pF and 1 nF round Preamp Volume and another 470 pF after the second tube. The real one is brighter the lower that knob is; here it's taken to be at 5.
- **Checked against Marshall's data sheet (1981):** Middle does 9.5 dB (9.5 on the sheet) and Bass 10 to 16 dB (15), depending on the other knobs. Treble does 31 dB at most (35). The sheet doesn't say how the others were set.
- **Output stage:** its gain (28) is the one that gives Presence the sheet's 6 dB at 3 kHz. The tube model behind Drive, which doesn't use that figure, gets 27. It comes to 7 dB of feedback.
- **Speakers and cabinet:** G12T-75s in a closed 4x12, which drtube.com lists for the JCM800's 1960A. Heads from the first years often came with G12-65s, which aren't here.
- **Drive** is Preamp Volume, with the Master going from 3 to 8. The two capacitors round the pot are fitted by one and a shelf, within 0.5 dB rms.
- **Look:** from Marshall's photo of the reissue: the JCM900's panel and cloth with white piping.
- **Menu:** it's last, because projects save the amp by its place in the list.
- **Assumed:** every knob at noon, the transformer's load and the Artifacts amounts.
- **Left out:** the Low input, which skips the first tube, and the 50 W 2204, which has the same preamp.

## Skywave Receiver

Built 2026-12-31 (`Tools/derive_skywave.py`). The small amp, speaker and room that your Skywave pedal plays through on its web page and in its video. It's not a model of a real amp: it was a few lines of code, so this is a copy of them and not an estimate.

- **Starts as in the video:** Drive 1.5, Reverb 1.5 on Stereo, and the tone knobs at noon. No real amp starts with anything but clean and dry. `startsAt` in its JSON file holds this. `defaultSettings()` leaves it out, because AmpTool's checks start from the clean amp.
- **Drive** is the number in the video's formula: tanh(1.5 x) / 1.5 at 1.5, up to 10. It comes before the EQ, as in the video, so the tone knobs shape the distortion and don't feed it. There's no power amp stage (`"power": null`). As on the other amps the loudness is kept even, which the video doesn't do.
- **Tone knobs:** each is one of the video's three EQ bands. Bite is 2.3 kHz (+4.5 dB at noon), Mud 430 Hz (-3 dB) and Warmth 125 Hz (+2.5 dB). Each goes 9 dB either way. In Logic they're Knobs 1 to 3, where Treble, Mid and Bass are.
- **Cuts:** 82 Hz, and 4.86 kHz at 30 dB/oct. The browser's own two high cuts are squeezed together near the top, so they were fitted: within 0.1 dB up to 9 kHz. Two of the bells belong to that roll-off and go away as High Cut opens.
- **Room:** the page's noise, number for number, run by convolution in `Source/Reverb.cpp`. It starts after 16 ms and dies away in 1.6 s. It adds no delay, and is the same at every sample rate. In mono it's the left side's.
- **How close it is:** the pedal's 72 s from the video, in stereo through a fresh plugin at 44.1 kHz, against the page's own amp: every third-octave band from 50 Hz to 8 kHz is within 0.11 dB, and what's left when one is taken from the other is 37 dB down. It's 2.1 to 2.5 dB quieter than the page's, moving by 0.4 dB as Drive follows the playing. The same holds at 48 and 96 kHz (32 and 36 dB down).
- **Speakers:** its own, and the other 16. Its own is made up, so no other amp has it. Its cuts stay put when the speaker changes.
- **No closed 4x12,** since there's no real speaker behind it.
- **Look:** the pedal's colours, with its northern lights in place of a grille cloth. The tuning dial is only for show.
- **Judgements:** the name, the 9 dB range of the knobs, and the Artifacts amounts (off at the start, as on every amp).
- `PluginTest play skywave IN.wav OUT.wav` plays a file through it as it starts.

## Hadal Lantern, Caldera Forge and Vacancy Motel

Built 2027-01-01 (`Tools/derive_originals.py`), because you liked the Skywave Receiver and asked for more that aren't real amps. Nothing in them is measured or copied: every number is a choice, and none has been tuned by ear yet. Each was given a sound that no other amp here has.

| | Hadal Lantern | Caldera Forge | Vacancy Motel |
|---|---|---|---|
| Sound | Dark and clean, in a slow chorus and a long hall | Heavy, tight and dry | On the edge of breaking up, scooped and bright |
| Starts at | Drive 0.5, Reverb 3.5 on Stereo, Fixed chorus | Drive 6 | Drive 2.5, Reverb 3.5, Flicker 4 |
| Drive | The bass is pushed up 6 dB on the way in, so low notes give way first | Two stages. The bass is kept out of the first. At 6 a 220 Hz note has 27% distortion, where the JCM800 has 17% | One stage that clips one side of the wave first: mostly even harmonics |
| Tone knobs (each 9 dB either way) | 2.6 kHz, 520 Hz, 110 Hz | 3 kHz, 750 Hz, 105 Hz | 3.6 kHz, 600 Hz, 140 Hz. They come before the Drive, so they choose what breaks up |
| Cuts | 58 Hz, 5.2 kHz | 92 Hz, 5 kHz | 76 Hz, 6.4 kHz |
| Effects | Chorus, 3.9 to 7.3 ms at 0.6 Hz. Hall, 5 s | None | Three long springs. Flicker: a tremolo that comes on at once and fades slowly, like a failing neon tube |
| Its own speaker | Pressure Hull | Anvil Speaker | Drive-In Speaker |
| Picture | An anglerfish, whose lure is the pilot light | A volcano, whose crater is | A desert motel, with a star on its sign that is |

- **Speakers:** each has its own and the other 16, and no closed 4x12, like the Skywave Receiver.
- **Hadal in mono:** with one output the chorus is mixed into it, as on the JC-40. It's widest loaded as Mono to Stereo.
- **The looks** are in `Source/Scenes.cpp`. A made-up amp is one `Scene` there: its colours, and functions that draw its picture, knobs, pilot light and the strip across the panel. To add another, add a `Scene`, a set of bells in `Source/ToneStack.cpp` and an entry in the two scripts.

## Genre amps and weird ones

Built 2027-01-02 (`Tools/derive_originals.py`), because you asked for a more varied batch: some for particular genres and some really weird. Like the last three, nothing is measured or copied, every number is a choice, and none has been tuned by ear.

| | For | Sound | Its own effects |
|---|---|---|---|
| Substation 8 | Modern metal, low tunings | Three stages of distortion with the bass cut hard ahead of them, scooped. Starts at Drive 7 | Gate 5 |
| Roller Rink | Funk, disco | Clean and bright | Quack 2.5 (auto-wah), Squeeze 5 (compressor) |
| Hen House | Country | Twang, just breaking up | Slapback 3.5 (one short echo), Squeeze 4 |
| Whispering Parlour | Nothing in particular | It talks | Whisper 2, Voices 6.5, a dark hall at 4 |
| Derelict Satellite | Nothing in particular | Clanging, over a bad connection | Orbit 4 (ring modulator), Signal Loss 3, a hall at 3 |
| Insert Coin | Nothing in particular | An early games console | Player 2 at 3 (a square wave an octave down), 8-Bit 6 |

- **The effects** are in `Source/Special.cpp`, one knob each, at most two to an amp. They come after the amp and before its reverb. They judge the playing by what goes into the amp, because a distorted signal hardly changes in level. At 0 none of it runs and the audio is bit for bit the amp without them. Sensitivity shifts what they react to.
  - Gate: takes 80 dB off the hiss between notes at Drive 7, and 0.1 dB off the front of a note.
  - Squeeze: a soft and a hard note 18 dB apart come out 6 dB apart at 10.
  - Quack: a hard note opens it 1.3 octaves further than a soft one.
  - Orbit: the tone it multiplies by drifts between about 70 and 800 Hz, and is a quarter turn apart on the two sides.
  - Signal Loss: gaps and stuck moments, about twice a second at 10. They come in the same order each time playback starts.
  - 8-Bit: the steps are in proportion to how loud the note is, so that it's as rough at the end of a note as at the start.
  - Player 2: follows one note at a time. Chords confuse it, as they would the real thing.
  - Voices: the resonances of oo, oh, ah, eh and ee (Peterson and Barney, 1952). Harder playing opens the mouth, and it mumbles to itself as well.
- **Slapback** is a fourth kind of reverb, `echo`, with its own name on the knob: 118 ms, gone in half a second.
- **In Logic** they're Effect 1 and Effect 2, two new parameters after the others, so existing automation is untouched.
- **In the amp menu** every made-up amp is under one heading, Originals, after the real ones. `group` in the JSON files sets that.
- **The looks** are in `Source/GenreScenes.cpp` and `Source/WeirdScenes.cpp`.
- `AmpTool special` runs the checks.

## Closed 4x12 cabinet

Built 2026-12-23 (`Tools/derive_cabinet.py`). A Cabinet menu beside the speakers, Open back or Closed 4x12, on the 12-inch guitar amps (not the JC-40, the GK or the Gretsch). It's hidden while the EQ shows. Every amp but the Demeter, the AC100 and the JCM800 starts with Open back, which changes nothing.

- **How:** calculated, not measured. The air in the box moves the speaker's resonance up (a 75 Hz one to about 115 Hz), and the amp's voltage follows the impedance peak, more so with less feedback. The box is taken to be 150 litres, from a 1960A's outside size.
- **What it does:** typically 2 to 5 dB more around 120 Hz and 5 to 10 dB less below 75 Hz; less on the Hiwatt and Deluxe 85, more on the AC30 and AC50. On the Deluxe and Twin the peak is near 170 Hz.
- **Left out:** any effect on the mids, the four speakers together at a distance, and the slanted baffle. A real 4x12 may well sound bigger in the lows than this from further away.
- `AmpTool cabinet` runs the checks.

## Reverb

Built 2026-12-27 (`Source/Reverb.cpp`). Not tuned by ear, and no amp's reverb has been measured. Every one starts at 0, where the audio is untouched, except the made-up amps' (see their sections).

- **Which amps:** those whose real one has it. Eight have a spring tank. Which tank is from a parts seller's list (evatco.com.au):

| Tank | Amps |
|---|---|
| Long, 2 springs, long decay (4AB3C1B, 4EB3C1B) | Deluxe Reverb, Twin, DeVille |
| Long, 3 springs, medium decay (9AB2A1B) | Trem-O-Verb |
| Short, 3 springs, medium decay (8EB2C1B, 8DB2C1D) | Deluxe 85, Blues Junior, JCM900, Valvestate |

- **How the springs work:** the published model by Valimaki, Parker and Abel. Sound runs down each spring and back, and high notes travel slower than low ones, so each return of a pick attack is a chirp. The delays and decay times are the maker's. The short tank's delays weren't found and are a guess (29, 33 and 37 ms).
- **Mono or Stereo:** the menu under the knob. Mono is one tank in the middle, as in the real amps. Stereo gives each side its own tank of the same make, slightly different, so the reverb spreads while the guitar stays in the middle. It needs the plugin loaded as Mono to Stereo or as stereo; with one output it's dimmed.
- **The JC-40's** is digital and stereo on the real amp, so it starts on Stereo. Nothing is published about it: here it's a plain hall of about 2 seconds, and a guess.
- **Loudness:** at 10 it's a little louder than the guitar, and at 3 about 8 dB quieter. That's a judgement.
- **The Skywave Receiver's** is the room from the pedal's web page, a third kind: see its section.
- **With Drive up** the reverb stays clear. On a real amp it goes through the power tubes and distorts with the rest. Here it comes after the whole amp, which is what lets it be stereo cheaply.
- **CPU:** the springs take about 0.6% of one core in mono and 1.2% in stereo, the hall 0.3%, the Skywave Receiver's room 0.5% and 0.9%, and nothing at 0.
- **Bounces:** with Reverb up the plugin tells the host how long the tail is, so it isn't cut off.
- **To use your own Deluxe Reverb's:** record the same sound through it twice without moving the mic, Reverb at 0 and then up. The difference is its reverb.
- `AmpTool reverb` runs the checks. `Tools/derive_effects.py` holds the figures.

## Tremolo

Built 2026-12-27 (`Source/Tremolo.cpp`), on the Deluxe Reverb (Vibrato channel), Twin, Trem-O-Verb and Bluesbreaker (Input II). Not tuned by ear. Intensity starts at 0, where the audio is untouched. The AC30's is a different circuit and is as it was.

- **Fender's** is a photoresistor lit by a neon lamp, from the AB763 drawing: up to 9.5 dB deep. It drops quickly and recovers slowly, so it's shallower when fast (about 6 dB at 10 Hz). How fast the lamp and photoresistor react is a typical figure. The drawing's oscillator works out at 3.1 to 11 Hz.
- **Marshall's** is a transistor, from the 1962 reissue's drawing: up to 8.3 dB deep and close to on and off. On Channel I the same circuit does less than half a dB, so it isn't there. Its oscillator works out at 2.8 to 6.4 Hz.
- **Mesa's** drawing wasn't available for this, so Fender's stands in for it.
- **Speed** goes from 0.5 to 12 Hz on all of them, because the AC30's vibrato shares the control.
- **Loudness** stays the same on average. The real ones get quieter as Intensity goes up.
- `AmpTool tremolo` runs the checks.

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

## Drive

Built 2026-12-24: a Drive knob on every amp that distorts the way that amp does turned up. It isn't tuned by ear yet. At 0, the default on every real amp, none of it runs, and renders of all 20 amps are byte for byte what they were before it was added.

- **What the knob is:** the amp's own Volume (or Gain) from 0 to 10. Where there's a Master as well, it goes up with it. Loudness is held about steady, so it changes the sound and not the level (see Loudness).
- **How amps differ:** each is the list of stages in its drawing (`Tools/derive_drive.py`, stored as `drive` in the JSON files). What sets them apart is which stage runs out first, how much bass or treble reaches it, whether feedback hides it until the last moment, and how far the power supply sags.
- **How a stage is made:** its curve is solved from the tube's published equations (Norman Koren's) with the drawing's supply, resistors and load (`Source/DriveCurves.cpp`). Grid current shifts a stage's bias on loud notes, and a power amp moves between a rested and a loaded curve.
- **Quiet playing keeps the voice curve.** Whatever a stage does to the tone on the way in is taken off at the end, so only what gets distorted depends on it: within 0.5 dB from 80 Hz to 10 kHz up to Drive 5. Above that the bright capacitors fade, as they do on the real amps, so the AC30's Brilliance, the SV20's input I and others get fuller.
- **Level:** a DI that peaks at -12 dBFS counts as a guitar peaking at 0.3 V. Sensitivity shifts this too: turn it up if Drive does too little.
- **Loudness (2026-12-26):** an amp that has run out can't get any louder, so the hotter the guitar, the more level Drive used to lose: right for a DI peaking at -12 dBFS, but 5 dB down at -6 and 11 dB at 0. Now the plugin finds out how loud the playing gets (`Source/PlayingLevel.h`), and each amp has a table of corrections for it, from 18 dB below the typical level to 18 dB above.
- **How it finds out:** it learns from the first 20 seconds of playing, a hot guitar within a few of them, and then holds nearly still, so it doesn't follow your dynamics: a softer verse brings it down by 2 dB a minute. Only something clearly louder that goes on for a few seconds makes it learn again. Plugging in a cable doesn't (the first version stayed up to 18 dB too loud for minutes after that). It works at Drive 0 too, starts from what Sensitivity says, and is saved with the project so that a bounce sounds like what you heard. `AmpTool playing` checks all this.
- **What's left of it:** the tables suit a mix of chords, lead notes and palm mutes (`waysToPlay` in `Tests/AmpTool.cpp`), weighted to come closest to 96 real performances from Logic's loops, where every amp averages within about 1.5 dB. One correction can't suit every way of playing: chords and low notes come out a little louder than clean and high notes a little quieter. It's most on the JCM800 and the SV20's input I, which get fuller as they're turned up, as the real ones do: there bright, high playing can lose 5 dB or more and palm mutes gain as much. `AmpTool drive` prints how far each is off.
- **Checked against the drawings:** AC100's first tube 79 V at its plate (80 on the drawing), 2.9 V at its cathode (3.1); AC30's 180 V (170) and 1.5 V (1.6), its Top Boost tube 196 V (180); AC50's 88 V (100) and 262 V (250); JCM800's three tubes 214 V (210), 254 V (250) and 170 V (165). The Deluxe's power amp needs 2 dB less than the levels measured at robrobinette.com, and the DeVille's 2 dB less than Fender's test voltages.
- **Sound quality:** 8 times oversampling, and each curve is averaged between samples. Everything that isn't a harmonic is at least 70 dB down for notes up to 2.5 kHz with every amp at 10. At 5 kHz, far above a guitar's notes, the Blues Junior is the worst at -46 dB.
- **CPU:** 3 to 5% of one core while it's up, nothing at 0. The oversampling delays the sound by a fraction of a millisecond while it's up, which isn't reported to the host.

Where it starts, and how (the setting where a hard-played note reaches about 10% distortion):

| Amp | Starts at | Character |
|---|---|---|
| SV20 | 1-2 (I), 3 (II) | Tubes with small cathode capacitors, then EL34s that run out at 20 W |
| DeVille | 2 | Its Volume has little range, as Fender's test voltages show too |
| AC30 | 3 (Brilliance), 5 (Normal) | Gradual: no feedback, sagging EL84s |
| JC-40 | 3 | Buzzy and uneven: one transistor on a very low supply |
| AC100 | 3-4 | No feedback, but twice the AC50's power |
| JCM900 | 4 | Hard and even: four LEDs, then tubes |
| JCM800 | 5 | Three tubes in a row, the second nearly cut off, so uneven at first; little bass reaches them, so it stays tight |
| Blues Junior, Demeter, Deluxe 85 | 4 | Three tubes into EL84s; a tweed Bassman's stages; diodes |
| Bluesbreaker | 5 (I), 4 (II) | A tube, one with a follower that squashes the peaks, then 5881s |
| Deluxe Reverb | 4-5 (Vibrato), 6 (Normal) | 6V6s and a tube rectifier |
| Trem-O-Verb, TriAxis, Valvestate | 5 | Preamp tubes; the same; LEDs with the bass kept out |
| Orange, Hiwatt | 6 | Thick; tight, held straight by feedback until it stops |
| AC50 | 8 (Brilliant), 6 (Normal) | A cool first tube |
| Twin, GK | 7-8 | Clean until late, then all at once |
| Gretsch | 9 | One power tube on its own: the most even harmonics. At 10 it's the real amp at its own Volume's setting |

- **Estimates:** the Deluxe 85, JC-40 and GK, whose circuits aren't known, and the Demeter's. Most amps' supplies, bias and transformer loads are typical figures, not read from a drawing. `Tools/derive_drive.py` lists which.
- **Channels:** the JCM900's LEDs are Channel A's own. The Valvestate's Drive is the Normal channel's Crunch switch. The Trem-O-Verb's and TriAxis's stay in the clean modes that were built, so their high-gain modes aren't here.
- **Artifacts** judges your playing by the clean signal, because a distorted one hardly changes in level, and works on the distorted sound.
- **Left out:** the output transformer's own distortion, how a speaker's impedance changes the clipping, and hum and noise.
- **Look:** the Drive knob is red and the Artifacts knob blue on every amp, in the shape of that amp's own knobs. On the Deluxe 85, whose knobs are all red, Drive is amber.
- **Checks:** `AmpTool drive AMP.json`. To hear a DI through an amp without the plugin: `AmpTool render AMP.json IN.wav OUT.wav 6`. After changing an amp in `derive_drive.py`, run it for that amp: it also levels it.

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
- **Formats:** AU for Logic on the Mac, VST3 on Windows (added 2026-12-25). Both also build a Standalone app, useful for quick testing.
- **Architecture:** universal binary (Apple Silicon and Intel).
- **Validation:** Apple's `auval` tool must pass before every test in Logic. On Windows, `pluginval` does the same job.
- **Windows:** `.github/workflows/windows.yml` builds and tests the VST3 on GitHub's Windows machines at every push of code. Download it from the run's page, under Artifacts, and copy `Jonah's Amp Simulator.vst3` to `C:\Program Files\Common Files\VST3`. To build it on a PC instead: Visual Studio with C++, then `cmake -B build -A x64` and `cmake --build build --config Release`.
- **Windows lettering:** Windows lacks the Mac's typefaces, so `Source/AmpLook.cpp` swaps in the nearest ones it has. Building with `LVAS_WINDOWS_FONTS=1` shows them on the Mac, all but the brush script.
- **All checks at once:** `ctest --test-dir build -C Release -j 6`, on either system.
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
- [ ] The reverbs and tremolos tuned by ear, the JC-40's reverb most of all
- [ ] Two recordings of the Deluxe Reverb with its Reverb at 0 and up, to match its real tank (see Reverb)
- [ ] A recording of your JC-40's line outs, for the chorus's real figures (see JC-40 chorus and vibrato), and the chorus tuned by ear
- [ ] The Deluxe 85's speaker (a Legend-type Eminence is assumed; a 67- code on its frame would confirm the maker)
- [ ] The mic used for the Deluxe 85 and JC-40 presets (an SM57 is likely)
- [ ] The Deluxe Reverb's speaker (a C12K is assumed), and any recording of a Twin, D120F or 12T6
- [ ] Drive tuned by ear on real DI tracks, the JC-40, GK and Deluxe 85 most of all
- [ ] A few DI + miked track pairs for listening tests
