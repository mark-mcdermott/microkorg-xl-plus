#pragma once

namespace xl::wavetable
{
constexpr int kSize = 1024;
constexpr int kMips = 7;
constexpr int kWaves = 60;   // PCM/DWGS 61…64 are noise and have no table

// Stand-ins for the PCM/DWGS oscillator waves. The real ones are Korg's
// sampled ROM and cannot be rebuilt from the manual, so each wave here is one
// synthetic cycle whose harmonic recipe only suggests the instrument its name
// promises. Mip m holds harmonics up to 64 >> m.
const float* table (int wave, int mip);
int mipFor (float hz, float sampleRate);
}
