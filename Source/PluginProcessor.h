#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <vector>

#include "Forge.h"
#include "PlaybackEngine.h"

// Audio processor: produces MIDI only. All musical data lives in mdf::Project (edited on the message thread);
// the audio thread only sees the flattened copy published through mdf::PlaybackEngine (lock free).
class ForgeProcessor : public juce::AudioProcessor
{
public:
    ForgeProcessor();
    ~ForgeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Melody and Drum Forge"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- message thread API ----
    // Runs 'fn' on the project under the lock, then publishes the result to the audio thread.
    void edit (const std::function<void (mdf::Project&)>& fn, bool undoable);
    mdf::Project snapshot() const;               // copy for reading
    void replaceProject (const mdf::Project& p); // undoable replace (presets)
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;
    double currentBpm() const;                   // last host tempo, or the fallback from settings
    static uint32_t newEntropy();
    juce::String exportToFile (const juce::File& f, int kind); // kind: 0 melody, 1 drums, 2 combined // returns error text, empty on success

    mdf::PlaybackEngine engine;
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<bool> hostHasPosition { false };
    std::atomic<int> revision { 0 }; // increases whenever the project changes (the editor polls it)

private:
    void publishLocked();
    mutable juce::CriticalSection lock;
    mdf::Project project;
    std::vector<mdf::Project> undoStack, redoStack;

    std::vector<mdf::MidiOut> outScratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ForgeProcessor)
};
