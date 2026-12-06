#pragma once

#include "../model/Types.h"

#include <array>
#include <cstdint>
#include <vector>

namespace xl
{
// What a master effect needs to know about the performance around it.
struct FxContext
{
    double bpm = 120.0;
    float noteHz = 440.0f;       // the most recent key, for RING MOD's NOTE mode
    bool noteStarted = false;    // a key went down in this block, for KEY SYNC
    float controlSources[7] {};  // CTRL SRC order: off, velocity, bend, mod wheel, MIDI1…3
};

// One master effect slot: any of the 17 types, run on the stereo mix.
// The parameter sets are the manual's. How each one sounds (compressor ratio,
// phaser stages, tape saturation and so on) is a first model, not a fit.
class MasterFx
{
public:
    void prepare (double sampleRate);
    void setParams (const int16_t* block);
    void process (float* left, float* right, int numSamples, const FxContext&);

private:
    struct Line
    {
        std::vector<float> data;
        int write = 0;
        void resize (int size) { data.assign (static_cast<size_t> (size), 0.0f); write = 0; }
        void push (float x) { data[static_cast<size_t> (write)] = x; if (++write >= static_cast<int> (data.size())) write = 0; }
        float read (float delaySamples) const;
    };
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
        void peaking (float hz, float q, float db, float fs);
        void shelf (float hz, float db, bool high, float fs);
        float run (float x, int ch);
    };
    struct Svf
    {
        float ic1[2] {}, ic2[2] {};
        float lp = 0, bp = 0, hp = 0;
        void run (float x, float g, float k, int ch);
    };
    struct Sweep
    {
        float phase = 0, held = 0, heldSpread = 0;
        uint32_t seed = 0x1234567;
        float value (int wave, float shape, float offset);
        void advance (float cycles);
    };

    float lfoRate (int base, const FxContext&) const;
    float delaySamples (int ms, int note, bool sync, const FxContext&) const;
    void clearState();

    double fs = 48000.0;
    int type = FX_Off;
    std::array<int16_t, kMaxFxParams> p {};
    std::array<Line, 3> lines;
    std::array<Biquad, 4> eq;
    std::array<Svf, 2> svf;
    Sweep lfo;
    float smoothed[3] {};       // delay times, glided so a new time does not click
    float damp[2][2] {};        // one-pole states: [high, low][channel]
    float envelope[2] {};
    float held[2] {};
    float holdPhase = 0;
    float allpass[2][6] {};
    float feedback[2] {};
    float carrier = 0;
    float control = 0;
    int grainStart = 0, grainPos = 0, grainLength = 1;
    float lastLfoPhase = 0;
};
}
