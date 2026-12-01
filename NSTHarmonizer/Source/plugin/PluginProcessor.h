#pragma once

#include <JuceHeader.h>

#include "HarmonizerEngine.h"
#include "Parameters.h"

namespace nsth
{

// One slot of the chord progression that follows the host transport.
struct ProgressionSlot
{
    std::atomic<int> root { 0 };
    std::atomic<int> quality { 0 };
    std::atomic<int> beats { 4 };
};

class NSTHarmonizerProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kProgressionSlots = 8;

    NSTHarmonizerProcessor();
    ~NSTHarmonizerProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NSTHarmonizer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    // Host program list = factory presets.
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override { loadFactoryPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Presets (message thread).
    void loadFactoryPreset (int index);
    bool saveUserPreset (const juce::File& file);
    bool loadUserPreset (const juce::File& file);
    static juce::File userPresetFolder();
    int getCurrentPresetIndex() const { return currentPreset; }
    juce::String getCurrentPresetName() const { return currentPresetName; }

    juce::AudioProcessorValueTreeState& getState() { return apvts; }
    const HarmonizerEngine::Status& getEngineStatus() const { return engine.status(); }

    // Chord progression (follows the host's bar/beat position in Chord mode).
    std::atomic<bool> progressionEnabled { false };
    std::atomic<int> progressionLength { 4 };
    std::array<ProgressionSlot, kProgressionSlots> progression;
    std::atomic<int> progressionCurrentSlot { -1 }; // for the UI

    // Held MIDI notes, published for the UI.
    std::array<std::atomic<uint32_t>, 4> heldNoteBits {};

private:
    juce::ValueTree progressionToTree() const;
    void progressionFromTree (const juce::ValueTree&);
    void applyProgression (EngineParams& p);

    juce::AudioProcessorValueTreeState apvts;
    params::Snapshot snapshot;
    HarmonizerEngine engine;
    EngineParams engineParams;
    std::bitset<128> held;
    juce::AudioBuffer<float> monoBuffer, outBuffer;
    int reportedLatency = -1;
    bool wasPlaying = false;

    int currentPreset = 2;
    juce::String currentPresetName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NSTHarmonizerProcessor)
};

} // namespace nsth
