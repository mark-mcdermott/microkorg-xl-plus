#pragma once

#include "../model/Types.h"
#include "Effects.h"

#include <array>
#include <cstdint>

namespace xl
{
constexpr int kNumVoices = 8;
constexpr int kControlInterval = 16;   // samples between modulation updates

// The sound engine: two timbres of up to eight voices between them, each
// timbre's EQ, the arpeggiator and the two master effects.
//
// It follows the manual's signal path and parameter set, but how it gets
// there is ordinary virtual-analog DSP with guessed curves (see Units.h); it
// has not yet been fitted to recordings of the hardware. The vocoder is not
// built: a program with it on plays its carrier timbres dry.
class Synth
{
public:
    void prepare (double sampleRate);
    void setProgram (const Program&, const Global&);
    void setTempo (double bpm) { tempo = bpm; }
    void setVolume (float knob) { volume = knob * knob; }

    void noteOn (int note, float velocity, int channel);
    void noteOff (int note, int channel);
    void pitchBend (float amount) { bend = amount; }
    void controller (int number, int value);
    void channelPressure (float amount) { pressure = amount; }
    void allNotesOff();

    void render (float* left, float* right, int numSamples);
    bool beatLit() const { return beatPhase < 0.12; }

private:
    struct Envelope
    {
        enum Stage { Idle, Attack, Decay, Sustain, Release };
        Stage stage = Idle;
        float level = 0;
        float advance (float attack, float decay, float sustain, float release, float seconds);
    };
    struct LfoCore
    {
        float phase = 0, held = 0, previous = 0;
        uint32_t seed = 22222;
        void advance (float cycles);
        float value (int wave, bool second) const;
    };
    struct Filter
    {
        float ic1 = 0, ic2 = 0, lp = 0, bp = 0, hp = 0;
        void run (float x, float g, float k);
    };
    struct Shelf
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
        void set (float hz, float db, bool high, float fs);
        float run (float x, int ch);
    };
    struct Voice
    {
        bool active = false, gate = false, sustained = false, wrapped = false;
        int timbre = 0, note = 60, unisonIndex = 0, unisonCount = 1;
        uint32_t age = 0;
        float velocity = 1, pitch = 60, drift = 0;
        float phase1[5] {}, phase2 = 0, subPhase = 0, vpmPhase = 0;
        float last2 = 0, punch = 0, amp = 0, holdValue = 0, holdPhase = 0;
        uint32_t noise = 1;
        const float* pcm = nullptr;
        Filter filter1a, filter1b, filter2, noiseFilter;
        Envelope eg[3];
        LfoCore lfo[2];
    };
    struct Timbre
    {
        LfoCore lfo[2];
        float lfoFreqMod[2] {};
        Shelf low, high;
        int stack[16] {}, stackSize = 0;
        float lastPitch = 60;
        float bufferL[kControlInterval] {}, bufferR[kControlInterval] {};
    };
    struct Arp
    {
        int keys[16] {}, count = 0, down = 0;
        float velocities[16] {};
        double untilStep = 0;
        int step = 0, position = 0, stepCount = 0;
        int sounding[16] {}, soundingMasks[16] {}, soundingCount = 0;
        double untilOff = 0;
        uint32_t seed = 99;
    };

    const int16_t* timbreValues (int timbre) const { return program.timbre[static_cast<size_t> (timbre)].data(); }
    int routeMask (int note, int channel) const;
    int arpMask() const;
    void startNote (int timbre, int note, float velocity);
    void stopNote (int timbre, int note);
    Voice& allocate (int timbre);
    void trigger (Voice&, int timbre, int note, float velocity, int unisonIndex, int unisonCount, bool retrigger);
    void releaseVoice (Voice&);
    void advanceArp (int numSamples);
    void fireArpStep();
    void stopArpNotes();
    float midiSource (int index) const;
    void renderVoice (Voice&, int numSamples);
    float oscillator1 (Voice&, const int16_t* v, float dt, float c1, float c2, float hz);
    float random (uint32_t& seed) const;

    double fs = 48000.0;
    Program program {};
    Global global {};
    bool programSet = false;
    double tempo = 120.0;
    float volume = 0.64f;
    float bend = 0, pressure = 0;
    float controllers[128] {};
    bool damper = false;
    double beatPhase = 0;
    uint32_t clock = 0;
    float lastVelocity = 1, lastNoteHz = 440;
    bool noteStarted = false;

    std::array<Voice, kNumVoices> voices;
    std::array<Timbre, 2> timbres;
    Arp arp;
    std::array<MasterFx, 2> effects;
};
}
