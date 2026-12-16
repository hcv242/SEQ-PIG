#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SeqEngine.h"

// SEQ-P: Pigments-style step sequencer / arpeggiator. MIDI in -> MIDI out.
class SeqPigProcessor : public juce::AudioProcessor
{
public:
    SeqPigProcessor();
    ~SeqPigProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SEQ-P"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- shared with the editor (always under patternLock)
    juce::AudioProcessorValueTreeState apvts;
    juce::SpinLock patternLock;
    seqpig::Pattern pattern;
    std::atomic<bool> running { false };
    std::array<std::atomic<int>, seqpig::NL> shownPos {};
    std::atomic<int> patternVersion { 0 };      // bumps when Auto Regen changes the pattern

    // actions from the editor buttons
    void regen()          { const juce::SpinLock::ScopedLockType l (patternLock); pattern.regen(); }
    void undo()           { const juce::SpinLock::ScopedLockType l (patternLock); pattern.undo(); }
    void redo()           { const juce::SpinLock::ScopedLockType l (patternLock); pattern.redo(); }
    void clearPattern()   { const juce::SpinLock::ScopedLockType l (patternLock); pattern.clearPattern(); }

    // MIDI loops: load a .mid into the pattern ("" = ok, else an error message), export what plays as a .mid
    juce::String loadMidiLoop (const juce::File& file);
    bool exportMidiLoop (const juce::File& file, int* stepsWritten = nullptr);
    juce::String midiLoopFileName() const;          // e.g. "Acid 9 SEQ-P.mid"
    std::atomic<double> lastBpm { 120.0 };

    // full state (parameters + pattern) as XML, shared by the host save and the preset files
    std::unique_ptr<juce::XmlElement> makeStateXml (bool withPresetName);
    bool applyStateXml (const juce::XmlElement&);

    // name of the last saved/loaded preset (shown on the Presets button, saved with the set)
    juce::String getPresetName() const        { const juce::ScopedLock l (nameLock); return presetName; }
    void setPresetName (const juce::String& n) { const juce::ScopedLock l (nameLock); presetName = n; }


private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
public:
    static juce::StringArray ccNumberNames();
    static juce::String ccParamId (int c) { return c == 0 ? juce::String ("ccnum") : "ccnum" + juce::String (c + 1); }
private:
    juce::CriticalSection nameLock;
    juce::String presetName;
    void readParams();
    seqpig::Scheduler scheduler { pattern };
    std::vector<seqpig::MidiIn> midiIn;
    std::vector<seqpig::MidiOut> midiOut;
    juce::MidiBuffer passThrough;   // non-note MIDI passes straight through
    int outChannel = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeqPigProcessor)
};
