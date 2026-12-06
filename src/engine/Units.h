#pragma once

#include <algorithm>
#include <cmath>

// How panel values become physical ones. Korg publishes the ranges and none of
// these curves, so every function here is a guess to be fitted against the
// demo recordings.
namespace xl::units
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 2.0f * kPi;

// CUTOFF 0…127 spans ten octaves up from 20 Hz, so 12.7 steps are an octave.
constexpr float kCutoffStepsPerOctave = 12.7f;
inline float cutoffHz (float steps) { return 20.0f * std::exp2 (std::clamp (steps, 0.0f, 127.0f) / kCutoffStepsPerOctave); }

// ATTACK, DECAY and RELEASE 0…127: a millisecond to twenty seconds, on a
// curve that puts the manual's example settings (strings attack 40, piano
// release 5…25, piano decay 100 and up) at plausible lengths.
inline float envelopeSeconds (float value) { return 0.001f + 20.0f * std::pow (std::clamp (value, 0.0f, 127.0f) / 127.0f, 3.5f); }

// PORTMNTO 1…127: two milliseconds to five seconds per glide; 0 is off.
inline float portamentoSeconds (float value) { return value <= 0 ? 0.0f : 0.002f * std::pow (2500.0f, value / 127.0f); }

// Levels follow a squared taper.
inline float levelGain (float value) { const float x = std::clamp (value, 0.0f, 127.0f) / 127.0f; return x * x; }

// OSC2 TUNE: ±48 is an octave, ±63 two octaves, and fine near the centre.
inline float osc2TuneSemitones (float tune)
{
    const float size = std::abs (tune);
    const float semitones = size <= 48 ? 12.0f * (size / 48.0f) * (size / 48.0f) : 12.0f + 12.0f * (size - 48.0f) / 15.0f;
    return tune < 0 ? -semitones : semitones;
}

inline float noteHz (float note, float a4) { return a4 * std::exp2 ((note - 69.0f) / 12.0f); }
inline float decibelsToGain (float db) { return std::pow (10.0f, db / 20.0f); }

// Velocity curves 1…8 and CONST127; 4 is taken to be linear.
inline float velocityCurve (float velocity, int curve)
{
    static constexpr float exponents[] = { 2.5f, 2.0f, 1.5f, 1.0f, 0.75f, 0.55f, 0.4f, 0.3f };
    return curve >= 8 ? 1.0f : std::pow (velocity, exponents[std::clamp (curve, 0, 7)]);
}
}
