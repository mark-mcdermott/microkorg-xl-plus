#include "Processor.h"

#include "Editor.h"

namespace xl
{
namespace
{
constexpr int kTimerHz = 30;
constexpr int kClockInternal = 1;
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    startTimerHz (kTimerHz);
}

Processor::~Processor() { stopTimer(); }

void Processor::prepareToPlay (double sampleRate, int)
{
    synth.prepare (sampleRate);
    seenChanges = 0;
    keyboard.reset();
}

bool Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void Processor::queue (PanelEvent event)
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) events[static_cast<size_t> (scope.startIndex1)] = event;
}

void Processor::handle (const juce::MidiMessage& message)
{
    const int channel = message.getChannel();
    if (message.isNoteOn()) synth.noteOn (message.getNoteNumber(), message.getFloatVelocity(), channel);
    else if (message.isNoteOff()) synth.noteOff (message.getNoteNumber(), channel);
    else if (message.isPitchWheel()) synth.pitchBend (static_cast<float> (message.getPitchWheelValue() - 8192) / 8192.0f);
    else if (message.isChannelPressure()) synth.channelPressure (static_cast<float> (message.getChannelPressureValue()) / 127.0f);
    else if (message.isAllNotesOff() || message.isAllSoundOff()) synth.allNotesOff();
    else if (message.isController())
    {
        synth.controller (message.getControllerNumber(), message.getControllerValue());
        queue ({ false, message.getControllerNumber(), message.getControllerValue() });
    }
    else if (message.isProgramChange()) queue ({ true, message.getProgramChangeNumber(), 0 });
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    keyboard.processNextMidiBuffer (midi, 0, numSamples, true);

    {
        const juce::SpinLock::ScopedTryLockType lock (panelLock);
        if (lock.isLocked())
        {
            if (panel.changeCount() != seenChanges)
            {
                seenChanges = panel.changeCount();
                synth.setProgram (panel.program(), panel.globals());
            }
            synth.setVolume (panel.volumeKnob());
            double bpm = panel.tempoBpm();
            // CLOCK AUTO follows the host while it plays, standing in for incoming MIDI clock.
            if (panel.globals().v[G::Clock] != kClockInternal)
                if (auto* head = getPlayHead())
                    if (const auto position = head->getPosition(); position && position->getIsPlaying() && position->getBpm())
                        bpm = *position->getBpm();
            synth.setTempo (bpm);
        }
    }

    if (const float wheel = pitchWheel.load(); ! juce::exactlyEqual (wheel, sentPitchWheel)) synth.pitchBend (sentPitchWheel = wheel);
    if (const float wheel = modWheel.load(); ! juce::exactlyEqual (wheel, sentModWheel))
    {
        sentModWheel = wheel;
        synth.controller (1, juce::roundToInt (wheel * 127.0f));
    }

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : left;
    int position = 0;
    for (const auto metadata : midi)
    {
        const int at = juce::jlimit (position, numSamples, metadata.samplePosition);
        if (at > position) synth.render (left + position, right + position, at - position);
        position = at;
        handle (metadata.getMessage());
    }
    if (position < numSamples) synth.render (left + position, right + position, numSamples - position);
    for (int channel = 2; channel < buffer.getNumChannels(); ++channel) buffer.clear (channel, 0, numSamples);
    beatLit.store (synth.beatLit());
}

void Processor::timerCallback()
{
    const juce::SpinLock::ScopedLockType lock (panelLock);
    const auto scope = fifo.read (fifo.getNumReady());
    auto apply = [this] (int start, int count)
    {
        for (int i = start; i < start + count; ++i)
        {
            const auto& event = events[static_cast<size_t> (i)];
            if (event.programChange) panel.receiveProgramChange (event.number);
            else panel.receiveControlChange (event.number, event.value);
        }
    };
    apply (scope.startIndex1, scope.blockSize1);
    apply (scope.startIndex2, scope.blockSize2);
    panel.advance (1.0 / kTimerHz);
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

void Processor::getStateInformation (juce::MemoryBlock& destination)
{
    const auto data = withPanel ([] (Panel& p) { return p.save(); });
    destination.replaceAll (data.data(), data.size());
}

void Processor::setStateInformation (const void* data, int size)
{
    withPanel ([&] (Panel& p) { return p.load (static_cast<const uint8_t*> (data), static_cast<size_t> (size)); });
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new xl::Processor(); }
