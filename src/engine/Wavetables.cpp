#include "Wavetables.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace xl::wavetable
{
namespace
{
constexpr float kPi = 3.14159265358979f;

float pulseHarmonic (int h, float duty) { return std::sin (kPi * static_cast<float> (h) * duty) / static_cast<float> (h); }

float bump (int h, float centre, float width)
{
    const float d = (static_cast<float> (h) - centre) / width;
    return std::exp (-d * d);
}

// Amplitude of harmonic h (1…64) of wave 1…60, by family.
float recipe (int wave, int h)
{
    const auto n = static_cast<float> (h);
    auto drawbars = [h] (std::initializer_list<float> levels)
    {
        static constexpr int feet[] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
        int i = 0;
        for (float level : levels)
        {
            if (feet[i] == h) return level;
            ++i;
        }
        return 0.0f;
    };
    switch (wave)
    {
        case 1: return std::pow (n, -1.25f) * (1.0f + 0.4f * std::sin (n * 1.7f));                       // SG PIANO
        case 2: return h == 1 ? 1.0f : h == 2 ? 0.28f : h == 3 ? 0.1f : 0.5f * std::pow (n, -3.2f);       // ROSE EP
        case 3: return h == 1 ? 1.0f : h == 2 ? 0.45f : h <= 6 ? 0.22f : 0.6f * std::pow (n, -2.4f);      // DYNO EP
        case 4: return (h % 2 == 1 ? 1.0f : 0.25f) * std::pow (n, -1.9f);                                 // WURLY EP
        case 5: return std::pow (n, -1.05f) * (1.0f + 0.5f * std::cos (n * 0.9f)) * std::exp (-n / 28.0f);// E GRAND
        case 6: case 7: case 8: return std::abs (pulseHarmonic (h, 0.08f + 0.07f * static_cast<float> (wave - 6))) * 2.0f;   // CLAV1…3
        case 9: return drawbars ({ 0.9f, 1.0f, 0.7f, 0.5f, 0, 0, 0, 0, 0 });                              // CXORGAN1
        case 10: return drawbars ({ 1.0f, 1.0f, 0.8f, 0.8f, 0.6f, 0.6f, 0.4f, 0.4f, 0.5f });              // CXORGAN2
        case 11: return drawbars ({ 1.0f, 0.5f, 0.0f, 0.6f, 0, 0.2f, 0, 0, 0 });                          // M1ORGAN1
        case 12: return drawbars ({ 0.8f, 1.0f, 0.0f, 0.3f, 0, 0.5f, 0, 0, 0.3f });                       // M1ORGAN2
        case 13: return (h % 2 == 1 ? 1.0f : 0.35f) * std::pow (n, -1.2f) * std::exp (-n / 14.0f);        // VOX ORG1
        case 14: return (h % 2 == 1 ? 1.0f : 0.6f) * std::pow (n, -0.9f) * std::exp (-n / 22.0f);         // VOX ORG2
        case 15: return h == 1 ? 1.0f : h == 2 ? 0.32f : h == 3 ? 0.12f : 0.3f * std::pow (n, -2.8f);     // TAPE FLT
        case 16: return std::pow (n, -1.0f) * std::exp (-n / 18.0f) * (1.0f + 0.5f * bump (h, 9, 4));     // TAPE STR
        case 17: return std::pow (n, -1.0f) * (1.0f - std::exp (-n / 2.5f)) * std::exp (-n / 26.0f);      // BRASS
        case 18: case 19: return std::pow (n, -1.5f) * std::abs (std::sin (kPi * n / (wave == 18 ? 7.0f : 4.5f))) * 2.0f;    // GUITAR1…2
        case 20: case 21: case 22: return std::pow (n, -1.1f - 0.3f * static_cast<float> (wave - 20)) * (h % 2 == 1 || wave != 22 ? 1.0f : 0.3f);   // BASS1…3
        case 23: return h == 1 ? 1.0f : h == 4 ? 0.6f : h == 7 ? 0.35f : h == 11 ? 0.3f : h == 16 ? 0.15f : 0.0f;            // BELL1
        case 24: return h == 1 ? 0.7f : h == 3 ? 1.0f : h == 8 ? 0.5f : h == 13 ? 0.3f : h == 21 ? 0.15f : 0.0f;             // BELL2
        case 25: return h == 2 ? 1.0f : h == 5 ? 0.7f : h == 9 ? 0.5f : h == 14 ? 0.3f : h == 20 ? 0.2f : 0.0f;              // BELL3
        case 26: return std::pow (n, -1.0f) * (0.3f + bump (h, 3, 1.5f) + 0.6f * bump (h, 11, 3));        // CHOIR
        case 27: return std::pow (n, -1.3f) * (1.0f + 0.8f * bump (h, 6, 3));                             // SYNPAD1
        case 28: return std::pow (n, -1.0f) * std::exp (-n / 10.0f);                                      // SYNPAD2
        case 47: return (h % 2 == 0 ? 2.0f / n : 0.0f) + (h % 3 == 0 ? 3.0f / n : 0.0f);                  // 5THSAW
        case 48: return (h % 4 == 2 ? 2.0f / n : 0.0f) + (h % 6 == 3 ? 3.0f / n : 0.0f);                  // 5THSQU
        case 58: return std::pow (n, -0.8f) * (bump (h, 4, 1.5f) + 0.5f * bump (h, 9, 2) + 0.1f);         // SYNVOX1
        case 59: return std::pow (n, -0.8f) * (bump (h, 2, 1) + 0.7f * bump (h, 14, 3) + 0.1f);           // SYNVOX2
        case 60: return (h & (h - 1)) == 0 ? 1.0f : 0.0f;                                                 // ENDLESS
        default: break;
    }
    if (wave >= 29 && wave <= 35) return h == 1 ? 1.0f : h == wave - 27 ? 0.6f : 0.0f;                    // SYNSINE1…7
    if (wave >= 36 && wave <= 42) return std::pow (n, -1.0f) * (0.4f + bump (h, static_cast<float> (2 * (wave - 35)), 2.0f));   // SYNWAVE1…7
    if (wave >= 43 && wave <= 46) return std::abs (std::sin (n * 0.6f * static_cast<float> (wave - 42))) * std::pow (n, -0.5f); // SYNWIRE1…4
    if (wave >= 49 && wave <= 57)                                                                         // DIGI1…9
    {
        const auto hash = static_cast<unsigned> (h * 2654435761u + static_cast<unsigned> (wave) * 40503u);
        return (hash >> 13) % 3 == 0 ? std::pow (n, -0.6f) : 0.0f;
    }
    return 1.0f / n;
}

struct Tables
{
    std::vector<float> data;

    Tables() : data (static_cast<size_t> (kWaves * kMips * (kSize + 1)))
    {
        std::vector<float> sine (kSize);
        for (int i = 0; i < kSize; ++i) sine[static_cast<size_t> (i)] = std::sin (2.0f * kPi * static_cast<float> (i) / kSize);
        for (int wave = 1; wave <= kWaves; ++wave)
        {
            float peak = 1.0e-6f;
            for (int mip = 0; mip < kMips; ++mip)
            {
                auto* out = at (wave - 1, mip);
                for (int h = 1; h <= (64 >> mip); ++h)
                {
                    const float amplitude = recipe (wave, h);
                    if (amplitude == 0.0f) continue;
                    for (int i = 0; i < kSize; ++i) out[i] += amplitude * sine[static_cast<size_t> ((h * i) & (kSize - 1))];
                }
                if (mip == 0)
                    for (int i = 0; i < kSize; ++i) peak = std::max (peak, std::abs (out[i]));
                for (int i = 0; i < kSize; ++i) out[i] /= peak;
                out[kSize] = out[0];
            }
        }
    }

    float* at (int wave, int mip) { return data.data() + static_cast<size_t> ((wave * kMips + mip) * (kSize + 1)); }
};
}

const float* table (int wave, int mip)
{
    static Tables tables;
    return tables.at (std::clamp (wave, 1, kWaves) - 1, std::clamp (mip, 0, kMips - 1));
}

int mipFor (float hz, float sampleRate)
{
    int mip = 0;
    while (mip < kMips - 1 && hz * static_cast<float> (64 >> mip) > sampleRate * 0.45f) ++mip;
    return mip;
}
}
