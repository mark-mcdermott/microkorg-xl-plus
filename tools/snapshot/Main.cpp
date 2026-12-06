// Offline check: draws the editor to PNG files and renders a few programs to
// WAV, so the look and the sound can be inspected without opening a window.
//
//   xl_snapshot <output directory>

#include "plugin/Editor.h"
#include "plugin/Processor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdio>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 512;

void settle (xl::Processor& processor)
{
    juce::AudioBuffer<float> buffer (2, kBlock);
    juce::MidiBuffer midi;
    processor.processBlock (buffer, midi);
}

void snapshot (xl::Processor& processor, const juce::File& file)
{
    settle (processor);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat().writeImageToStream (image, stream);
}

void render (xl::Processor& processor, const juce::File& file, const std::vector<int>& notes, double seconds)
{
    const int total = static_cast<int> (seconds * kSampleRate);
    juce::AudioBuffer<float> out (2, total), buffer (2, kBlock);
    const int noteOff = static_cast<int> (0.6 * seconds * kSampleRate);
    for (int position = 0; position < total; position += kBlock)
    {
        juce::MidiBuffer midi;
        for (int note : notes)
        {
            if (position == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
            if (noteOff >= position && noteOff < position + kBlock) midi.addEvent (juce::MidiMessage::noteOff (1, note), noteOff - position);
        }
        buffer.clear();
        processor.processBlock (buffer, midi);
        const int count = std::min (kBlock, total - position);
        for (int channel = 0; channel < 2; ++channel) out.copyFrom (channel, position, buffer, channel, 0, count);
    }
    bool finite = true;
    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i < total; ++i) finite &= std::isfinite (out.getSample (channel, i));
    std::printf ("%-28s peak %.3f  rms %.3f  %s\n", file.getFileName().toRawUTF8(), static_cast<double> (out.getMagnitude (0, total)),
                 static_cast<double> (out.getRMSLevel (0, 0, total)), finite ? "ok" : "NOT FINITE");
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    const auto options = juce::AudioFormatWriterOptions().withSampleRate (kSampleRate).withNumChannels (2).withBitsPerSample (16);
    if (auto writer = juce::WavAudioFormat().createWriterFor (stream, options)) writer->writeFromAudioSampleBuffer (out, 0, total);
}
}

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto directory = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshots");
    directory.createDirectory();

    xl::Processor processor;
    processor.prepareToPlay (kSampleRate, kBlock);
    using xl::Panel;

    snapshot (processor, directory.getChildFile ("01_power_on.png"));

    for (int genre = 0; genre < 8; ++genre)
        for (int category = 0; category < 8; category += 3)
        {
            processor.withPanel ([&] (Panel& panel) { panel.setGenre (genre); panel.setCategory (category); return 0; });
            settle (processor);
            const auto name = processor.withPanel ([] (Panel& panel) { return panel.lcd().lower; });
            render (processor, directory.getChildFile (juce::String::formatted ("a%d%d_", genre + 1, category + 1) + juce::String (name).trim() + ".wav"),
                    { 48, 55, 60 }, 3.0);
        }

    processor.withPanel ([] (Panel& panel)
    {
        panel.setBank (1);
        panel.setGenre (3);
        panel.setCategory (5);
        panel.setFunction (xl::F_Filter);
        panel.turnKnob (0, 0.2f);
        panel.turnKnob (0, 0.3f);
        panel.pushOctaveLever (1);
        panel.pushOctaveLever (1);
        panel.pressButton (xl::Button::ArpOn, true);
        panel.pressButton (xl::Button::ArpOn, false);
        return 0;
    });
    snapshot (processor, directory.getChildFile ("02_filter_knob.png"));

    processor.withPanel ([] (Panel& panel)
    {
        panel.setFunction (xl::F_FullEdit);
        panel.turnKnob (0, 0.35f);
        panel.turnKnob (0, 0.4f);
        return 0;
    });
    snapshot (processor, directory.getChildFile ("03_full_edit_page.png"));

    processor.withPanel ([] (Panel& panel)
    {
        panel.turnKnob (1, 0.1f);
        panel.turnKnob (1, 0.2f);
        panel.turnKnob (2, 0.6f);
        panel.turnKnob (2, 0.7f);
        panel.pressButton (xl::Button::Write, true);
        panel.pressButton (xl::Button::Write, false);
        return 0;
    });
    snapshot (processor, directory.getChildFile ("04_write.png"));
    return 0;
}
