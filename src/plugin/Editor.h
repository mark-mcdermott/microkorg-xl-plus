#pragma once

#include "Processor.h"
#include "ui/Layout.h"
#include "ui/Lcd.h"

namespace xl
{
// The whole window is the faceplate photo. Everything that moves or lights is
// drawn over it from sprites cut out of the same photo, and the mouse works
// the controls where they sit; there are no other widgets.
class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void modifierKeysChanged (const juce::ModifierKeys&) override;

private:
    enum class Target { None, Knob, Dial, Button, BankLever, OctaveLever, TimbreLever, Wheel, Key };
    struct Hit { Target target = Target::None; int index = 0; };
    struct Snapshot
    {
        std::array<float, Layout::NumKnobs> knobs {};
        std::array<int, Layout::NumDials> dials {};
        int bank = 0;
        std::array<bool, 4> buttons {};
        LcdState lcd;
        LedState leds;
        bool beat = false;
        int lever[2] {};
        uint64_t keys = 0;
        float wheels[2] {};
        juce::String signature() const;
    };

    void timerCallback() override;
    Snapshot capture();
    Hit controlAt (Layout::Point) const;
    Layout::Point toPhoto (juce::Point<float> p) const { return p / scale() + layout.crop.getPosition(); }
    float scale() const { return static_cast<float> (getWidth()) / layout.crop.getWidth(); }
    void holdShift (bool down);
    void playKey (int key, float velocity);
    int noteForKey (int key);
    void paintMarker (juce::Graphics&, Layout::Point centre, float radius, float degrees) const;
    void setWheel (int wheel, float y);
    void paintSprite (juce::Graphics&, const juce::Image&, Layout::Point centre) const;

    Processor& synth;
    Layout layout;
    Lcd lcd;
    juce::Image faceplate, scaledFaceplate, bankB, nubOctave, nubTimbre, ledYellow, ledAmber;
    std::array<juce::Image, 3> ledOctave;

    Hit active;
    float dragStart = 0;
    int dialStart = 0, leverPush[2] {}, heldKey = -1, heldNote = -1;
    bool bankDragged = false;
    std::array<int, 37> typedNotes;
    bool shiftFromKeyboard = false;
    Snapshot shown;
    juce::String shownSignature;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
