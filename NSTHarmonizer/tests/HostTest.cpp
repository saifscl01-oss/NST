// Loads the built VST3 the way a DAW would and exercises it. This is a
// Linux stand-in until auval / pluginval can be run on the Mac.
//
//   nsth_hosttest <path/to/NSTHarmonizer.vst3>
#include <JuceHeader.h>

#include <cmath>
#include <cstdio>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& name, const juce::String& detail = {})
{
    std::printf ("[%s] %-52s %s\n", ok ? "PASS" : "FAIL", name.toRawUTF8(), detail.toRawUTF8());
    if (! ok)
        ++failures;
}

// A crude sung vowel: harmonic series with a falling spectrum and vibrato.
void fillVocal (juce::AudioBuffer<float>& b, double sr, double& phase, float midi)
{
    const double f0 = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        phase += f0 * (1.0 + 0.003 * std::sin (phase * 0.03)) / sr;
        float v = 0.0f;
        for (int h = 1; h <= 20; ++h)
            v += (float) (std::sin (2.0 * juce::MathConstants<double>::pi * phase * h) / (h * 1.3));
        for (int c = 0; c < b.getNumChannels(); ++c)
            b.setSample (c, i, 0.2f * v);
    }
}

struct Stats
{
    bool finite = true;
    float peak = 0.0f;
    double energy = 0.0;
};

Stats run (juce::AudioPluginInstance& p, double sr, int block, double seconds, float midi, juce::MidiBuffer* firstMidi = nullptr)
{
    Stats s;
    const int inCh = p.getTotalNumInputChannels(), outCh = p.getTotalNumOutputChannels();
    juce::AudioBuffer<float> buf (juce::jmax (inCh, outCh), block);
    juce::AudioBuffer<float> in (juce::jmax (1, inCh), block);
    double phase = 0.0;
    const int blocks = (int) (seconds * sr / block);
    for (int i = 0; i < blocks; ++i)
    {
        fillVocal (in, sr, phase, midi);
        buf.clear();
        for (int c = 0; c < inCh; ++c)
            buf.copyFrom (c, 0, in, c, 0, block);
        juce::MidiBuffer midiBuf;
        if (i == 0 && firstMidi != nullptr)
            midiBuf = *firstMidi;
        p.processBlock (buf, midiBuf);
        for (int c = 0; c < outCh; ++c)
            for (int n = 0; n < block; ++n)
            {
                const float v = buf.getSample (c, n);
                s.finite = s.finite && std::isfinite (v);
                s.peak = juce::jmax (s.peak, std::abs (v));
                if (i > blocks / 2)
                    s.energy += (double) v * v;
            }
    }
    return s;
}

juce::AudioProcessorParameter* findParam (juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (100) == name)
            return prm;
    return nullptr;
}

void setParam (juce::AudioPluginInstance& p, const juce::String& name, float normalised)
{
    if (auto* prm = findParam (p, name))
        prm->setValueNotifyingHost (normalised);
    else
        check (false, "parameter exists: " + name);
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf ("usage: nsth_hosttest <NSTHarmonizer.vst3>\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile (types, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    check (types.size() == 1, "VST3 bundle scans to one plugin", juce::String (types.size()) + " found");
    if (types.isEmpty())
        return 1;
    check (types[0]->name == "NSTHarmonizer", "plugin name", types[0]->name);

    juce::String err;
    auto plugin = format.createInstanceFromDescription (*types[0], 48000.0, 512, err);
    check (plugin != nullptr, "instantiates", err);
    if (plugin == nullptr)
        return 1;

    check (plugin->acceptsMidi(), "accepts MIDI (needed for MIDI mode)");
    check (plugin->getParameters().size() >= 100, "exposes automatable parameters", juce::String (plugin->getParameters().size()));
    check (plugin->getNumPrograms() >= 16, "factory presets exposed as programs", juce::String (plugin->getNumPrograms()));

    // Bus layouts Logic uses: mono->stereo and stereo->stereo.
    for (auto inSet : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (inSet);
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check (plugin->setBusesLayout (layout), "accepts " + inSet.getDescription() + " -> stereo");
    }

    // Latency per quality mode.
    auto* quality = findParam (*plugin, "Quality");
    for (auto [norm, label, expectMs] : { std::tuple { 0.0f, "Track", 12.5 }, std::tuple { 1.0f, "Mix", 50.0 } })
    {
        quality->setValueNotifyingHost (norm);
        plugin->prepareToPlay (48000.0, 512);
        juce::MidiBuffer m;
        run (*plugin, 48000.0, 512, 0.05, 57.0f, &m); // latency is updated from the audio thread
        const double ms = 1000.0 * plugin->getLatencySamples() / 48000.0;
        check (std::abs (ms - expectMs) < 0.5, juce::String ("reports latency in ") + label + " mode", juce::String (ms, 1) + " ms");
        plugin->releaseResources();
    }

    // Sample rates x block sizes.
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 32, 333, 1024 })
        {
            plugin->setPlayConfigDetails (1, 2, sr, block);
            plugin->prepareToPlay (sr, block);
            const auto s = run (*plugin, sr, block, 1.5, 57.0f);
            check (s.finite && s.peak > 0.05f && s.peak < 4.0f,
                   "processes " + juce::String ((int) sr) + " Hz / block " + juce::String (block),
                   "peak " + juce::String (s.peak, 2));
            plugin->releaseResources();
        }

    // MIDI mode: harmony appears only while a note is held.
    plugin->prepareToPlay (48000.0, 512);
    plugin->setCurrentProgram (11); // "MIDI Choir"
    setParam (*plugin, "Lead Level", 0.0f);
    {
        juce::MidiBuffer none;
        const auto silent = run (*plugin, 48000.0, 512, 1.0, 57.0f, &none);
        juce::MidiBuffer on;
        on.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100), 0);
        on.addEvent (juce::MidiMessage::noteOn (1, 59, (juce::uint8) 100), 0);
        const auto sung = run (*plugin, 48000.0, 512, 1.0, 57.0f, &on);
        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, 52), 0);
        off.addEvent (juce::MidiMessage::noteOff (1, 59), 0);
        const auto after = run (*plugin, 48000.0, 512, 1.0, 57.0f, &off);
        check (silent.energy < 1e-6 && sung.energy > 1.0 && after.energy < 1e-6, "MIDI mode sings only held notes",
               "energy " + juce::String (silent.energy, 4) + " / " + juce::String (sung.energy, 1) + " / " + juce::String (after.energy, 4));
    }

    // Presets change parameters but keep the key.
    {
        auto* key = findParam (*plugin, "Key");
        key->setValueNotifyingHost (key->getValueForText ("G"));
        plugin->setCurrentProgram (2);
        auto* v1 = findParam (*plugin, "Voice 1 Interval");
        const auto a = v1->getCurrentValueAsText();
        plugin->setCurrentProgram (5);
        const auto b = v1->getCurrentValueAsText();
        check (a != b, "switching presets changes voices", a + " -> " + b);
        check (key->getCurrentValueAsText() == "G", "presets keep the song key", key->getCurrentValueAsText());
    }

    // State round trip.
    {
        setParam (*plugin, "Voice 3 Gender", 0.8f);
        setParam (*plugin, "Scale", 3.0f / 11.0f);
        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        std::vector<float> before;
        for (auto* p : plugin->getParameters())
            before.push_back (p->getValue());

        plugin->setCurrentProgram (0);
        setParam (*plugin, "Voice 3 Gender", 0.1f);
        plugin->setStateInformation (state.getData(), (int) state.getSize());

        int mismatches = 0;
        auto params = plugin->getParameters();
        for (int i = 0; i < params.size(); ++i)
            if (std::abs (params[i]->getValue() - before[(size_t) i]) > 1e-4f)
            {
                ++mismatches;
                std::printf ("    mismatch: %s (%f vs %f)\n", params[i]->getName (64).toRawUTF8(), params[i]->getValue(), before[(size_t) i]);
            }
        check (mismatches == 0, "state save/restore round trip", juce::String (state.getSize()) + " bytes, " + juce::String (mismatches) + " mismatches");
    }

    // Parameter fuzz while processing.
    {
        juce::Random rng (42);
        bool ok = true;
        for (int round = 0; round < 40; ++round)
        {
            for (int k = 0; k < 12; ++k)
            {
                auto* p = plugin->getParameters()[rng.nextInt (plugin->getParameters().size())];
                p->setValueNotifyingHost (rng.nextFloat());
            }
            const auto s = run (*plugin, 48000.0, 256, 0.15, 50.0f + (float) rng.nextInt (24));
            ok = ok && s.finite && s.peak < 8.0f;
        }
        check (ok, "random automation stays finite and bounded");
    }
    plugin->releaseResources();

    // Editor opens and closes cleanly.
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (plugin->createEditorIfNeeded());
        check (ed != nullptr && ed->getWidth() > 600, "editor opens", ed ? juce::String (ed->getWidth()) + "x" + juce::String (ed->getHeight()) : "");
        if (ed)
        {
            plugin->editorBeingDeleted (ed.get());
        }
    }
    plugin.reset();

    std::printf ("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
