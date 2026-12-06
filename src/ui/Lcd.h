#pragma once

#include "Layout.h"
#include "model/Panel.h"

namespace xl
{
// Draws the display over the blanked glass of the photo: two rows of eight
// slanted 14-segment characters and the icons above them. Coordinates are
// photo pixels; the caller sets the transform.
class Lcd
{
public:
    Lcd (const Layout&);
    void paint (juce::Graphics&, const LcdState&) const;

private:
    void paintRow (juce::Graphics&, const Layout::Row&, const std::string& text) const;
    juce::Path segments (const Layout::Row&, int cell, uint16_t mask, bool point) const;

    const Layout& layout;
    juce::Image marks;
    juce::Colour ink;
};
}
