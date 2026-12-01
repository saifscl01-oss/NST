#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

namespace nsth
{

NSTHarmonizerProcessor::NSTHarmonizerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", params::createLayout()),
      snapshot (apvts)
{
    const int defaultChords[4][2] = { { 0, 0 }, { 9, 1 }, { 5, 0 }, { 7, 0 } }; // C  Am  F  G
    for (int i = 0; i < kProgressionSlots; ++i)
    {
        progression[(size_t) i].root = defaultChords[i % 4][0];
        progression[(size_t) i].quality = defaultChords[i % 4][1];
        progression[(size_t) i].beats = 4;
    }
    currentPresetName = factoryPresetInfo (currentPreset).name;
}

bool NSTHarmonizerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
    return inOk && outOk;
}

void NSTHarmonizerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    snapshot.read (engineParams);
    engine.setParams (engineParams);
    engine.prepare (sampleRate, samplesPerBlock);
    engine.setParams (engineParams);
    monoBuffer.setSize (1, samplesPerBlock);
    outBuffer.setSize (2, samplesPerBlock);
    reportedLatency = engine.latencySamples();
    setLatencySamples (reportedLatency);
    held.reset();
}

void NSTHarmonizerProcessor::applyProgression (EngineParams& p)
{
    progressionCurrentSlot.store (-1);
    if (! progressionEnabled.load() || p.global.mode != HarmonyMode::Chord)
        return;
    auto* ph = getPlayHead();
    if (ph == nullptr)
        return;
    const auto pos = ph->getPosition();
    if (! pos.hasValue() || ! pos->getPpqPosition().hasValue())
        return;

    const int len = juce::jlimit (1, kProgressionSlots, progressionLength.load());
    double total = 0.0;
    for (int i = 0; i < len; ++i)
        total += juce::jmax (1, progression[(size_t) i].beats.load());

    double beat = std::fmod (*pos->getPpqPosition(), total);
    if (beat < 0.0)
        beat += total;
    int slot = 0;
    for (; slot < len - 1; ++slot)
    {
        const double b = juce::jmax (1, progression[(size_t) slot].beats.load());
        if (beat < b)
            break;
        beat -= b;
    }
    p.global.chordRoot = progression[(size_t) slot].root.load();
    p.global.chordQuality = (ChordQuality) progression[(size_t) slot].quality.load();
    p.global.chordFromMidi = false;
    progressionCurrentSlot.store (slot);
}

void NSTHarmonizerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
            held.set ((size_t) msg.getNoteNumber());
        else if (msg.isNoteOff())
            held.reset ((size_t) msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            held.reset();
    }
    // Safety: release held notes when the transport stops, in case the host
    // only sent "all notes off" as a controller we could not see.
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            const bool playing = pos->getIsPlaying();
            if (wasPlaying && ! playing)
                held.reset();
            wasPlaying = playing;
        }
    }

    for (int w = 0; w < 4; ++w)
    {
        uint32_t bits = 0;
        for (int b = 0; b < 32; ++b)
            if (held.test ((size_t) (w * 32 + b)))
                bits |= 1u << b;
        heldNoteBits[(size_t) w].store (bits);
    }

    snapshot.read (engineParams);
    applyProgression (engineParams);
    engine.setHeldNotes (held);
    engine.setParams (engineParams);
    if (engine.latencySamples() != reportedLatency)
    {
        reportedLatency = engine.latencySamples();
        setLatencySamples (reportedLatency);
    }

    if (monoBuffer.getNumSamples() < n)
    {
        // Host sent a bigger block than promised; grow (rare, not RT-safe but safe).
        monoBuffer.setSize (1, n, false, false, true);
        outBuffer.setSize (2, n, false, false, true);
    }

    auto* mono = monoBuffer.getWritePointer (0);
    if (numIn <= 0)
        juce::FloatVectorOperations::clear (mono, n);
    else
    {
        juce::FloatVectorOperations::copy (mono, buffer.getReadPointer (0), n);
        for (int c = 1; c < numIn; ++c)
            juce::FloatVectorOperations::add (mono, buffer.getReadPointer (c), n);
        if (numIn > 1)
            juce::FloatVectorOperations::multiply (mono, 1.0f / (float) numIn, n);
    }

    auto* l = outBuffer.getWritePointer (0);
    auto* r = outBuffer.getWritePointer (1);
    engine.process (mono, l, r, n);

    if (numOut >= 2)
    {
        buffer.copyFrom (0, 0, l, n);
        buffer.copyFrom (1, 0, r, n);
        for (int c = 2; c < buffer.getNumChannels(); ++c)
            buffer.clear (c, 0, n);
    }
    else if (numOut == 1)
    {
        buffer.copyFrom (0, 0, l, n, 0.5f);
        buffer.addFrom (0, 0, r, n, 0.5f);
    }
}

// ------------------------------------------------------------------ presets

int NSTHarmonizerProcessor::getNumPrograms()
{
    return numFactoryPresets();
}

const juce::String NSTHarmonizerProcessor::getProgramName (int index)
{
    return factoryPresetInfo (index).name;
}

void NSTHarmonizerProcessor::loadFactoryPreset (int index)
{
    if (index < 0 || index >= numFactoryPresets())
        return;
    EngineParams p;
    snapshot.read (p); // keep key, scale, chord and quality
    applyFactoryPreset (index, p);
    params::writeToState (apvts, p);
    currentPreset = index;
    currentPresetName = factoryPresetInfo (index).name;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

juce::File NSTHarmonizerProcessor::userPresetFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("NSTHarmonizer").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

bool NSTHarmonizerProcessor::saveUserPreset (const juce::File& file)
{
    juce::ValueTree root ("NSTHarmonizerPreset");
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (progressionToTree(), nullptr);
    if (auto xml = root.createXml())
    {
        if (xml->writeTo (file))
        {
            currentPreset = -1;
            currentPresetName = file.getFileNameWithoutExtension();
            return true;
        }
    }
    return false;
}

bool NSTHarmonizerProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr)
        return false;
    auto root = juce::ValueTree::fromXml (*xml);
    auto state = root.getChildWithName (apvts.state.getType());
    if (! state.isValid())
        return false;
    apvts.replaceState (state);
    progressionFromTree (root.getChildWithName ("Progression"));
    currentPreset = -1;
    currentPresetName = file.getFileNameWithoutExtension();
    return true;
}

// -------------------------------------------------------------------- state

juce::ValueTree NSTHarmonizerProcessor::progressionToTree() const
{
    juce::ValueTree t ("Progression");
    t.setProperty ("enabled", progressionEnabled.load(), nullptr);
    t.setProperty ("length", progressionLength.load(), nullptr);
    for (int i = 0; i < kProgressionSlots; ++i)
    {
        juce::ValueTree s ("Slot");
        s.setProperty ("root", progression[(size_t) i].root.load(), nullptr);
        s.setProperty ("quality", progression[(size_t) i].quality.load(), nullptr);
        s.setProperty ("beats", progression[(size_t) i].beats.load(), nullptr);
        t.appendChild (s, nullptr);
    }
    return t;
}

void NSTHarmonizerProcessor::progressionFromTree (const juce::ValueTree& t)
{
    if (! t.isValid())
        return;
    progressionEnabled = (bool) t.getProperty ("enabled", false);
    progressionLength = juce::jlimit (1, kProgressionSlots, (int) t.getProperty ("length", 4));
    for (int i = 0; i < kProgressionSlots && i < t.getNumChildren(); ++i)
    {
        const auto s = t.getChild (i);
        progression[(size_t) i].root = juce::jlimit (0, 11, (int) s.getProperty ("root", 0));
        progression[(size_t) i].quality = juce::jlimit (0, (int) ChordQuality::NumQualities - 1, (int) s.getProperty ("quality", 0));
        progression[(size_t) i].beats = juce::jlimit (1, 32, (int) s.getProperty ("beats", 4));
    }
}

void NSTHarmonizerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree root ("NSTHarmonizerState");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("preset", currentPreset, nullptr);
    root.setProperty ("presetName", currentPresetName, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (progressionToTree(), nullptr);
    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void NSTHarmonizerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;
    auto root = juce::ValueTree::fromXml (*xml);
    auto state = root.getChildWithName (apvts.state.getType());
    if (state.isValid())
        apvts.replaceState (state);
    progressionFromTree (root.getChildWithName ("Progression"));
    currentPreset = (int) root.getProperty ("preset", -1);
    currentPresetName = root.getProperty ("presetName", "").toString();
}

juce::AudioProcessorEditor* NSTHarmonizerProcessor::createEditor()
{
    return new NSTHarmonizerEditor (*this);
}

} // namespace nsth

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new nsth::NSTHarmonizerProcessor();
}
