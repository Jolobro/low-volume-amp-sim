// Checks the plugin's parameters: one shared set that follows the selected amp, while
// every amp keeps its own settings. Prints them, then runs the checks.
//
// PluginTest play AMP IN.wav OUT.wav plays a file through a fresh plugin with that amp chosen and nothing else touched.
//
// PluginTest images DIR [AMP ...] [CONTROL=VALUE ...] draws the window for each amp instead, with the grille and with the EQ curve, as in Design/.
#include "../Source/PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <thread>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #undef near // an old Windows keyword, and a function here
#else
 #include <CoreFoundation/CoreFoundation.h>
#endif

using P = LowVolumeAmpSimProcessor;

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    failures += ok ? 0 : 1;
}

static void set (P& p, const juce::String& id, float value)
{
    auto& param = *p.getState().getParameter (id);
    param.setValueNotifyingHost (param.convertTo0to1 (value));
}
static float get (P& p, const juce::String& id) { return p.getState().getRawParameterValue (id)->load(); }
static juce::String nameOf (P& p, size_t slot) { return p.getState().getParameter (P::slotId (slot))->getName (100); }

// Lets the plugin's timers and messages run for a moment, as a host's window would.
static void runMessages()
{
#if JUCE_WINDOWS
    for (const auto end = GetTickCount64() + 150; GetTickCount64() < end;)
    {
        for (MSG m; PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE);)
        {
            TranslateMessage (&m);
            DispatchMessageW (&m);
        }
        Sleep (1);
    }
#else
    CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.15, false);
#endif
}
static bool near (double a, double b) { return std::abs (a - b) < 0.001; }

static size_t ampIndex (P& p, const juce::String& id)
{
    for (size_t i = 0; i < p.getAmps().size(); ++i)
        if (p.getAmps()[i].id == id)
            return i;
    jassertfalse;
    return 0;
}

// As a host does: changes parameters off the message thread, then runs a block.
static void onAudioThread (P& p, std::function<void()> change)
{
    std::thread ([&]
    {
        change();
        juce::AudioBuffer<float> buffer (1, 64);
        juce::MidiBuffer midi;
        buffer.clear();
        p.processBlock (buffer, midi);
    }).join();
}

static int drawImages (const juce::File& folder, juce::StringArray amps)
{
    juce::StringPairArray controls;
    for (int i = amps.size(); --i >= 0;)
        if (amps[i].contains ("="))
        {
            controls.set (amps[i].upToFirstOccurrenceOf ("=", false, false), amps[i].fromFirstOccurrenceOf ("=", false, false));
            amps.remove (i);
        }

    P p;
    p.setPlayConfigDetails (1, 1, 48000.0, 64);
    p.prepareToPlay (48000.0, 64);
    for (size_t i = 0; i < p.getAmps().size(); ++i)
    {
        const auto& amp = p.getAmps()[i];
        if (! amps.isEmpty() && ! amps.contains (amp.id))
            continue;
        for (bool eq : { false, true })
        {
            p.setShowingEq (eq);
            set (p, "amp", (float) i);
            runMessages();
            for (const auto& id : controls.getAllKeys())
                set (p, id, controls[id].getFloatValue());
            const std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            runMessages();
            const auto file = folder.getChildFile (amp.id + (eq ? "-eq.png" : ".png"));
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f), out);
            std::cout << file.getFullPathName() << std::endl; // at once, in case the next one crashes
        }
    }
    return 0;
}

static int playFile (const juce::String& amp, const juce::File& in, const juce::File& out)
{
    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (in.createInputStream().release(), true));
    if (reader == nullptr)
        return 1;
    const int channels = (int) reader->numChannels, length = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> audio (channels, length);
    reader->read (&audio, 0, length, 0, true, true);

    P p;
    p.setPlayConfigDetails (channels, channels, reader->sampleRate, 512);
    p.prepareToPlay (reader->sampleRate, 512);
    set (p, "amp", (float) ampIndex (p, amp));
    runMessages();
    p.prepareToPlay (reader->sampleRate, 512);
    juce::MidiBuffer midi;
    double longest = 0;
    for (int start = 0; start < length; start += 512)
    {
        juce::AudioBuffer<float> block (audio.getArrayOfWritePointers(), channels, start, juce::jmin (512, length - start));
        const auto begin = juce::Time::getMillisecondCounterHiRes();
        p.processBlock (block, midi);
        longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - begin);
    }
    std::cout << p.getAmps()[(size_t) p.getSelectedAmp()].name << ": the slowest 512 samples took " << longest << " ms\n";

    out.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (out.createOutputStream().release());
    const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (reader->sampleRate).withNumChannels (channels).withBitsPerSample (32)
                                                         .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, length) ? 0 : 1;
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    if (argc == 5 && juce::String (argv[1]) == "play")
        return playFile (argv[2], juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]), juce::File::getCurrentWorkingDirectory().getChildFile (argv[4]));
    if (argc > 2 && juce::String (argv[1]) == "images")
        return drawImages (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]), juce::StringArray (argv + 3, argc - 3));

    P p;
    p.setPlayConfigDetails (1, 1, 48000.0, 64);
    p.prepareToPlay (48000.0, 64);
    const auto ac30 = ampIndex (p, "ac30"), twin = ampIndex (p, "twin"), gk = ampIndex (p, "gk800rb"), jc = ampIndex (p, "jc40");
    auto choose = [&] (size_t amp) { set (p, "amp", (float) amp); runMessages(); };

    std::cout << p.getParameters().size() << " parameters\n";
    for (size_t i = 0; i < p.getAmps().size(); ++i)
    {
        choose (i);
        std::cout << p.getAmps()[i].name << ": ";
        for (size_t s = P::knob1; s <= P::switch2; ++s)
            std::cout << nameOf (p, s) << (s < P::switch2 ? ", " : "\n");

        // Fresh, every amp is exactly as recorded.
        const auto now = p.readSettings (i), recorded = lvas::defaultSettings (p.getAmps()[i]);
        bool same = now.speaker == 0 && now.channel == 0 && near (now.lowCutHz, recorded.lowCutHz) && near (now.highCutHz, recorded.highCutHz)
                    && now.lowCutSlope == recorded.lowCutSlope && now.highCutSlope == recorded.highCutSlope && juce::exactlyEqual (now.volume, 1.0) && near (now.drive, p.getAmps()[i].startDrive);
        for (size_t k = 0; k < lvas::numToneKnobs; ++k)
            if (k < lvas::toneKnobCount (p.getAmps()[i].toneCircuit))
                same = same && near (now.tone[k], recorded.tone[k]);
        check (same, p.getAmps()[i].name + " starts as recorded");
    }

    // Only the made-up amps start with some Drive and effects: the Skywave Receiver as in the pedal's video, and the others as
    // in Tools/derive_originals.py. Every real amp is clean and dry.
    const auto skywave = ampIndex (p, "skywave"), hadal = ampIndex (p, "hadal"), caldera = ampIndex (p, "caldera"), vacancy = ampIndex (p, "vacancy"),
                 substation = ampIndex (p, "substation"), rink = ampIndex (p, "rollerrink"), hens = ampIndex (p, "henhouse"), seance = ampIndex (p, "seance"),
                 satellite = ampIndex (p, "satellite"), arcade = ampIndex (p, "insertcoin");
    const std::vector<size_t> madeUp { skywave, hadal, caldera, vacancy, substation, rink, hens, seance, satellite, arcade };
    auto isMadeUp = [&] (size_t i) { return std::find (madeUp.begin(), madeUp.end(), i) != madeUp.end(); };
    bool clean = true;
    for (size_t i = 0; i < p.getAmps().size(); ++i)
        if (! isMadeUp (i))
            clean = clean && juce::exactlyEqual (p.readSettings (i).drive, 0.0) && juce::exactlyEqual (p.readSettings (i).reverb.level, 0.0)
                    && juce::exactlyEqual (p.readSettings (i).tremolo.depth, 0.0) && p.readSettings (i).chorus.mode == lvas::ChorusMode::off && p.getAmps()[i].specials.empty();
    check (clean, "every real amp starts clean and dry");
    auto startsAt = [&] (size_t i, double drive, double reverb, double tremolo, lvas::ChorusMode chorus, lvas::SpecialKnobs specials = {})
    {
        const auto s = p.readSettings (i);
        check (near (s.drive, drive) && near (s.reverb.level, reverb) && near (s.tremolo.depth, tremolo) && s.chorus.mode == chorus && near (s.specials[0], specials[0]) && near (s.specials[1], specials[1]), p.getAmps()[i].name + " starts with its own Drive and effects");
    };
    startsAt (skywave, 0.15, 0.15, 0.0, lvas::ChorusMode::off);
    startsAt (hadal, 0.05, 0.35, 0.0, lvas::ChorusMode::fixed);
    startsAt (caldera, 0.6, 0.0, 0.0, lvas::ChorusMode::off);
    startsAt (vacancy, 0.25, 0.35, 0.4, lvas::ChorusMode::off);
    startsAt (substation, 0.7, 0.0, 0.0, lvas::ChorusMode::off, { 0.5, 0.0 });
    startsAt (rink, 0.05, 0.0, 0.0, lvas::ChorusMode::off, { 0.25, 0.5 });
    startsAt (hens, 0.15, 0.35, 0.0, lvas::ChorusMode::off, { 0.4, 0.0 });
    startsAt (seance, 0.3, 0.4, 0.0, lvas::ChorusMode::off, { 0.2, 0.65 });
    startsAt (satellite, 0.25, 0.3, 0.0, lvas::ChorusMode::off, { 0.4, 0.3 });
    startsAt (arcade, 0.5, 0.0, 0.0, lvas::ChorusMode::off, { 0.3, 0.6 });

    std::cout << "Amps keep their own settings\n";
    choose (twin);
    set (p, "treble", 8.0f);
    choose (gk);
    set (p, "treble", 2.0f);
    set (p, "cut", 9.0f);
    check (near (p.readSettings (gk).tone[2], 0.9), "Knob 4 is the GK's Lo-Mid");
    choose (twin);
    check (near (get (p, "treble"), 8.0) && near (p.readSettings (twin).tone[0], 0.8), "the Twin's Treble came back");
    check (near (p.readSettings (gk).tone[0], 0.2), "the GK's stayed");

    std::cout << "Speakers\n";
    const auto choice = p.getControls (twin).speakerChoices[4];
    set (p, "speaker", (float) choice);
    check (p.readSettings (twin).speaker == 4, "a speaker choice reaches the amp's own list");
    check (p.getState().getParameter ("speaker")->getCurrentValueAsText() == p.getAmps()[twin].speakers[4].name, "and has the right name");
    {
        auto names = p.getState().getParameter ("speaker")->getAllValueStrings();
        const int listed = names.size();
        names.removeDuplicates (false);
        const int real = (int) p.getAmps()[twin].speakers.size();
        bool last = names.size() == listed && listed == real + (int) madeUp.size(), others = true;
        for (size_t m = 0; m < madeUp.size() && last; ++m)
        {
            const auto own = p.getAmps()[madeUp[m]].speakers[0].name;
            last = names[real + (int) m] == own;
            for (size_t i = 0; i < p.getAmps().size(); ++i)
                for (const auto& s : p.getAmps()[i].speakers)
                    others = others && (i == madeUp[m] || s.name != own);
        }
        check (last, "no speaker is listed twice, and the made-up amps' own come last");
        check (others, "which no other amp has");
    }

    std::cout << "Cabinets\n";
    const auto jcm = ampIndex (p, "jcm900"), tgp = ampIndex (p, "tgp3"), gretsch = ampIndex (p, "gretsch6150");
    check (! p.readSettings (jcm).closedBack && p.readSettings (tgp).closedBack, "each amp starts with its own");
    choose (jcm);
    set (p, "cabinet", 1.0f);
    choose (gretsch);
    set (p, "cut", 4.0f);     // its one knob
    set (p, "volume", -6.0f); // Master
    check (! p.readSettings (gretsch).closedBack && ! p.getControls (gretsch).used[P::cabinet], "an amp without the choice ignores it");
    choose (twin);
    {
        juce::MemoryBlock block;
        p.getStateInformation (block);
        P r;
        r.setStateInformation (block.getData(), (int) block.getSize());
        check (r.readSettings (jcm).closedBack && ! r.readSettings (twin).closedBack && r.readSettings (tgp).closedBack, "and they're saved");
        check (near (r.readSettings (gretsch).tone[0], 0.4) && std::abs (r.readSettings (gretsch).volume - 0.501) < 0.01, "the Gretsch's Volume and Master are saved apart");
    }

    std::cout << "Drive\n";
    choose (ac30);
    set (p, "drive", 6.0f);
    choose (jcm);
    check (near (p.readSettings (ac30).drive, 0.6) && near (get (p, "drive"), 0.0), "each amp has its own, and starts clean");
    set (p, "drive", 10.0f);
    {
        juce::MemoryBlock block;
        p.getStateInformation (block);
        P r;
        r.setStateInformation (block.getData(), (int) block.getSize());
        check (near (r.readSettings (ac30).drive, 0.6) && near (r.readSettings (jcm).drive, 1.0) && near (r.readSettings (twin).drive, 0.0), "and they're saved");
    }
    set (p, "drive", 0.0f);
    choose (twin);
    {
        // It finds out how loud the playing gets, whatever Drive is at, and holds on to it. These are steady notes, which read
        // 1.5 dB more than their level: AmpTool playing tries it with guitar parts.
        auto play = [] (P& plugin, double levelDb, double seconds)
        {
            const double level = std::sqrt (2.0) * juce::Decibels::decibelsToGain (levelDb, -200.0);
            juce::AudioBuffer<float> buffer (1, 64);
            juce::MidiBuffer midi;
            for (int start = 0; start < (int) (48000 * seconds); start += 64)
            {
                for (int i = 0; i < 64; ++i)
                    buffer.setSample (0, i, (float) (level * std::sin (juce::MathConstants<double>::twoPi * 220.0 * (start + i) / 48000.0)));
                plugin.processBlock (buffer, midi);
            }
        };
        auto fresh = []
        {
            auto plugin = std::make_unique<P>();
            plugin->setPlayConfigDetails (1, 1, 48000.0, 64);
            plugin->prepareToPlay (48000.0, 64);
            return plugin;
        };
        auto playing = [&twin] (P& plugin) { return plugin.readSettings (twin).playingDb; };
        auto isAbout = [&playing] (P& plugin, double levelDb, double within = 0.3) { return std::abs (playing (plugin) - levelDb) < within; };

        const auto a = fresh(), quiet = fresh(), saved = fresh();
        check (near (playing (*a), lvas::typicalPlayingDb), "starts at the typical playing level");
        play (*a, -60.0, 5.0);
        check (near (playing (*a), lvas::typicalPlayingDb), "hiss doesn't change it");
        set (*quiet, "sensitivity", 12.0f);
        play (*quiet, -200.0, 0.1);
        check (isAbout (*quiet, lvas::typicalPlayingDb - 12.0), "Sensitivity says what to expect until something's been heard");
        play (*quiet, -34.0, 15.0);
        set (*quiet, "sensitivity", 0.0f);
        play (*quiet, -34.0, 1.0);
        check (isAbout (*quiet, -32.5), "but not after that");
        const auto soft = fresh();
        play (*soft, -36.0, 15.0);
        check (isAbout (*soft, -34.5), "a quiet guitar is known within 15 s");
        play (*a, -12.0, 4.0);
        check (isAbout (*a, -10.5), "a hot one within 4 s");

        play (*a, -12.0, 20.0);
        play (*a, -200.0, 20.0);
        a->prepareToPlay (48000.0, 64);
        check (isAbout (*a, -10.5), "it stays through a rest and a restart");
        play (*a, -24.0, 60.0);
        check (isAbout (*a, -12.5), "quieter playing brings it down by only 2 dB a minute");
        play (*a, 0.0, 0.06);
        play (*a, -200.0, 5.0);
        check (isAbout (*a, -12.5, 1.5), "plugging in a cable hardly changes it");

        juce::MemoryBlock block;
        a->getStateInformation (block);
        saved->setStateInformation (block.getData(), (int) block.getSize());
        check (near (playing (*saved), playing (*a)), "it's saved");
        for (auto* plugin : { a.get(), saved.get() })
            play (*plugin, -30.0, 10.0);
        check (near (playing (*saved), playing (*a)), "and so is how sure it is");
        for (auto* plugin : { a.get(), soft.get() })
            play (*plugin, -6.0, 6.0);
        check (isAbout (*a, -4.5) && isAbout (*soft, -4.5), "a few seconds of something much louder do change it");
    }

    std::cout << "Chorus\n";
    choose (jc);
    check (p.readSettings (jc).chorus.mode == lvas::ChorusMode::off, "the JC-40 starts with it off");
    check (nameOf (p, P::vibratoSpeed) == "Vib/Chorus Speed" && near (get (p, "vibratoSpeed"), p.getAmps()[jc].chorus->fixedHz) && near (get (p, "vibratoDepth"), 10.0),
           "and Speed and Depth where Fixed is");
    set (p, "chorusMode", (float) lvas::ChorusMode::manual);
    set (p, "vibratoSpeed", 3.0f);
    choose (ac30);
    check (nameOf (p, P::vibratoSpeed) == "Vibrato Speed" && near (get (p, "vibratoSpeed"), 6.0), "the AC30 has a Speed of its own");
    {
        juce::MemoryBlock block;
        p.getStateInformation (block);
        P r;
        r.setStateInformation (block.getData(), (int) block.getSize());
        const auto s = r.readSettings (jc).chorus;
        check (s.mode == lvas::ChorusMode::manual && near (s.speedHz, 3.0) && near (s.depth, 1.0) && near (r.readSettings (ac30).vibrato.speedHz, 6.0), "and they're saved");
    }

    std::cout << "Mono and stereo\n";
    {
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        auto allows = [&p] (const juce::AudioChannelSet& in, const juce::AudioChannelSet& out)
        {
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (in);
            layout.outputBuses.add (out);
            return p.checkBusesLayoutSupported (layout);
        };
        check (allows (mono, mono) && allows (mono, stereo) && allows (stereo, stereo) && ! allows (stereo, mono), "it loads as mono, mono to stereo, and stereo");

        // The same noise through a fresh plugin.
        auto play = [] (size_t amp, lvas::ChorusMode mode, int ins, int outs)
        {
            P plugin;
            plugin.setPlayConfigDetails (ins, outs, 48000.0, 64);
            set (plugin, "amp", (float) amp);
            set (plugin, "chorusMode", (float) mode);
            plugin.prepareToPlay (48000.0, 64);
            juce::Random noise (7);
            std::vector<std::vector<float>> heard ((size_t) outs);
            juce::AudioBuffer<float> buffer (juce::jmax (ins, outs), 64);
            juce::MidiBuffer midi;
            for (int block = 0; block < 150; ++block)
            {
                for (int i = 0; i < 64; ++i)
                {
                    const float v = 0.2f * (noise.nextFloat() - 0.5f);
                    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                        buffer.setSample (ch, i, v);
                }
                plugin.processBlock (buffer, midi);
                for (int ch = 0; ch < outs; ++ch)
                    heard[(size_t) ch].insert (heard[(size_t) ch].end(), buffer.getReadPointer (ch), buffer.getReadPointer (ch) + 64);
            }
            return heard;
        };
        const auto one = play (twin, lvas::ChorusMode::fixed, 1, 1), two = play (twin, lvas::ChorusMode::fixed, 1, 2);
        check (two[0] == one[0] && two[1] == one[0], "an amp without a chorus is the same on both sides, and as in mono");
        const auto off = play (jc, lvas::ChorusMode::off, 1, 2), on = play (jc, lvas::ChorusMode::fixed, 1, 2), mixed = play (jc, lvas::ChorusMode::fixed, 1, 1);
        check (off[0] == play (jc, lvas::ChorusMode::off, 1, 1)[0] && off[1] == off[0], "so is the JC-40 with its chorus off");
        check (on[0] == off[0] && on[1] != off[1], "with it on, the left is still the amp and the right is the effect");
        check (mixed[0] != off[0], "and in mono it's heard too");
        check (play (jc, lvas::ChorusMode::fixed, 2, 2) == on, "a stereo track with the same on both sides sounds the same");
    }

    std::cout << "Reverb and tremolo\n";
    {
        const auto deluxe = ampIndex (p, "deluxereverb"), bluesbreaker = ampIndex (p, "bluesbreaker");
        bool off = true, widths = true;
        for (size_t i = 0; i < p.getAmps().size(); ++i)
        {
            const auto s = p.readSettings (i);
            off = off && near (s.reverb.level, p.getAmps()[i].startReverb) && near (s.tremolo.depth, p.getAmps()[i].startTremolo);
            widths = widths && s.reverb.stereo == (i == jc || i == skywave || i == hadal || i == seance || i == satellite);
        }
        check (off, "every amp starts without, but the made-up ones with their own");
        check (widths, "the springs start in mono, as they are, and the halls and the Skywave Receiver's room in stereo");
        check (near (p.getTailLengthSeconds(), 0.1), "so there's no tail to wait for");

        choose (deluxe);
        check (nameOf (p, P::vibratoDepth) == "Tremolo Intensity" && nameOf (p, P::vibratoSpeed) == "Tremolo Speed" && near (get (p, "vibratoSpeed"), 5.0), "Speed and Depth are the tremolo's on the Deluxe Reverb");
        set (p, "reverb", 4.0f);
        set (p, "reverbWidth", 1.0f);
        set (p, "vibratoDepth", 6.0f);
        check (p.getTailLengthSeconds() > 3.0, "with Reverb up the host waits for it");
        choose (bluesbreaker);
        check (nameOf (p, P::reverb) == "Reverb (not used)" && near (get (p, "vibratoDepth"), 0.0) && near (p.getTailLengthSeconds(), 0.1), "the Bluesbreaker has a tremolo of its own, and no reverb");
        choose (ac30);
        check (nameOf (p, P::vibratoDepth) == "Vibrato Depth" && near (get (p, "vibratoDepth"), 7.0), "the AC30's vibrato is as it was");
        juce::MemoryBlock block;
        p.getStateInformation (block);
        P r;
        r.setStateInformation (block.getData(), (int) block.getSize());
        const auto s = r.readSettings (deluxe);
        check (near (s.reverb.level, 0.4) && s.reverb.stereo && near (s.tremolo.depth, 0.6) && near (r.readSettings (twin).reverb.level, 0.0), "and they're saved");

        auto play = [] (size_t amp, float width)
        {
            P plugin;
            plugin.setPlayConfigDetails (1, 2, 48000.0, 64);
            set (plugin, "amp", (float) amp);
            set (plugin, "reverb", 5.0f);
            set (plugin, "reverbWidth", width);
            plugin.prepareToPlay (48000.0, 64);
            juce::Random noise (7);
            juce::AudioBuffer<float> buffer (2, 64);
            juce::MidiBuffer midi;
            double difference = 0;
            for (int i = 0; i < 400; ++i)
            {
                for (int n = 0; n < 64; ++n)
                    buffer.setSample (0, n, 0.2f * (noise.nextFloat() - 0.5f));
                plugin.processBlock (buffer, midi);
                for (int n = 0; n < 64; ++n)
                    difference = std::max (difference, (double) std::abs (buffer.getSample (0, n) - buffer.getSample (1, n)));
            }
            return difference;
        };
        check (play (twin, 0.0f) <= 0.0 && play (twin, 1.0f) > 0.001, "Mono is the same on both sides and Stereo isn't");
    }

    std::cout << "The made-up amps' own effects\n";
    {
        choose (rink);
        check (nameOf (p, P::special1) == "Effect 1: Quack" && nameOf (p, P::special2) == "Effect 2: Squeeze" && near (get (p, "special2"), 5.0), "have their names and settings");
        set (p, "special1", 8.0f);
        choose (hens);
        check (nameOf (p, P::special1) == "Effect 1: Squeeze" && nameOf (p, P::special2) == "Effect 2 (not used)" && nameOf (p, P::reverb) == "Slapback" && near (get (p, "special1"), 4.0), "each amp has its own");
        choose (twin);
        check (nameOf (p, P::special1) == "Effect 1 (not used)", "a real one has none");
        juce::MemoryBlock block;
        p.getStateInformation (block);
        P r;
        r.setStateInformation (block.getData(), (int) block.getSize());
        check (near (r.readSettings (rink).specials[0], 0.8) && near (r.readSettings (rink).specials[1], 0.5) && near (r.readSettings (hens).specials[0], 0.4), "and they're saved");
    }

    std::cout << "Automation\n";
    onAudioThread (p, [&] { set (p, "treble", 3.0f); set (p, "amp", (float) jc); });
    check (near (p.readSettings (jc).tone[0], 0.3) && near (p.readSettings (twin).tone[0], 0.8), "knob then amp in one block: the new amp's");
    onAudioThread (p, [&] { set (p, "amp", (float) gk); set (p, "treble", 4.0f); });
    check (near (p.readSettings (gk).tone[0], 0.4) && near (p.readSettings (jc).tone[0], 0.3), "amp then knob: likewise");
    runMessages();
    check (near (get (p, "treble"), 4.0) && near (get (p, "cut"), 9.0) && nameOf (p, P::knob2) == "Knob 2: Hi-Mid", "the controls follow");

    std::cout << "Saving\n";
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    P q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    check (q.getSelectedAmp() == (int) gk && near (get (q, "treble"), 4.0) && near (get (q, "cut"), 9.0), "the selected amp's controls");
    check (near (q.readSettings (twin).tone[0], 0.8) && q.readSettings (twin).speaker == 4 && near (q.readSettings (jc).tone[0], 0.3), "the other amps' settings");

    // As the version with a parameter per amp and control saved it.
    const juce::String old = "<LowVolumeAmpSim showEq=\"1\"><PARAM id=\"amp\" value=\"" + juce::String (twin) + "\"/><PARAM id=\"sensitivity\" value=\"3\"/>"
        "<PARAM id=\"treble\" value=\"7\"/><PARAM id=\"cut\" value=\"4\"/><PARAM id=\"twin_treble\" value=\"6\"/><PARAM id=\"twin_middle\" value=\"1\"/>"
        "<PARAM id=\"twin_bright\" value=\"1\"/><PARAM id=\"twin_speaker\" value=\"2\"/><PARAM id=\"gk800rb_lo-mid\" value=\"8\"/></LowVolumeAmpSim>";
    juce::MemoryBlock oldData;
    juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (old), oldData);
    q.setStateInformation (oldData.getData(), (int) oldData.getSize());
    const auto t = q.readSettings (twin);
    check (near (t.tone[0], 0.6) && near (t.tone[1], 0.1) && t.bright && t.speaker == 2, "an older project: the selected amp");
    clean = true;
    for (size_t i = 0; i < q.getAmps().size(); ++i)
        clean = clean && near (q.readSettings (i).drive, q.getAmps()[i].startDrive); // an amp it never knew is as if just chosen
    check (clean, "and every amp clean, since it knows no Drive");
    bool plain = q.readSettings (jc).chorus.mode == lvas::ChorusMode::off;
    for (size_t i = 0; i < q.getAmps().size(); ++i)
        plain = plain && near (q.readSettings (i).reverb.level, q.getAmps()[i].startReverb) && near (q.readSettings (i).tremolo.depth, q.getAmps()[i].startTremolo);
    check (plain, "and no chorus, reverb or tremolo");
    check (near (t.playingDb, lvas::typicalPlayingDb), "and the typical playing level");
    check (near (get (q, "treble"), 6.0) && near (get (q, "mid"), 1.0) && near (get (q, "sensitivity"), 3.0) && q.isShowingEq(), "and its controls");
    check (near (q.readSettings (ac30).tone[0], 0.7) && near (q.readSettings (ac30).tone[2], 0.4) && near (q.readSettings (gk).tone[2], 0.8), "and the other amps");

    std::cout << "The window\n";
    {
        const std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        juce::MemoryBlock before, after;
        p.getStateInformation (before);
        for (size_t i = 0; i < p.getAmps().size(); ++i)
            choose (i);
        choose (gk);
        p.getStateInformation (after);
        check (before == after, "going through every amp with it open changes nothing");

        // A control of the selected amp's, wherever it is in the window.
        std::function<juce::Component* (juce::Component&, const juce::String&)> find = [&find] (juce::Component& in, const juce::String& title) -> juce::Component*
        {
            if (in.getTitle() == title)
                return &in;
            for (auto* c : in.getChildren())
                if (c->isVisible())
                    if (auto* found = find (*c, title))
                        return found;
            return nullptr;
        };
        choose (jc);
        const auto* speed = find (*editor, "Speed");
        bool right = speed != nullptr;
        for (int mode = 0; mode < 4 && right; ++mode)
        {
            set (p, "chorusMode", (float) mode);
            runMessages();
            right = speed->isEnabled() == (mode == (int) lvas::ChorusMode::vibrato || mode == (int) lvas::ChorusMode::manual);
        }
        check (right, "the JC-40's Speed and Depth are dimmed when they do nothing");
        choose (ampIndex (p, "deluxereverb"));
        for (float channel : { 0.0f, 1.0f })
        {
            set (p, "channel", channel);
            runMessages();
            for (const char* title : { "Reverb", "Tremolo Speed", "Tremolo Intensity" })
                if (const auto* c = find (*editor, title); c == nullptr || c->isEnabled() != (channel < 0.5f))
                    right = false;
            if (const auto* c = find (*editor, "Reverb Width"); c == nullptr || c->isEnabled())
                right = false; // there's only one output here
        }
        set (p, "channel", 0.0f);
        check (right, "so are the Deluxe Reverb's on its Normal channel, and Mono or Stereo without two outputs");
        choose (gk);

        juce::ComboBox* menu = nullptr;
        for (auto* c : editor->getChildren())
            if (c->getTitle() == "Amp")
                menu = dynamic_cast<juce::ComboBox*> (c);
        check (menu != nullptr && menu->getNumItems() == (int) p.getAmps().size(), "the Amp menu has every amp");
        if (menu != nullptr)
        {
            bool picks = true, follows = true, grouped = true;
            juce::StringArray makers;
            size_t lastReal = 0, firstMadeUp = 1000, listed = 0;
            for (int i = 0; i < menu->getNumItems(); ++i)
            {
                menu->setSelectedItemIndex (i, juce::sendNotificationSync);
                runMessages();
                picks = picks && p.getAmps()[(size_t) p.getSelectedAmp()].name == menu->getItemText (i);
                const auto& group = p.getAmps()[(size_t) p.getSelectedAmp()].group;
                if (group.isEmpty())
                    lastReal = (size_t) i;
                else
                    firstMadeUp = std::min (firstMadeUp, (size_t) i);
                ++listed;
                const auto maker = group.isNotEmpty() ? group : menu->getItemText (i).upToFirstOccurrenceOf (" ", false, false);
                grouped = grouped && (! makers.contains (maker) || makers[makers.size() - 1] == maker);
                makers.addIfNotAlreadyThere (maker);
            }
            for (size_t i = 0; i < p.getAmps().size(); ++i)
            {
                choose (i);
                follows = follows && menu->getText() == p.getAmps()[i].name;
            }
            check (picks, "each item selects the amp it names");
            check (follows, "it shows the amp the host selects");
            check (grouped, "and each maker's amps are together");
            bool all = lastReal < firstMadeUp && listed == p.getAmps().size();
            for (size_t i = 0; i < p.getAmps().size(); ++i)
                all = all && p.getAmps()[i].group == (isMadeUp (i) ? "Originals" : "");
            int headings = 0;
            for (juce::PopupMenu::MenuItemIterator it (*menu->getRootMenu()); it.next();)
                if (it.getItem().isSectionHeader)
                {
                    ++headings;
                    all = all && it.getItem().text == "Originals";
                }
            check (all && headings == 1, "with the made-up ones last, under one heading: Originals");
            choose (gk);
        }
    }

    std::cout << (failures == 0 ? "All passed\n" : juce::String (failures) + " failed\n");
    return failures == 0 ? 0 : 1;
}
