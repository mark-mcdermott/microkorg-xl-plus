#include "Editor.h"

#include <BinaryData.h>

namespace xl
{
namespace
{
constexpr int kDefaultWidth = 1360;
constexpr float kKnobDragPixels = 180.0f, kDialDragPixels = 20.0f;
constexpr float kWheelTravel = 26.0f;

juce::Image sprite (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }
}

juce::String Editor::Snapshot::signature() const
{
    juce::String s;
    for (float k : knobs) s << juce::roundToInt (k * 2000.0f) << ',';
    for (int d : dials) s << d << ',';
    for (bool b : buttons) s << (b ? 1 : 0);
    s << bank << '|' << lcd.upper << '|' << lcd.lower << '|' << static_cast<int> (lcd.cursor)
      << (lcd.edit ? 'e' : '-') << (lcd.global ? 'g' : '-') << (lcd.arrowLeft ? '<' : '-') << (lcd.arrowRight ? '>' : '-')
      << (leds.arpOn ? 1 : 0) << (leds.vocoder ? 1 : 0) << (leds.write ? 1 : 0) << (leds.exitShift ? 1 : 0)
      << (leds.originalValue ? 1 : 0) << (leds.timbre1 ? 1 : 0) << (leds.timbre2 ? 1 : 0) << leds.octaveDown << leds.octaveUp
      << (beat ? 1 : 0) << lever[0] << lever[1] << '|' << key << '|'
      << juce::roundToInt (wheels[0] * 100.0f) << ',' << juce::roundToInt (wheels[1] * 100.0f);
    return s;
}

Editor::Editor (Processor& p) : AudioProcessorEditor (p), synth (p), layout (Layout::load()), lcd (layout)
{
    using namespace XlAssets;
    faceplate = sprite (faceplate_png, faceplate_pngSize);
    tick = sprite (tick_png, tick_pngSize);
    bankB = sprite (bank_b_png, bank_b_pngSize);
    nubOctave = sprite (nub_octave_png, nub_octave_pngSize);
    nubTimbre = sprite (nub_timbre_png, nub_timbre_pngSize);
    ledYellow = sprite (led_yellow_png, led_yellow_pngSize);
    ledAmber = sprite (led_amber_png, led_amber_pngSize);
    ledOctave = { sprite (led_octave_green_png, led_octave_green_pngSize), sprite (led_octave_orange_png, led_octave_orange_pngSize),
                  sprite (led_octave_red_png, led_octave_red_pngSize) };

    setOpaque (true);
    setWantsKeyboardFocus (true);
    const double aspect = static_cast<double> (layout.width) / static_cast<double> (layout.height);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (aspect);
    setResizeLimits (800, juce::roundToInt (800 / aspect), 3402, 1432);
    setSize (kDefaultWidth, juce::roundToInt (kDefaultWidth / aspect));
    shown = capture();
    shownSignature = shown.signature();
    startTimerHz (30);
}

Editor::~Editor()
{
    stopTimer();
    if (heldNote >= 0) synth.keyboard.noteOff (1, heldNote, 0.0f);
    if (shiftFromKeyboard) synth.withPanel ([] (Panel& panel) { panel.pressButton (Button::ExitShift, false); return 0; });
}

Editor::Snapshot Editor::capture()
{
    Snapshot s;
    synth.withPanel ([&] (Panel& panel)
    {
        s.knobs = { panel.volumeKnob(), panel.tempoKnob(), panel.knobPosition (0), panel.knobPosition (1), panel.knobPosition (2) };
        s.dials = { panel.functionPosition(), panel.genrePosition(), panel.categoryPosition() };
        s.bank = panel.bankPosition();
        for (size_t i = 0; i < 4; ++i) s.buttons[i] = panel.buttonDown (static_cast<Button> (i));
        s.lcd = panel.lcd();
        s.leds = panel.leds();
        return 0;
    });
    s.beat = synth.beatLit.load();
    s.lever[0] = leverPush[0];
    s.lever[1] = leverPush[1];
    s.key = heldKey;
    s.wheels[0] = synth.pitchWheel.load();
    s.wheels[1] = synth.modWheel.load();
    return s;
}

void Editor::timerCallback()
{
    auto next = capture();
    auto signature = next.signature();
    if (signature == shownSignature) return;
    shown = std::move (next);
    shownSignature = std::move (signature);
    repaint();
}

void Editor::paintTick (juce::Graphics& g, Layout::Point centre, float radius, float degrees) const
{
    const auto half = static_cast<float> (tick.getWidth()) * 0.5f;
    g.drawImageTransformed (tick, juce::AffineTransform::translation (centre.x - half, centre.y - radius - half)
                                      .rotated (juce::degreesToRadians (degrees), centre.x, centre.y));
}

void Editor::paintSprite (juce::Graphics& g, const juce::Image& image, Layout::Point centre) const
{
    g.drawImageTransformed (image, juce::AffineTransform::translation (centre.x - static_cast<float> (image.getWidth()) * 0.5f,
                                                                       centre.y - static_cast<float> (image.getHeight()) * 0.5f));
}

void Editor::paint (juce::Graphics& g)
{
    const float pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int targetWidth = juce::roundToInt (static_cast<float> (getWidth()) * pixels);
    const int targetHeight = juce::roundToInt (static_cast<float> (getHeight()) * pixels);
    if (scaledFaceplate.getWidth() != targetWidth || scaledFaceplate.getHeight() != targetHeight)
        scaledFaceplate = faceplate.rescaled (targetWidth, targetHeight, juce::Graphics::highResamplingQuality);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (scaledFaceplate, getLocalBounds().toFloat());

    g.addTransform (juce::AffineTransform::scale (scale()));
    const auto& s = shown;

    for (int i = 0; i < 2; ++i)
    {
        const float travel = (i == 0 ? -s.wheels[0] : 0.5f - s.wheels[1]) * kWheelTravel;
        if (std::abs (travel) < 0.5f) continue;
        const juce::Graphics::ScopedSaveState save (g);
        const auto area = layout.wheels[static_cast<size_t> (i)];
        g.reduceClipRegion (area.toNearestIntEdges());
        const auto source = area.toNearestIntEdges();
        g.drawImage (faceplate.getClippedImage (source), area.translated (0.0f, travel));
        g.drawImage (faceplate.getClippedImage (source), area.translated (0.0f, travel + (travel > 0 ? -area.getHeight() : area.getHeight())));
    }

    if (s.key >= 0)
    {
        const bool black = layout.keyShape (s.key).getBounds().getBottom() < layout.whiteBottom - 1.0f;
        g.setColour (black ? juce::Colours::white.withAlpha (0.10f) : juce::Colours::black.withAlpha (0.16f));
        g.fillRectList (layout.keyShape (s.key));
    }

    if (s.bank == 1) g.drawImageAt (bankB, juce::roundToInt (layout.bankLever.getX()), juce::roundToInt (layout.bankLever.getY()));
    paintSprite (g, nubOctave, layout.octaveLever.nub.translated (static_cast<float> (s.lever[0]) * layout.octaveLever.travel, 0.0f));
    paintSprite (g, nubTimbre, layout.timbreLever.nub.translated (static_cast<float> (s.lever[1]) * layout.timbreLever.travel, 0.0f));

    for (size_t i = 0; i < Layout::NumKnobs; ++i)
        paintTick (g, layout.knobs[i].centre, layout.knobs[i].tickRadius, (s.knobs[i] - 0.5f) * layout.knobSweepDegrees);
    for (size_t i = 0; i < Layout::NumDials; ++i)
    {
        const auto& dial = layout.dials[i];
        paintTick (g, dial.centre, dial.tickRadius, dial.firstAngle + dial.stepAngle * static_cast<float> (s.dials[i]));
    }

    for (size_t i = 0; i < 4; ++i)
        if (s.buttons[i])
        {
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.fillRoundedRectangle (layout.buttons[i], 5.0f);
        }

    const bool lit[Layout::NumLeds] = { s.beat, false, false, s.leds.arpOn, s.leds.vocoder, s.leds.write, s.leds.exitShift,
                                        s.leds.originalValue, s.leds.timbre1, s.leds.timbre2 };
    for (size_t i = 0; i < Layout::NumLeds; ++i)
        if (lit[i]) paintSprite (g, i >= Layout::OriginalValueLed ? ledAmber : ledYellow, layout.leds[i]);
    if (s.leds.octaveDown > 0) paintSprite (g, ledOctave[static_cast<size_t> (s.leds.octaveDown - 1)], layout.leds[Layout::OctaveDownLed]);
    if (s.leds.octaveUp > 0) paintSprite (g, ledOctave[static_cast<size_t> (s.leds.octaveUp - 1)], layout.leds[Layout::OctaveUpLed]);

    lcd.paint (g, s.lcd);
}

Editor::Hit Editor::controlAt (Layout::Point p) const
{
    for (size_t i = 0; i < Layout::NumKnobs; ++i)
        if (p.getDistanceFrom (layout.knobs[i].centre) <= layout.knobHitRadius) return { Target::Knob, static_cast<int> (i) };
    for (size_t i = 0; i < Layout::NumDials; ++i)
        if (p.getDistanceFrom (layout.dials[i].centre) <= layout.dials[i].hitRadius) return { Target::Dial, static_cast<int> (i) };
    for (size_t i = 0; i < 4; ++i)
        if (layout.buttons[i].expanded (4.0f).contains (p)) return { Target::Button, static_cast<int> (i) };
    if (layout.bankLever.expanded (10.0f).contains (p)) return { Target::BankLever, 0 };
    if (layout.octaveLever.slot.expanded (8.0f).contains (p)) return { Target::OctaveLever, 0 };
    if (layout.timbreLever.slot.expanded (8.0f).contains (p)) return { Target::TimbreLever, 1 };
    for (size_t i = 0; i < 2; ++i)
        if (layout.wheels[i].expanded (10.0f, 0.0f).contains (p)) return { Target::Wheel, static_cast<int> (i) };
    if (layout.keyAt (p) >= 0) return { Target::Key, 0 };
    return {};
}

// The mouse can only hold one thing down, so the computer's Shift key stands
// in for a finger kept on EXIT/SHIFT.
void Editor::holdShift (bool down)
{
    if (down == shiftFromKeyboard) return;
    shiftFromKeyboard = down;
    synth.withPanel ([down] (Panel& panel) { panel.pressButton (Button::ExitShift, down); return 0; });
}

void Editor::modifierKeysChanged (const juce::ModifierKeys& mods) { holdShift (mods.isShiftDown()); }

void Editor::playKey (int key, float velocity)
{
    if (key == heldKey) return;
    if (heldNote >= 0) synth.keyboard.noteOff (1, heldNote, 0.0f);
    heldKey = key;
    heldNote = -1;
    if (key < 0) return;
    const int octave = synth.withPanel ([] (Panel& panel) { return panel.octaveShift(); });
    heldNote = juce::jlimit (0, 127, kLowestKeyNote + key + 12 * octave);
    synth.keyboard.noteOn (1, heldNote, velocity);
}

void Editor::setWheel (int wheel, float y)
{
    const auto area = layout.wheels[static_cast<size_t> (wheel)];
    const float position = juce::jlimit (0.0f, 1.0f, (area.getBottom() - y) / area.getHeight());
    if (wheel == 0) synth.pitchWheel.store (position * 2.0f - 1.0f);
    else synth.modWheel.store (position);
}

void Editor::mouseDown (const juce::MouseEvent& e)
{
    holdShift (e.mods.isShiftDown());
    const auto p = toPhoto (e.position);
    active = controlAt (p);
    switch (active.target)
    {
        case Target::Knob: dragStart = shown.knobs[static_cast<size_t> (active.index)]; break;
        case Target::Dial: dialStart = shown.dials[static_cast<size_t> (active.index)]; break;
        case Target::Button:
            synth.withPanel ([this] (Panel& panel) { panel.pressButton (static_cast<Button> (active.index), true); return 0; });
            break;
        case Target::BankLever:
            synth.withPanel ([&] (Panel& panel) { panel.setBank (p.y > layout.bankLever.getCentreY() ? 1 : 0); return 0; });
            break;
        case Target::OctaveLever:
        case Target::TimbreLever:
        {
            const bool octave = active.target == Target::OctaveLever;
            const int direction = p.x < (octave ? layout.octaveLever : layout.timbreLever).nub.x ? -1 : 1;
            leverPush[active.index] = direction;
            synth.withPanel ([=] (Panel& panel)
            {
                if (octave) panel.pushOctaveLever (direction);
                else panel.pushTimbreLever (direction);
                return 0;
            });
            break;
        }
        case Target::Wheel: setWheel (active.index, p.y); break;
        case Target::Key: mouseDrag (e); break;
        case Target::None: break;
    }
    timerCallback();
}

void Editor::mouseDrag (const juce::MouseEvent& e)
{
    const auto p = toPhoto (e.position);
    const auto dragged = static_cast<float> (-e.getDistanceFromDragStartY());
    switch (active.target)
    {
        case Target::Knob:
        {
            const float position = juce::jlimit (0.0f, 1.0f, dragStart + dragged / kKnobDragPixels);
            synth.withPanel ([&] (Panel& panel)
            {
                if (active.index == Layout::Volume) panel.setVolumeKnob (position);
                else if (active.index == Layout::Tempo) panel.setTempoKnob (position);
                else panel.turnKnob (active.index - Layout::Knob1, position);
                return 0;
            });
            break;
        }
        case Target::Dial:
        {
            const int last = layout.dials[static_cast<size_t> (active.index)].positions - 1;
            const int position = juce::jlimit (0, last, dialStart + juce::roundToInt (dragged / kDialDragPixels));
            if (position == shown.dials[static_cast<size_t> (active.index)]) break;
            synth.withPanel ([&] (Panel& panel)
            {
                if (active.index == Layout::FunctionDial) panel.setFunction (position);
                else if (active.index == Layout::GenreDial) panel.setGenre (position);
                else panel.setCategory (position);
                return 0;
            });
            break;
        }
        case Target::Wheel: setWheel (active.index, p.y); break;
        case Target::Key:
        {
            // Lower on the key plays harder, since a mouse click has no speed to measure.
            const bool black = p.y <= layout.blackBottom && layout.keyShape (layout.keyAt (p)).getBounds().getBottom() <= layout.blackBottom;
            const float top = black ? layout.blackTop : layout.whiteTop, bottom = black ? layout.blackBottom : layout.whiteBottom;
            playKey (layout.keyAt (p), juce::jlimit (0.3f, 1.0f, 0.3f + 0.7f * (p.y - top) / (bottom - top)));
            break;
        }
        case Target::None: case Target::Button: case Target::BankLever: case Target::OctaveLever: case Target::TimbreLever: break;
    }
    timerCallback();
}

void Editor::mouseUp (const juce::MouseEvent&)
{
    switch (active.target)
    {
        case Target::Button:
            // Letting go of EXIT/SHIFT with the mouse must not drop a Shift key that is still down.
            if (! (active.index == static_cast<int> (Button::ExitShift) && shiftFromKeyboard))
                synth.withPanel ([this] (Panel& panel) { panel.pressButton (static_cast<Button> (active.index), false); return 0; });
            break;
        case Target::OctaveLever:
        case Target::TimbreLever: leverPush[active.index] = 0; break;
        case Target::Wheel:
            if (active.index == 0) synth.pitchWheel.store (0.0f);
            break;
        case Target::Key: playKey (-1, 0.0f); break;
        case Target::None: case Target::Knob: case Target::Dial: case Target::BankLever: break;
    }
    active = {};
    timerCallback();
}
}
