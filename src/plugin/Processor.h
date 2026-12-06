#pragma once

#include "engine/Synth.h"
#include "model/Panel.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>

namespace xl
{
// Lowest key of the 37-key keyboard with the octave LEDs dark. Assumed to be C3.
constexpr int kLowestKeyNote = 48;

class Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    Processor();
    ~Processor() override;

    template <typename Action>
    auto withPanel (Action&& action)
    {
        const juce::SpinLock::ScopedLockType lock (panelLock);
        return action (panel);
    }

    juce::MidiKeyboardState keyboard;
    std::atomic<float> pitchWheel { 0.0f }, modWheel { 0.0f };
    std::atomic<bool> beatLit { false };

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "microKORG XL+"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int size) override;

private:
    struct PanelEvent { bool programChange; int number, value; };

    void timerCallback() override;
    void handle (const juce::MidiMessage&);
    void queue (PanelEvent);

    Panel panel;
    juce::SpinLock panelLock;
    Synth synth;
    uint32_t seenChanges = 0;
    float sentPitchWheel = 0, sentModWheel = 0;

    static constexpr int kQueueSize = 256;
    juce::AbstractFifo fifo { kQueueSize };
    std::array<PanelEvent, kQueueSize> events {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
