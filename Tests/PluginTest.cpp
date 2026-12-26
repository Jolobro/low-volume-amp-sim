// Checks the plugin's parameters: one shared set that follows the selected amp, while
// every amp keeps its own settings. Prints them, then runs the checks.
//
// PluginTest images DIR [AMP ...] draws the window for each amp instead, with the grille and with the EQ curve, as in Design/.
#include "../Source/PluginProcessor.h"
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

static int drawImages (const juce::File& folder, const juce::StringArray& amps)
{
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

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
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
                    && now.lowCutSlope == recorded.lowCutSlope && now.highCutSlope == recorded.highCutSlope && juce::exactlyEqual (now.volume, 1.0) && juce::exactlyEqual (now.drive, 0.0);
        for (size_t k = 0; k < lvas::numToneKnobs; ++k)
            if (k < lvas::toneKnobCount (p.getAmps()[i].toneCircuit))
                same = same && near (now.tone[k], recorded.tone[k]);
        check (same, p.getAmps()[i].name + " starts as recorded");
    }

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
    check (p.getState().getParameter ("speaker")->getAllValueStrings().size() == (int) p.getAmps()[twin].speakers.size(), "no speaker is listed twice");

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
    bool clean = true;
    for (size_t i = 0; i < q.getAmps().size(); ++i)
        clean = clean && juce::exactlyEqual (q.readSettings (i).drive, 0.0);
    check (clean, "and every amp clean, since it knows no Drive");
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
    }

    std::cout << (failures == 0 ? "All passed\n" : juce::String (failures) + " failed\n");
    return failures == 0 ? 0 : 1;
}
