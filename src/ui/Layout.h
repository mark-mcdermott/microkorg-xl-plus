#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <vector>

namespace xl
{
// Where every control sits on the faceplate photo, in the photo's own pixels.
// Read from assets/layout.json, which the retouching tool shares.
struct Layout
{
    using Point = juce::Point<float>;
    using Rect = juce::Rectangle<float>;

    enum Knob { Volume, Tempo, Knob1, Knob2, Knob3, NumKnobs };
    enum Dial { FunctionDial, GenreDial, CategoryDial, NumDials };
    enum Led { TempoLed, OctaveDownLed, OctaveUpLed, ArpOnLed, VocoderLed, WriteLed, ExitShiftLed, OriginalValueLed, Timbre1Led, Timbre2Led, NumLeds };
    enum Mark { EditMark, GlobalMark, ArrowLeftMark, ArrowRightMark, CursorRow, NumMarks };

    struct KnobSpot { Point centre; float tickRadius = 0; };
    struct DialSpot { Point centre; float tickRadius = 0, firstAngle = 0, stepAngle = 0, hitRadius = 0; int positions = 0; float markerRadius = 0; };
    struct Lever { Rect slot; Point nub; float travel = 0; };
    struct Row { float x = 0, y = 0, pitch = 0, width = 0, height = 0; };

    Rect crop;   // the part of the photo the window shows
    std::array<KnobSpot, NumKnobs> knobs;
    float knobSweepDegrees = 300, knobHitRadius = 0, knobMarkerRadius = 0;
    std::array<DialSpot, NumDials> dials;
    std::array<Point, NumLeds> leds;
    std::array<Rect, 4> buttons;
    Rect bankLever;
    Lever octaveLever, timbreLever;
    Rect glass;
    std::array<Row, 2> rows;
    float slant = 0;
    std::array<Rect, NumMarks> marks;
    std::array<Rect, 2> wheels;
    float whiteTop = 0, whiteBottom = 0, blackTop = 0, blackBottom = 0;
    std::vector<juce::Range<float>> whiteKeys, blackKeys;

    static Layout load();

    int numKeys() const { return static_cast<int> (whiteKeys.size() + blackKeys.size()); }
    int keyAt (Point) const;             // semitones above the lowest key, or -1
    juce::RectangleList<float> keyShape (int key) const;
};
}
