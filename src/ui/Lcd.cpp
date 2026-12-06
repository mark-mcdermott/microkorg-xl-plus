#include "Lcd.h"

#include <BinaryData.h>

namespace xl
{
namespace
{
constexpr int kCells = 8;
constexpr uint16_t kAllSegments = 0x3fff;
constexpr float kLitAlpha = 0.94f, kGhostAlpha = 0.10f;

// Segments by letter: a top, b upper right, c lower right, d bottom, e lower
// left, f upper left, g and h the two halves of the middle bar, i j k the
// upper diagonals and vertical (left to right), l m n the lower ones.
struct Glyph { char character; const char* lit; };
constexpr Glyph kGlyphs[] = {
    { '0', "abcdefkl" }, { '1', "bck" }, { '2', "abdegh" }, { '3', "abcdh" }, { '4', "bcfgh" },
    { '5', "acdfgh" }, { '6', "acdefgh" }, { '7', "abc" }, { '8', "abcdefgh" }, { '9', "abcdfgh" },
    { 'A', "abcefgh" }, { 'B', "abcdhjm" }, { 'C', "adef" }, { 'D', "abcdjm" }, { 'E', "adefg" },
    { 'F', "aefg" }, { 'G', "acdefh" }, { 'H', "bcefgh" }, { 'I', "adjm" }, { 'J', "bcde" },
    { 'K', "efgkn" }, { 'L', "def" }, { 'M', "bcefik" }, { 'N', "bcefin" }, { 'O', "abcdef" },
    { 'P', "abefgh" }, { 'Q', "abcdefn" }, { 'R', "abefghn" }, { 'S', "acdfgh" }, { 'T', "ajm" },
    { 'U', "bcdef" }, { 'V', "efkl" }, { 'W', "bcefln" }, { 'X', "ikln" }, { 'Y', "ikm" }, { 'Z', "adkl" },
    { 'a', "deghm" }, { 'b', "cdefgh" }, { 'c', "degh" }, { 'd', "bcdegh" }, { 'e', "degl" },
    { 'f', "ghjkm" }, { 'g', "abcdfgh" }, { 'h', "cefgh" }, { 'i', "m" }, { 'j', "bcd" },
    { 'k', "jkmn" }, { 'l', "ef" }, { 'm', "ceghm" }, { 'n', "cegh" }, { 'o', "cdegh" },
    { 'p', "aefgk" }, { 'q', "abcfgh" }, { 'r', "eg" }, { 's', "dhn" }, { 't', "defg" },
    { 'u', "cde" }, { 'v', "el" }, { 'w', "celn" }, { 'x', "ikln" }, { 'y', "bcdfgh" }, { 'z', "dgl" },
    { '-', "gh" }, { '+', "ghjm" }, { '*', "ghijklmn" }, { '/', "kl" }, { '\\', "in" }, { '_', "d" },
    { '=', "dgh" }, { '<', "kn" }, { '>', "il" }, { '!', "bc" }, { '?', "abhm" }, { '#', "bcdghjm" },
    { '%', "cfikln" }, { '\'', "j" }, { '"', "fj" }, { '(', "kn" }, { ')', "il" }, { ',', "l" },
    { ':', "jm" }, { '@', "abdefhj" }, { '$', "acdfghjm" }, { '&', "adeginl" },
};

uint16_t maskFor (char character)
{
    for (const auto& glyph : kGlyphs)
        if (glyph.character == character)
        {
            uint16_t mask = 0;
            for (const char* s = glyph.lit; *s != 0; ++s) mask = static_cast<uint16_t> (mask | (1u << (*s - 'a')));
            return mask;
        }
    return 0;
}

struct Stroke { float x1, y1, x2, y2; };
constexpr Stroke kStrokes[14] = {
    { 0.0f, 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 1.0f, 0.5f }, { 1.0f, 0.5f, 1.0f, 1.0f }, { 0.0f, 1.0f, 1.0f, 1.0f },
    { 0.0f, 0.5f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 0.5f }, { 0.0f, 0.5f, 0.5f, 0.5f }, { 0.5f, 0.5f, 1.0f, 0.5f },
    { 0.0f, 0.0f, 0.5f, 0.5f }, { 0.5f, 0.0f, 0.5f, 0.5f }, { 1.0f, 0.0f, 0.5f, 0.5f },
    { 0.5f, 0.5f, 0.0f, 1.0f }, { 0.5f, 0.5f, 0.5f, 1.0f }, { 0.5f, 0.5f, 1.0f, 1.0f },
};
}

Lcd::Lcd (const Layout& l) : layout (l)
{
    marks = juce::ImageCache::getFromMemory (XlAssets::lcd_marks_png, XlAssets::lcd_marks_pngSize);
    const auto colours = juce::JSON::parse (juce::String::fromUTF8 (XlAssets::lcd_colours_json, XlAssets::lcd_colours_jsonSize));
    const auto segment = colours["segment"];
    ink = juce::Colour (static_cast<uint8_t> (static_cast<int> (segment[0])), static_cast<uint8_t> (static_cast<int> (segment[1])),
                        static_cast<uint8_t> (static_cast<int> (segment[2])));
}

juce::Path Lcd::segments (const Layout::Row& row, int cell, uint16_t mask, bool point) const
{
    const float thickness = row.width * 0.2f;
    const float inset = thickness * 0.5f;
    const float left = row.x + static_cast<float> (cell) * row.pitch + inset, top = row.y + inset;
    const float w = row.width - thickness, h = row.height - thickness;
    auto place = [&] (float x, float y) { return juce::Point<float> (left + x * w + layout.slant * (0.5f - y) * h, top + y * h); };

    juce::Path path;
    for (int i = 0; i < 14; ++i)
    {
        if (((mask >> i) & 1) == 0) continue;
        const auto& stroke = kStrokes[i];
        const auto a = place (stroke.x1, stroke.y1), b = place (stroke.x2, stroke.y2);
        const auto gap = (b - a) * (thickness * 0.75f / a.getDistanceFrom (b));
        juce::Path line;
        line.addLineSegment ({ a + gap, b - gap }, 0.0f);
        juce::PathStrokeType (i >= 8 ? thickness * 0.8f : thickness, juce::PathStrokeType::mitered, juce::PathStrokeType::butt)
            .createStrokedPath (line, line);
        path.addPath (line);
    }
    if (point)
    {
        const auto centre = place (1.0f, 1.0f).translated (thickness * 1.3f, 0.0f);
        path.addEllipse (juce::Rectangle<float> (thickness * 1.2f, thickness * 1.2f).withCentre (centre));
    }
    return path;
}

void Lcd::paintRow (juce::Graphics& g, const Layout::Row& row, const std::string& text) const
{
    juce::Path lit, ghost;
    int cell = 0;
    for (size_t i = 0; i < text.size() && cell < kCells; ++i)
    {
        if (text[i] == '.' && i == 0) { lit.addPath (segments (row, cell++, 0, true)); continue; }
        const bool point = i + 1 < text.size() && text[i + 1] == '.';
        lit.addPath (segments (row, cell++, maskFor (text[i]), point));
        if (point) ++i;
    }
    for (int i = 0; i < kCells; ++i) ghost.addPath (segments (row, i, kAllSegments, true));
    g.setColour (ink.withAlpha (kGhostAlpha));
    g.fillPath (ghost);
    g.setColour (ink.withAlpha (kLitAlpha));
    g.fillPath (lit);
}

void Lcd::paint (juce::Graphics& g, const LcdState& state) const
{
    paintRow (g, layout.rows[0], state.upper);
    paintRow (g, layout.rows[1], state.lower);

    auto mark = [&] (Layout::Rect area)
    {
        const juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.toNearestIntEdges());
        g.setOpacity (kLitAlpha);
        g.drawImageAt (marks, juce::roundToInt (layout.glass.getX()), juce::roundToInt (layout.glass.getY()));
    };
    if (state.edit) mark (layout.marks[Layout::EditMark]);
    if (state.global) mark (layout.marks[Layout::GlobalMark]);
    if (state.arrowLeft) mark (layout.marks[Layout::ArrowLeftMark]);
    if (state.arrowRight) mark (layout.marks[Layout::ArrowRightMark]);
    const auto& lower = layout.rows[1];
    const auto cursorRow = layout.marks[Layout::CursorRow];
    for (int i = 0; i < kCells; ++i)
        if ((state.cursor >> i) & 1)
            mark (cursorRow.withX (lower.x + static_cast<float> (i) * lower.pitch - 4.0f).withWidth (lower.pitch));
}
}
