#include "Layout.h"

#include <BinaryData.h>

namespace xl
{
namespace
{
constexpr int kWhiteSemitones[] = { 0, 2, 4, 5, 7, 9, 11 };
constexpr int kBlackSemitones[] = { 1, 3, 6, 8, 10 };

float number (const juce::var& v) { return static_cast<float> (static_cast<double> (v)); }
Layout::Point point (const juce::var& v) { return { number (v[0]), number (v[1]) }; }
Layout::Rect rect (const juce::var& v) { return Layout::Rect::leftTopRightBottom (number (v[0]), number (v[1]), number (v[2]), number (v[3])); }

int whiteSemitone (int index) { return 12 * (index / 7) + kWhiteSemitones[index % 7]; }
int blackSemitone (int index) { return 12 * (index / 5) + kBlackSemitones[index % 5]; }

std::vector<juce::Range<float>> ranges (const juce::var& v)
{
    std::vector<juce::Range<float>> out;
    for (const auto& item : *v.getArray()) out.emplace_back (number (item[0]), number (item[1]));
    return out;
}
}

Layout Layout::load()
{
    const auto json = juce::JSON::parse (juce::String::fromUTF8 (XlAssets::layout_json, XlAssets::layout_jsonSize));
    jassert (json.isObject());
    Layout layout;
    layout.crop = rect (json["crop"]);

    static constexpr const char* knobNames[] = { "volume", "tempo", "knob1", "knob2", "knob3" };
    for (size_t i = 0; i < NumKnobs; ++i)
    {
        const auto knob = json["knobs"][knobNames[i]];
        layout.knobs[i] = { point (knob["centre"]), number (knob["tickRadius"]) };
    }
    layout.knobSweepDegrees = number (json["knobSweepDegrees"]);
    layout.knobHitRadius = number (json["knobHitRadius"]);
    layout.knobMarkerRadius = number (json["knobMarkerRadius"]);

    static constexpr const char* dialNames[] = { "function", "genre", "category" };
    for (size_t i = 0; i < NumDials; ++i)
    {
        const auto dial = json["dials"][dialNames[i]];
        layout.dials[i] = { point (dial["centre"]), number (dial["tickRadius"]), number (dial["firstAngle"]),
                            number (dial["stepAngle"]), number (dial["hitRadius"]), static_cast<int> (dial["positions"]),
                            dial.hasProperty ("markerRadius") ? number (dial["markerRadius"]) : 0.0f };
    }

    static constexpr const char* ledNames[] = { "tempo", "octaveDown", "octaveUp", "arpOn", "vocoder", "write", "exitShift", "originalValue", "timbre1", "timbre2" };
    for (size_t i = 0; i < NumLeds; ++i) layout.leds[i] = point (json["leds"][ledNames[i]]["centre"]);

    static constexpr const char* buttonNames[] = { "arpOn", "vocoder", "write", "exitShift" };
    for (size_t i = 0; i < 4; ++i) layout.buttons[i] = rect (json["buttons"][buttonNames[i]]);

    layout.bankLever = rect (json["bankLever"]["rect"]);
    auto lever = [&json] (const char* name)
    {
        const auto v = json[name];
        return Lever { rect (v["slot"]), point (v["nub"]), number (v["travel"]) };
    };
    layout.octaveLever = lever ("octaveLever");
    layout.timbreLever = lever ("timbreLever");

    const auto lcd = json["lcd"];
    layout.glass = rect (lcd["glass"]);
    static constexpr const char* rowNames[] = { "upperRow", "lowerRow" };
    for (size_t i = 0; i < 2; ++i)
    {
        const auto row = lcd[rowNames[i]];
        layout.rows[i] = { number (row["x"]), number (row["y"]), number (row["pitch"]), number (row["width"]), number (row["height"]) };
    }
    layout.slant = number (lcd["slant"]);
    static constexpr const char* markNames[] = { "edit", "global", "arrowLeft", "arrowRight", "cursorRow" };
    for (size_t i = 0; i < NumMarks; ++i) layout.marks[i] = rect (lcd["marks"][markNames[i]]);

    layout.wheels = { rect (json["wheels"]["pitch"]["rect"]), rect (json["wheels"]["mod"]["rect"]) };
    const auto keys = json["keys"];
    layout.whiteTop = number (keys["whiteTop"]);
    layout.whiteBottom = number (keys["whiteBottom"]);
    layout.blackTop = number (keys["blackTop"]);
    layout.blackBottom = number (keys["blackBottom"]);
    layout.whiteKeys = ranges (keys["white"]);
    layout.blackKeys = ranges (keys["black"]);
    return layout;
}

int Layout::keyAt (Point p) const
{
    if (p.y >= blackTop && p.y <= blackBottom)
        for (size_t i = 0; i < blackKeys.size(); ++i)
            if (blackKeys[i].contains (p.x)) return blackSemitone (static_cast<int> (i));
    if (p.y >= whiteTop && p.y <= whiteBottom)
        for (size_t i = 0; i < whiteKeys.size(); ++i)
            if (whiteKeys[i].contains (p.x)) return whiteSemitone (static_cast<int> (i));
    return -1;
}

juce::RectangleList<float> Layout::keyShape (int key) const
{
    juce::RectangleList<float> shape;
    for (size_t i = 0; i < blackKeys.size(); ++i)
        if (blackSemitone (static_cast<int> (i)) == key)
        {
            shape.add (Rect::leftTopRightBottom (blackKeys[i].getStart(), blackTop, blackKeys[i].getEnd(), blackBottom));
            return shape;
        }
    for (size_t i = 0; i < whiteKeys.size(); ++i)
        if (whiteSemitone (static_cast<int> (i)) == key)
        {
            shape.add (Rect::leftTopRightBottom (whiteKeys[i].getStart(), whiteTop, whiteKeys[i].getEnd(), whiteBottom));
            for (const auto& black : blackKeys)
                shape.subtract (Rect::leftTopRightBottom (black.getStart() - 3.0f, blackTop, black.getEnd() + 3.0f, blackBottom + 4.0f));
        }
    return shape;
}
}
