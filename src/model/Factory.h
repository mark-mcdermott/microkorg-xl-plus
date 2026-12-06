#pragma once

#include "Types.h"

namespace xl
{
// What INIT.PROG loads. The manual has no table of these values, so they are guesses.
Program initProgram();

// Program 0…127 as the unit ships. The names and which programs store the
// arpeggiator on are from the manual's program list. Korg publishes no
// parameter values, so the sound of each is a stand-in built from its
// category, genre and name until it is fitted to the demo recordings.
Program factoryProgram (int index);

Global factoryGlobal();

const char* factoryProgramName (int index);
void setProgramName (Program&, const char* name);
}
