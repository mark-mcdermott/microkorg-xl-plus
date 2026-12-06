#include "Synth.h"

#include "../model/Menu.h"
#include "Units.h"
#include "Wavetables.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace xl
{
using namespace units;

namespace
{
constexpr float kVoiceGain = 0.3f;

float frac (float x) { return x - std::floor (x); }

float blep (float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

float saw (float phase, float dt) { return 2.0f * phase - 1.0f - blep (phase, dt); }
float triangle (float phase) { return 1.0f - 4.0f * std::abs (phase - 0.5f); }

float naive (int wave, float phase)
{
    switch (wave)
    {
        case 0: return 2.0f * phase - 1.0f;
        case 1: return phase < 0.5f ? 1.0f : -1.0f;
        case 2: return triangle (phase);
        default: return std::sin (kTwoPi * phase);
    }
}

// SAW, PULSE (50%), TRIANGLE, SINE with the edges of the first two band-limited.
float basic (int wave, float phase, float dt)
{
    switch (wave)
    {
        case 0: return saw (phase, dt);
        case 1: return saw (phase, dt) - saw (frac (phase + 0.5f), dt);
        case 2: return triangle (phase);
        default: return std::sin (kTwoPi * phase);
    }
}

float shelfHz (int index, float lo, float hi) { return lo * std::pow (hi / lo, index / 60.0f); }
}

float Synth::random (uint32_t& seed) const
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float> (seed >> 8) / 8388608.0f - 1.0f;
}

float Synth::Envelope::advance (float attack, float decay, float sustain, float release, float seconds)
{
    switch (stage)
    {
        case Attack:
            level += seconds / attack;
            if (level >= 1.0f) { level = 1.0f; stage = Decay; }
            break;
        case Decay:
            level = sustain + (level - sustain) * std::exp (-6.9f * seconds / decay);
            if (std::abs (level - sustain) < 0.0005f) stage = Sustain;
            break;
        case Sustain: level = sustain; break;
        case Release:
            level *= std::exp (-6.9f * seconds / release);
            if (level < 0.0003f) { level = 0.0f; stage = Idle; }
            break;
        case Idle: break;
    }
    return level;
}

void Synth::LfoCore::advance (float cycles)
{
    phase += cycles;
    while (phase >= 1.0f)
    {
        phase -= 1.0f;
        previous = held;
        seed = seed * 1664525u + 1013904223u;
        held = static_cast<float> (seed >> 8) / 8388608.0f - 1.0f;
    }
}

// LFO1: SAW, SQUARE, TRIANGLE, S&H, RANDOM. LFO2 swaps in SQUARE+ and SINE.
// The saw is taken to fall, and SQUARE+ to swing between zero and full.
float Synth::LfoCore::value (int wave, bool second) const
{
    switch (wave)
    {
        case 0: return 1.0f - 2.0f * phase;
        case 1: return phase < 0.5f ? 1.0f : (second ? 0.0f : -1.0f);
        case 2: return second ? std::sin (kTwoPi * phase) : (phase < 0.5f ? 4.0f * phase - 1.0f : 3.0f - 4.0f * phase);
        case 3: return held;
        default: return previous + (held - previous) * phase;
    }
}

void Synth::Filter::run (float x, float g, float k)
{
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float v3 = x - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + g * a2 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    lp = v2;
    bp = v1;
    hp = x - k * v1 - v2;
}

void Synth::Shelf::set (float hz, float db, bool high, float fs)
{
    const float a = std::pow (10.0f, db / 40.0f);
    const float w = kTwoPi * std::min (hz, fs * 0.45f) / fs;
    const float cs = std::cos (w);
    const float beta = std::sin (w) * std::sqrt (a) * 1.41421356f;
    const float sign = high ? -1.0f : 1.0f;
    const float a0 = (a + 1) + sign * (a - 1) * cs + beta;
    b0 = a * ((a + 1) - sign * (a - 1) * cs + beta) / a0;
    b1 = sign * 2 * a * ((a - 1) - sign * (a + 1) * cs) / a0;
    b2 = a * ((a + 1) - sign * (a - 1) * cs - beta) / a0;
    a1 = -sign * 2 * ((a - 1) + sign * (a + 1) * cs) / a0;
    a2 = ((a + 1) + sign * (a - 1) * cs - beta) / a0;
}

float Synth::Shelf::run (float x, int ch)
{
    const float y = b0 * x + z1[ch];
    z1[ch] = b1 * x - a1 * y + z2[ch];
    z2[ch] = b2 * x - a2 * y;
    return y;
}

void Synth::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& effect : effects) effect.prepare (sampleRate);
    wavetable::table (1, 0);
    for (auto& voice : voices) voice = {};
    for (auto& timbre : timbres) timbre = {};
    arp = {};
    if (programSet) setProgram (program, global);
}

void Synth::setProgram (const Program& newProgram, const Global& newGlobal)
{
    const bool arpChanged = programSet && (newProgram.common[P::ArpOn] != program.common[P::ArpOn]
                                           || newProgram.common[P::ArpAssign] != program.common[P::ArpAssign]
                                           || newProgram.common[P::VoiceMode] != program.common[P::VoiceMode]);
    if (arpChanged)
    {
        stopArpNotes();
        arp.count = arp.down = 0;
    }
    program = newProgram;
    global = newGlobal;
    programSet = true;
    const auto rate = static_cast<float> (fs);
    for (int t = 0; t < 2; ++t)
    {
        const auto* v = timbreValues (t);
        timbres[static_cast<size_t> (t)].low.set (shelfHz (v[T::EqLoFreq], 20.0f, 1000.0f), v[T::EqLoGain] / 2.0f, false, rate);
        timbres[static_cast<size_t> (t)].high.set (shelfHz (v[T::EqHiFreq], 1000.0f, 20000.0f), v[T::EqHiGain] / 2.0f, true, rate);
        effects[static_cast<size_t> (t)].setParams (fxBlock (program, t));
    }
}

int Synth::routeMask (int note, int channel) const
{
    switch (program.common[P::VoiceMode])
    {
        case Layer: return 3;
        case Split: return note < program.common[P::SplitKey] ? 1 : 2;
        case Multi:
        {
            const int second = program.common[P::Timbre2Channel];
            return second == 0 ? 3 : channel == second ? 2 : 1;
        }
        default: return 1;
    }
}

int Synth::arpMask() const
{
    if (program.common[P::ArpOn] == 0) return 0;
    const int mask = program.common[P::ArpAssign] + 1;
    return program.common[P::VoiceMode] == Single ? mask & 1 : mask;
}

void Synth::noteOn (int note, float velocity, int channel)
{
    note = std::clamp (note + global.v[G::Transpose], 0, 127);
    velocity = velocityCurve (std::clamp (velocity, 0.0f, 1.0f), global.v[G::VelocityCurve]);
    lastVelocity = velocity;
    lastNoteHz = noteHz (static_cast<float> (note), global.v[G::MasterTune] / 10.0f);
    noteStarted = true;
    const int mask = routeMask (note, channel);
    const int arpeggiated = mask & arpMask();
    for (int t = 0; t < 2; ++t)
        if (((mask & ~arpeggiated) >> t) & 1) startNote (t, note, velocity);
    if (arpeggiated == 0) return;

    if (program.common[P::ArpLatch] != 0 && arp.down == 0) arp.count = 0;
    ++arp.down;
    if (arp.count >= 16 || std::find (arp.keys, arp.keys + arp.count, note) != arp.keys + arp.count) return;
    int at = 0;
    while (at < arp.count && arp.keys[at] < note) ++at;
    for (int i = arp.count; i > at; --i) { arp.keys[i] = arp.keys[i - 1]; arp.velocities[i] = arp.velocities[i - 1]; }
    arp.keys[at] = note;
    arp.velocities[at] = velocity;
    if (++arp.count == 1 && program.common[P::ArpKeySync] != 0)
    {
        arp.untilStep = 0;
        arp.step = arp.position = arp.stepCount = 0;
    }
}

void Synth::noteOff (int note, int channel)
{
    note = std::clamp (note + global.v[G::Transpose], 0, 127);
    const int mask = routeMask (note, channel);
    const int arpeggiated = mask & arpMask();
    for (int t = 0; t < 2; ++t)
        if (((mask & ~arpeggiated) >> t) & 1) stopNote (t, note);
    if (arpeggiated == 0) return;

    arp.down = std::max (0, arp.down - 1);
    if (program.common[P::ArpLatch] != 0) return;
    auto* end = arp.keys + arp.count;
    auto* found = std::find (arp.keys, end, note);
    if (found == end) return;
    const auto index = found - arp.keys;
    for (auto i = index; i < arp.count - 1; ++i) { arp.keys[i] = arp.keys[i + 1]; arp.velocities[i] = arp.velocities[i + 1]; }
    --arp.count;
}

void Synth::controller (int number, int value)
{
    if (number < 0 || number > 127) return;
    controllers[number] = static_cast<float> (value) / 127.0f;
    if (number == 64)
    {
        damper = value >= 64;
        if (! damper)
            for (auto& voice : voices)
                if (voice.sustained) releaseVoice (voice);
    }
    if (number == 120 || number == 123) allNotesOff();
}

void Synth::allNotesOff()
{
    stopArpNotes();
    arp.count = arp.down = 0;
    for (auto& timbre : timbres) timbre.stackSize = 0;
    for (auto& voice : voices) releaseVoice (voice);
}

float Synth::midiSource (int index) const
{
    static constexpr int bipolar[] = { 16, 17, 19, 20, 21 };
    const int source = global.v[static_cast<size_t> (G::Midi1Source + index)];
    if (source == 0) return bend;
    if (source == 1) return pressure;
    if (source <= 120) return controllers[source - 1];
    return controllers[bipolar[std::clamp (source - 121, 0, 4)]] * 2.0f - 1.0f;
}

Synth::Voice& Synth::allocate (int timbre)
{
    // Free voices first, then released ones, then whichever has sounded
    // longest: the manual says only that the last-played keys take priority.
    Voice* best = nullptr;
    int bestRank = -1;
    for (auto& voice : voices)
    {
        const int rank = ! voice.active ? 3 : ! voice.gate ? 2 : 1;
        if (rank > bestRank || (rank == bestRank && voice.age < best->age)) { best = &voice; bestRank = rank; }
    }
    if (! best->active)
    {
        const auto seed = best->noise;
        *best = {};
        best->noise = seed * 1664525u + 1013904223u + static_cast<uint32_t> (timbre);
    }
    return *best;
}

void Synth::trigger (Voice& voice, int timbre, int note, float velocity, int unisonIndex, int unisonCount, bool retrigger)
{
    const auto* v = timbreValues (timbre);
    auto& state = timbres[static_cast<size_t> (timbre)];
    const bool fresh = ! voice.active;
    voice.active = voice.gate = true;
    voice.sustained = false;
    voice.timbre = timbre;
    voice.note = note;
    voice.velocity = velocity;
    voice.unisonIndex = unisonIndex;
    voice.unisonCount = unisonCount;
    voice.age = ++clock;
    if (fresh || ! retrigger) voice.pitch = v[T::Portamento] > 0 ? state.lastPitch : static_cast<float> (note);
    // ANLG.TUNE: a random offset per note; 127 is taken to be ±20 cents.
    voice.drift = random (voice.noise) * v[T::AnalogTune] / 127.0f * 20.0f;
    voice.punch = 1.0f;
    if (fresh)
    {
        for (int i = 0; i < 5; ++i) voice.phase1[i] = 0.5f + 0.5f * random (voice.noise);
        voice.phase2 = 0.5f + 0.5f * random (voice.noise);
    }
    if (v[T::Osc1Wave] <= W_Sine && v[T::Osc1Mod] == M_Unison)
        for (int i = 0; i < 5; ++i) voice.phase1[i] = frac (v[T::Osc1C2] / 127.0f * static_cast<float> (i) * 0.2f);
    for (auto& envelope : voice.eg) envelope.stage = Envelope::Attack;
    for (int i = 0; i < 2; ++i)
        if (v[T::Lfo1KeySync + 5 * i] == 2) voice.lfo[i].phase = 0;
}

void Synth::releaseVoice (Voice& voice)
{
    voice.gate = voice.sustained = false;
    for (auto& envelope : voice.eg)
        if (envelope.stage != Envelope::Idle) envelope.stage = Envelope::Release;
}

void Synth::startNote (int timbre, int note, float velocity)
{
    const auto* v = timbreValues (timbre);
    auto& state = timbres[static_cast<size_t> (timbre)];
    const int unison = 1 + v[T::UnisonMode];
    const int mode = v[T::Assign];

    bool anyGated = false;
    for (auto& voice : voices) anyGated |= voice.active && voice.gate && voice.timbre == timbre;
    if (! anyGated)
        for (int i = 0; i < 2; ++i)
            if (v[T::Lfo1KeySync + 5 * i] == 1) state.lfo[i].phase = 0;

    if (mode != Poly)
    {
        auto* end = std::remove (state.stack, state.stack + state.stackSize, note);
        state.stackSize = static_cast<int> (end - state.stack);
        if (state.stackSize < 16) state.stack[state.stackSize++] = note;
        if (anyGated)
        {
            // MONO1 slides to the new key; MONO2 also restarts the envelopes.
            for (auto& voice : voices)
                if (voice.active && voice.gate && voice.timbre == timbre)
                {
                    if (mode == Mono2) trigger (voice, timbre, note, velocity, voice.unisonIndex, voice.unisonCount, true);
                    else voice.note = note;
                }
            state.lastPitch = static_cast<float> (note);
            return;
        }
    }
    for (int i = 0; i < unison; ++i) trigger (allocate (timbre), timbre, note, velocity, i, unison, false);
    state.lastPitch = static_cast<float> (note);
}

void Synth::stopNote (int timbre, int note)
{
    const auto* v = timbreValues (timbre);
    auto& state = timbres[static_cast<size_t> (timbre)];
    if (v[T::Assign] != Poly)
    {
        auto* end = std::remove (state.stack, state.stack + state.stackSize, note);
        state.stackSize = static_cast<int> (end - state.stack);
        if (state.stackSize > 0)
        {
            // Falling back to a key still held: the last one pressed is assumed.
            const int held = state.stack[state.stackSize - 1];
            for (auto& voice : voices)
                if (voice.active && voice.gate && voice.timbre == timbre) voice.note = held;
            state.lastPitch = static_cast<float> (held);
            return;
        }
    }
    for (auto& voice : voices)
    {
        if (! voice.active || ! voice.gate || voice.timbre != timbre) continue;
        if (v[T::Assign] == Poly && voice.note != note) continue;
        if (damper) voice.sustained = true;
        else releaseVoice (voice);
    }
}

void Synth::stopArpNotes()
{
    for (int i = 0; i < arp.soundingCount; ++i)
        for (int t = 0; t < 2; ++t)
            if ((arp.soundingMasks[i] >> t) & 1) stopNote (t, arp.sounding[i]);
    arp.soundingCount = 0;
}

void Synth::fireArpStep()
{
    const auto& c = program.common;
    const bool on = c[static_cast<size_t> (P::ArpStep1 + arp.step)] != 0;
    arp.step = (arp.step + 1) % std::clamp<int> (c[P::ArpLastStep], 1, kNumArpSteps);
    ++arp.stepCount;
    // Whether an off step swallows a note or only rests is untested; it rests here.
    if (! on || arp.count == 0) return;

    int notes[16], count = 0;
    if (c[P::ArpType] == A_Trigger)
    {
        for (int i = 0; i < arp.count; ++i) notes[count++] = arp.keys[i];
    }
    else
    {
        const int length = arp.count * std::clamp<int> (c[P::ArpOctRange], 1, 4);
        int index = 0;
        switch (c[P::ArpType])
        {
            case A_Down: index = length - 1 - arp.position % length; break;
            case A_Alt1:
            {
                const int period = std::max (1, 2 * length - 2);
                const int q = arp.position % period;
                index = q < length ? q : period - q;
                break;
            }
            case A_Alt2:
            {
                const int q = arp.position % (2 * length);
                index = q < length ? q : 2 * length - 1 - q;
                break;
            }
            case A_Random:
                arp.seed = arp.seed * 1664525u + 1013904223u;
                index = static_cast<int> ((arp.seed >> 10) % static_cast<uint32_t> (length));
                break;
            default: index = arp.position % length; break;
        }
        ++arp.position;
        notes[count++] = std::min (127, arp.keys[index % arp.count] + 12 * (index / arp.count));
    }

    // New notes start before the old ones stop, so a full gate ties them.
    int old[16], oldMasks[16];
    const int oldCount = arp.soundingCount;
    std::copy (arp.sounding, arp.sounding + oldCount, old);
    std::copy (arp.soundingMasks, arp.soundingMasks + oldCount, oldMasks);
    arp.soundingCount = 0;
    for (int i = 0; i < count; ++i)
    {
        const int mask = routeMask (notes[i], 0) & arpMask();
        for (int t = 0; t < 2; ++t)
            if ((mask >> t) & 1) startNote (t, notes[i], arp.velocities[std::min (i, arp.count - 1)]);
        arp.sounding[arp.soundingCount] = notes[i];
        arp.soundingMasks[arp.soundingCount++] = mask;
    }
    for (int i = 0; i < oldCount; ++i)
    {
        if (std::find (notes, notes + count, old[i]) != notes + count) continue;
        for (int t = 0; t < 2; ++t)
            if ((oldMasks[i] >> t) & 1) stopNote (t, old[i]);
    }
}

void Synth::advanceArp (int numSamples)
{
    if (arpMask() == 0)
    {
        if (arp.soundingCount > 0) stopArpNotes();
        return;
    }
    const auto& c = program.common;
    const double stepSamples = kArpResolutionBeats[c[P::ArpResolution]] * 60.0 / tempo * fs;
    arp.untilOff -= numSamples;
    if (arp.soundingCount > 0 && arp.untilOff <= 0) stopArpNotes();
    arp.untilStep -= numSamples;
    if (arp.untilStep > 0) return;

    fireArpStep();
    // SWING moves the even-numbered steps; a full swing is taken to be half a step.
    const double swing = c[P::ArpSwing] / 100.0 * stepSamples * 0.5;
    arp.untilStep += stepSamples + (arp.stepCount % 2 == 1 ? swing : -swing);
    if (arp.untilStep < 1) arp.untilStep = stepSamples;
    arp.untilOff = c[P::ArpGate] >= 100 ? 1.0e12 : stepSamples * c[P::ArpGate] / 100.0;
}

float Synth::oscillator1 (Voice& voice, const int16_t* v, float dt, float c1, float c2, float hz)
{
    const int wave = v[T::Osc1Wave];
    const int mode = wave <= W_Sine ? v[T::Osc1Mod] : int { M_Waveform };
    float& phase = voice.phase1[0];
    voice.wrapped = false;
    auto step = [&] (float inc)
    {
        phase += inc;
        if (phase >= 1.0f) { phase -= std::floor (phase); voice.wrapped = true; }
        else if (phase < 0.0f) phase += 1.0f;
    };
    const float a = std::clamp (c1 / 127.0f, 0.0f, 1.0f);
    const auto rate = static_cast<float> (fs);

    // Depth scalings for CROSS and VPM and the UNISON detune law are guesses.
    if (mode == M_Cross)
    {
        const float inc = dt * (1.0f + 4.0f * a * voice.last2);
        step (inc);
        return basic (wave, phase, std::clamp (std::abs (inc), 1.0e-5f, 0.45f));
    }
    if (mode == M_Unison)
    {
        static constexpr float offsets[5] = { 0.0f, -1.0f, -0.5f, 0.5f, 1.0f };
        const float cents = a * 40.0f;
        step (dt);
        float sum = basic (wave, phase, dt);
        for (int i = 1; i < 5; ++i)
        {
            const float inc = dt * (1.0f + offsets[i] * cents * 0.00057779f);
            voice.phase1[i] = frac (voice.phase1[i] + inc);
            sum += basic (wave, voice.phase1[i], inc);
        }
        return sum * 0.45f;
    }
    if (mode == M_Vpm)
    {
        step (dt);
        const float harmonic = std::clamp (std::round (c2), 1.0f, 32.0f);
        const float modulated = frac (phase + 1.2f * a * std::sin (kTwoPi * frac (phase * harmonic)));
        return wave == W_Sine ? std::sin (kTwoPi * modulated) : naive (wave, modulated);
    }

    step (dt);
    switch (wave)
    {
        case W_Saw: return (1.0f - a) * saw (phase, dt) + a * saw (frac (2.0f * phase), 2.0f * dt);
        case W_Pulse: return saw (phase, dt) - saw (frac (phase + 0.5f * (1.0f - a)), dt);
        case W_Triangle: return (1.0f - a) * triangle (phase) + a * triangle (frac (3.0f * phase));
        case W_Sine:
        {
            const float s = std::sin (kTwoPi * phase);
            return std::sin (kTwoPi * phase + 2.5f * a * s);
        }
        case W_Formant:
        {
            // A decaying burst at a fixed formant frequency each cycle; a
            // stand-in for whatever the hardware's formant generator does.
            const float ratio = 600.0f * std::exp2 (std::clamp (c2, -63.0f, 63.0f) / 63.0f * 1.6f) / hz;
            const float window = std::pow (1.0f - phase, 1.0f + 10.0f * (1.0f - a));
            return (std::sin (kTwoPi * phase * ratio) + 0.5f * std::sin (kTwoPi * phase * ratio * 2.6f)) * window * 0.9f;
        }
        case W_Noise:
        {
            const float g = std::tan (kPi * std::min (hz * 4.0f, rate * 0.45f) / rate);
            voice.noiseFilter.run (random (voice.noise), g, 2.0f - 1.9f * a);
            const float balance = std::clamp (c2 / 63.0f, -1.0f, 1.0f) * 0.5f + 0.5f;
            return voice.noiseFilter.lp * (1.0f - balance) + voice.noiseFilter.hp * balance;
        }
        case W_Pcm:
        {
            if (voice.pcm == nullptr) return random (voice.noise) * 0.7f;
            const float position = phase * wavetable::kSize;
            const int i = static_cast<int> (position);
            return voice.pcm[i] + (voice.pcm[i + 1] - voice.pcm[i]) * (position - static_cast<float> (i));
        }
        default: return 0.0f;   // AUDIO IN: the plugin has no audio input yet
    }
}

void Synth::renderVoice (Voice& voice, int numSamples)
{
    const auto* v = timbreValues (voice.timbre);
    auto& state = timbres[static_cast<size_t> (voice.timbre)];
    const auto rate = static_cast<float> (fs);
    const float seconds = static_cast<float> (numSamples) / rate;

    float egLevel[3];
    for (int e = 0; e < 3; ++e)
    {
        const int base = T::Eg1Attack + 5 * e;
        const float velInt = v[base + 4] / 63.0f;
        const float scale = velInt >= 0 ? 1.0f - velInt * (1.0f - voice.velocity) : 1.0f + velInt * voice.velocity;
        egLevel[e] = scale * voice.eg[e].advance (envelopeSeconds (v[base]), envelopeSeconds (v[base + 1]), v[base + 2] / 127.0f,
                                                  envelopeSeconds (v[base + 3]), seconds);
    }

    float lfoValue[2];
    for (int i = 0; i < 2; ++i)
    {
        const int base = T::Lfo1Wave + 5 * i;
        if (v[base + 1] == 2)
        {
            const double hz = v[base + 2] != 0 ? tempo / 60.0 / kSyncNoteBeats[v[base + 4]]
                                               : lfoHz (v[base + 3]) * std::exp2 (3.0 * state.lfoFreqMod[i]);
            voice.lfo[i].advance (static_cast<float> (hz) * seconds);
            lfoValue[i] = voice.lfo[i].value (v[base], i == 1);
        }
        else lfoValue[i] = state.lfo[i].value (v[base], i == 1);
    }

    const float bendSemitones = bend * static_cast<float> (v[T::BendRange]);
    const float keyOffset = voice.pitch + static_cast<float> (v[T::Transpose]) + bendSemitones - 60.0f;
    const float sources[12] = { egLevel[0], egLevel[1], egLevel[2], lfoValue[0], lfoValue[1], voice.velocity, bend, controllers[1],
                                std::clamp (keyOffset / 48.0f, -1.0f, 1.0f), midiSource (0), midiSource (1), midiSource (2) };
    // Virtual patch. Depths per destination are unpublished: full intensity is
    // taken as an octave of pitch and the whole range of everything else.
    float intensity[kNumPatches], mod[D_Count] {};
    for (int s = 0; s < kNumPatches; ++s) intensity[s] = v[T::Patch1Int + 3 * s] / 63.0f;
    for (int s = 0; s < kNumPatches; ++s)
    {
        const int dest = v[T::Patch1Dest + 3 * s];
        if (dest >= D_PatchInt1) intensity[dest - D_PatchInt1] += sources[v[T::Patch1Source + 3 * s]] * v[T::Patch1Int + 3 * s] / 63.0f;
    }
    for (int s = 0; s < kNumPatches; ++s)
    {
        const int dest = v[T::Patch1Dest + 3 * s];
        if (dest < D_PatchInt1) mod[dest] += sources[v[T::Patch1Source + 3 * s]] * std::clamp (intensity[s], -1.0f, 1.0f);
    }
    state.lfoFreqMod[0] = mod[D_Lfo1Freq];
    state.lfoFreqMod[1] = mod[D_Lfo2Freq];

    const float glide = portamentoSeconds (std::clamp (v[T::Portamento] + mod[D_Portamento] * 127.0f, 0.0f, 127.0f));
    const auto target = static_cast<float> (voice.note);
    voice.pitch = glide <= 0 ? target : voice.pitch + (target - voice.pitch) * (1.0f - std::exp (-4.0f * seconds / glide));

    const float spreadPosition = voice.unisonCount > 1 ? static_cast<float> (voice.unisonIndex) / static_cast<float> (voice.unisonCount - 1) - 0.5f : 0.0f;
    const float cents = static_cast<float> (v[T::Detune]) + voice.drift + spreadPosition * static_cast<float> (v[T::UnisonDetune]);
    const float vibrato = lfoValue[1] * v[T::VibratoInt] / 100.0f * controllers[1];
    const float note1 = voice.pitch + static_cast<float> (v[T::Transpose]) + bendSemitones + vibrato + 12.0f * mod[D_Pitch] + cents / 100.0f;
    const float a4 = global.v[G::MasterTune] / 10.0f;
    const float hz1 = noteHz (note1, a4);
    const float dt1 = std::min (hz1 / rate, 0.45f);
    const float note2 = note1 + static_cast<float> (v[T::Osc2Semi])
                      + osc2TuneSemitones (std::clamp (v[T::Osc2Tune] + mod[D_Osc2Tune] * 63.0f, -63.0f, 63.0f));
    const float dt2 = std::min (noteHz (note2, a4) / rate, 0.45f);

    const int wave1 = v[T::Osc1Wave];
    const int mode1 = wave1 <= W_Sine ? v[T::Osc1Mod] : int { M_Waveform };
    float c1 = v[T::Osc1C1] + mod[D_Osc1C1] * 127.0f;
    const float c2 = v[T::Osc1C2] + mod[D_Osc1C2] * 127.0f;
    if (wave1 <= W_Sine && (mode1 == M_Waveform || mode1 == M_Cross)) c1 += lfoValue[0] * c2;
    if (wave1 == W_Pcm)
    {
        const int select = std::clamp (static_cast<int> (std::lround (c2)), 1, 64);
        voice.pcm = select <= wavetable::kWaves ? wavetable::table (select, wavetable::mipFor (hz1, rate)) : nullptr;
    }

    auto level = [&] (int id, int dest) { return levelGain (std::clamp (v[id] + mod[dest] * 127.0f, 0.0f, 127.0f)); };
    const float level1 = level (T::Osc1Level, D_Osc1Level);
    const float level2 = level (T::Osc2Level, D_Osc2Level);
    const float levelNoise = level (T::NoiseLevel, D_NoiseLevel);
    const float punchLevel = levelGain (v[T::PunchLevel]);
    const float punchDecay = std::exp (-1.0f / (0.004f * rate));

    // Filters. KEY TRK 1.00 follows pitch one for one; VEL SENS pivots at half velocity.
    const float trackSteps = keyOffset * kCutoffStepsPerOctave / 12.0f;
    auto filterG = [&] (int cutoff, int egInt, int keyTrack, int velSens, int cutoffDest, int egDest, int trackDest)
    {
        const float steps = v[cutoff]
                          + std::clamp (v[egInt] / 63.0f + mod[egDest], -1.0f, 1.0f) * 127.0f * egLevel[0]
                          + (v[keyTrack] / 100.0f + 2.0f * mod[trackDest]) * trackSteps
                          + v[velSens] / 63.0f * (voice.velocity - 0.5f) * 80.0f
                          + mod[cutoffDest] * 127.0f;
        return std::tan (kPi * std::min (cutoffHz (steps), rate * 0.45f) / rate);
    };
    auto filterK = [&] (int reso, int dest) { return 2.0f - 1.97f * std::clamp ((v[reso] + mod[dest] * 127.0f) / 127.0f, 0.0f, 1.0f); };
    const float g1 = filterG (T::Cutoff1, T::Eg1Int1, T::KeyTrack1, T::VelSens1, D_Cutoff1, D_Eg1Int1, D_KeyTrack1);
    const float k1 = filterK (T::Reso1, D_Reso1);
    const float g2 = filterG (T::Cutoff2, T::Eg1Int2, T::KeyTrack2, T::VelSens2, D_Cutoff2, D_Eg1Int2, D_KeyTrack2);
    const float k2 = filterK (T::Reso2, D_Reso2);
    // TYPE BAL: LPF24 at 0, LPF12 at 32, HPF at 64, BPF at 96, THRU at 127, blending linearly between neighbours.
    const float balance = std::clamp (v[T::TypeBal] + mod[D_Filt1Bal] * 127.0f, 0.0f, 127.0f) / 31.75f;
    const int segment = std::min (3, static_cast<int> (balance));
    const float blend = balance - static_cast<float> (segment);
    const int routing = v[T::Routing];
    const int type2 = v[T::Type2];

    const int wsType = v[T::WsType];
    const bool wsFirst = v[T::WsPosition] == 0;
    const float wsDepth = std::clamp ((v[T::WsDepth] + mod[D_WsDepth] * 127.0f) / 127.0f, 0.0f, 1.0f);
    const float holdRate = std::exp2 (-7.0f * wsDepth);
    auto shape = [&] (float x)
    {
        switch (wsType)
        {
            case WS_Drive: { const float wet = std::min (1.0f, 4.0f * wsDepth); return x + wet * (std::tanh (x * (1.0f + 6.0f * wsDepth)) - x); }
            case WS_Decimator:
                voice.holdPhase += holdRate;
                if (voice.holdPhase >= 1.0f) { voice.holdPhase -= 1.0f; voice.holdValue = x; }
                return voice.holdValue;
            case WS_HardClip: return std::clamp (x * (1.0f + 8.0f * wsDepth), -1.0f, 1.0f);
            case WS_OctSaw: { const float y = x * (1.0f + wsDepth); return y - 2.0f * std::floor ((y + 1.0f) * 0.5f); }
            case WS_MultiTri: return 1.0f - 4.0f * std::abs (frac ((x * (1.0f + 3.0f * wsDepth) + 1.0f) * 0.25f) - 0.5f);
            case WS_MultiSin: return std::sin (0.5f * kPi * x * (1.0f + 3.0f * wsDepth));
            case WS_SubSaw: case WS_SubSquare: case WS_SubTri: case WS_SubSine:
                return x + wsDepth * naive (wsType - WS_SubSaw, voice.subPhase);
            case WS_LevelBoost: return x * (1.0f + 3.0f * wsDepth);
            default: return x;
        }
    };

    const float ampTarget = egLevel[1] * level (T::Level, D_Level) * std::exp2 (v[T::AmpKeyTrack] / 63.0f * keyOffset / 24.0f) * kVoiceGain;
    const float ampStep = (ampTarget - voice.amp) / static_cast<float> (numSamples);
    const float pan = std::clamp (v[T::Pan] / 63.0f + mod[D_Pan] + 2.0f * spreadPosition * v[T::UnisonSpread] / 127.0f, -1.0f, 1.0f);
    const float gainL = std::cos ((pan + 1.0f) * kPi * 0.25f), gainR = std::sin ((pan + 1.0f) * kPi * 0.25f);
    const int osc2Mod = v[T::Osc2Mod];
    const int wave2 = v[T::Osc2Wave];

    for (int i = 0; i < numSamples; ++i)
    {
        const float osc1 = oscillator1 (voice, v, dt1, c1, c2, hz1);
        voice.phase2 += dt2;
        if (voice.phase2 >= 1.0f) voice.phase2 -= 1.0f;
        if (osc2Mod >= O2_Sync && voice.wrapped) voice.phase2 = std::min (0.999f, voice.phase1[0] / dt1 * dt2);
        float osc2 = basic (wave2, voice.phase2, dt2);
        voice.last2 = osc2;
        if (osc2Mod == O2_Ring || osc2Mod == O2_RingSync) osc2 *= osc1;
        voice.subPhase = frac (voice.subPhase + 0.5f * dt1);
        voice.punch *= punchDecay;

        float first = osc1 * level1 + punchLevel * voice.punch * (voice.phase1[0] < 0.5f ? 1.0f : -1.0f);
        float second = osc2 * level2 + random (voice.noise) * levelNoise;
        if (routing != R_Indiv) { first += second; second = first; }
        if (wsFirst && wsType != WS_Off) first = shape (first);

        voice.filter1a.run (first, g1, k1);
        const float lp12 = voice.filter1a.lp;
        voice.filter1b.run (lp12, g1, 1.3f);
        const float outputs[5] = { voice.filter1b.lp, lp12, voice.filter1a.hp, voice.filter1a.bp, first };
        float out = outputs[segment] * (1.0f - blend) + outputs[segment + 1] * blend;
        if (routing != R_Single)
        {
            voice.filter2.run (routing == R_Serial ? out : second, g2, k2);
            const float y2 = type2 == 0 ? voice.filter2.lp : type2 == 1 ? voice.filter2.hp : voice.filter2.bp;
            out = routing == R_Serial ? y2 : out + y2;
        }
        if (! wsFirst && wsType != WS_Off) out = shape (out);

        voice.amp += ampStep;
        const float sample = out * voice.amp;
        state.bufferL[i] += sample * gainL;
        state.bufferR[i] += sample * gainR;
    }
    if (voice.eg[1].stage == Envelope::Idle && voice.amp < 1.0e-4f) voice.active = false;
}

void Synth::render (float* left, float* right, int numSamples)
{
    std::fill (left, left + numSamples, 0.0f);
    std::fill (right, right + numSamples, 0.0f);
    if (! programSet) return;

    for (int position = 0; position < numSamples;)
    {
        const int chunk = std::min (kControlInterval, numSamples - position);
        const float seconds = static_cast<float> (chunk) / static_cast<float> (fs);
        advanceArp (chunk);
        beatPhase = std::fmod (beatPhase + tempo / 60.0 * seconds, 1.0);

        for (int t = 0; t < 2; ++t)
        {
            auto& state = timbres[static_cast<size_t> (t)];
            const auto* v = timbreValues (t);
            for (int i = 0; i < 2; ++i)
            {
                const int base = T::Lfo1Wave + 5 * i;
                const double hz = v[base + 2] != 0 ? tempo / 60.0 / kSyncNoteBeats[v[base + 4]]
                                                   : lfoHz (v[base + 3]) * std::exp2 (3.0 * state.lfoFreqMod[i]);
                state.lfo[i].advance (static_cast<float> (hz) * seconds);
            }
            std::fill (state.bufferL, state.bufferL + chunk, 0.0f);
            std::fill (state.bufferR, state.bufferR + chunk, 0.0f);
        }
        for (auto& voice : voices)
            if (voice.active) renderVoice (voice, chunk);
        for (auto& state : timbres)
            for (int i = 0; i < chunk; ++i)
            {
                left[position + i] += state.high.run (state.low.run (state.bufferL[i], 0), 0);
                right[position + i] += state.high.run (state.low.run (state.bufferR[i], 1), 1);
            }
        position += chunk;
    }

    FxContext context;
    context.bpm = tempo;
    context.noteHz = lastNoteHz;
    context.noteStarted = noteStarted;
    const float controls[7] = { 0.0f, lastVelocity, bend, controllers[1], midiSource (0), midiSource (1), midiSource (2) };
    std::copy (controls, controls + 7, context.controlSources);
    noteStarted = false;
    // FX1 into FX2 in series is assumed; the manual does not say.
    for (auto& effect : effects) effect.process (left, right, numSamples, context);
    for (int i = 0; i < numSamples; ++i)
    {
        left[i] *= volume;
        right[i] *= volume;
    }
}
}
