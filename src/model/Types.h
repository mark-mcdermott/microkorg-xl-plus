#pragma once

#include <array>
#include <cstdint>

// The data a microKORG XL+ holds: 128 programs and one set of global settings.
// Values are stored as the display shows them unless a comment says otherwise.
namespace xl
{
constexpr int kNumPrograms = 128;
constexpr int kNameLength = 8;
constexpr int kNumPatches = 6;
constexpr int kNumArpSteps = 8;
constexpr int kNumVocoderBands = 16;
constexpr int kMaxFxParams = 26;
constexpr int kLfoFreqSteps = 1023;

// Per-timbre parameters, in Full Edit page order.
namespace T
{
enum Id : int
{
    Assign, Knob1, Knob2, Knob3,
    UnisonMode, UnisonDetune, UnisonSpread,
    AnalogTune, Transpose, Detune, VibratoInt, BendRange, Portamento,
    Osc1Wave, Osc1Mod, Osc1C1, Osc1C2,
    Osc2Wave, Osc2Mod, Osc2Semi, Osc2Tune,
    Osc1Level, Osc2Level, NoiseLevel, PunchLevel,
    Cutoff1, Reso1, TypeBal, Routing, Eg1Int1, KeyTrack1, VelSens1,
    Cutoff2, Reso2, Type2, Eg1Int2, KeyTrack2, VelSens2,
    Level, Pan, AmpKeyTrack,
    WsType, WsPosition, WsDepth,
    Eg1Attack, Eg1Decay, Eg1Sustain, Eg1Release, Eg1Vel,
    Eg2Attack, Eg2Decay, Eg2Sustain, Eg2Release, Eg2Vel,
    Eg3Attack, Eg3Decay, Eg3Sustain, Eg3Release, Eg3Vel,
    Lfo1Wave, Lfo1KeySync, Lfo1BpmSync, Lfo1Freq, Lfo1Note,
    Lfo2Wave, Lfo2KeySync, Lfo2BpmSync, Lfo2Freq, Lfo2Note,
    Patch1Source, Patch1Dest, Patch1Int,
    PatchLast = Patch1Source + 3 * kNumPatches - 1,
    EqLoFreq, EqLoGain, EqHiFreq, EqHiGain,
    Count
};
}

// Per-program parameters shared by both timbres.
namespace P
{
enum Id : int
{
    VoiceMode, SplitKey, Timbre2Channel, Scale, ScaleKey,
    ArpOn, Octave, VocoderOn,
    ArpAssign, ArpType, ArpLatch, ArpOctRange, ArpLastStep, ArpGate, ArpSwing, ArpResolution, ArpKeySync,
    ArpStep1, ArpStepLast = ArpStep1 + kNumArpSteps - 1,
    VcTimbre1Level, VcInput2Level, VcSource, VcGateSens, VcThreshold, VcHpfGate, VcHpfLevel,
    VcFormantShift, VcFcOffset, VcReso, VcFcModSource, VcFcModInt, VcEfSens, VcLevel, VcDirectLevel,
    VcBandLevel1, VcBandLevelLast = VcBandLevel1 + kNumVocoderBands - 1,
    VcBandPan1, VcBandPanLast = VcBandPan1 + kNumVocoderBands - 1,
    Fx1Type, Fx1Ctrl1, Fx1Ctrl2, Fx1Param0, Fx1ParamLast = Fx1Param0 + kMaxFxParams - 1,
    Fx2Type, Fx2Ctrl1, Fx2Ctrl2, Fx2Param0, Fx2ParamLast = Fx2Param0 + kMaxFxParams - 1,
    Count
};
constexpr int kFxBlock = Fx2Type - Fx1Type;
}

namespace G
{
enum Id : int
{
    MasterTune, Transpose, VelocityCurve, Position, KnobMode, Protect, LcdLight, AutoPowerOff,
    MidiChannel, Local, MidiRouting, Clock,
    FilterProgramChange, FilterControlChange, FilterPitchBend, FilterSysEx,
    Midi1Source, Midi2Source, Midi3Source,
    UserScale1, UserScaleLast = UserScale1 + 11,
    Count
};
}

enum VoiceMode { Single, Layer, Split, Multi };
enum AssignMode { Mono1, Mono2, Poly };
enum Osc1Wave { W_Saw, W_Pulse, W_Triangle, W_Sine, W_Formant, W_Noise, W_Pcm, W_AudioIn };
enum Osc1Mod { M_Waveform, M_Cross, M_Unison, M_Vpm };
enum Osc2Mod { O2_Off, O2_Ring, O2_Sync, O2_RingSync };
enum Routing { R_Single, R_Serial, R_Parallel, R_Indiv };
enum WsType { WS_Off, WS_Drive, WS_Decimator, WS_HardClip, WS_OctSaw, WS_MultiTri, WS_MultiSin,
              WS_SubSaw, WS_SubSquare, WS_SubTri, WS_SubSine, WS_LevelBoost };
enum PatchSource { S_Eg1, S_Eg2, S_Eg3, S_Lfo1, S_Lfo2, S_Velocity, S_Bend, S_ModWheel, S_KeyTrack,
                   S_Midi1, S_Midi2, S_Midi3 };
enum PatchDest { D_Pitch, D_Osc2Tune, D_Osc1C1, D_Osc1Level, D_Osc2Level, D_NoiseLevel, D_Filt1Bal,
                 D_Cutoff1, D_Reso1, D_Cutoff2, D_WsDepth, D_Level, D_Pan, D_Lfo1Freq, D_Lfo2Freq,
                 D_Portamento, D_Osc1C2, D_Eg1Int1, D_KeyTrack1, D_Reso2, D_Eg1Int2, D_KeyTrack2,
                 D_Attack1, D_Decay1, D_Sustain1, D_Release1, D_Attack2, D_Decay2, D_Sustain2, D_Release2,
                 D_Attack3, D_Decay3, D_Sustain3, D_Release3, D_PatchInt1, D_Count = D_PatchInt1 + kNumPatches };
enum ArpType { A_Up, A_Down, A_Alt1, A_Alt2, A_Random, A_Trigger };
enum FxType { FX_Off, FX_Compressor, FX_Filter, FX_BandEq, FX_Distortion, FX_Decimator, FX_Delay,
              FX_LcrDelay, FX_PanDelay, FX_ModDelay, FX_TapeEcho, FX_Chorus, FX_Flanger, FX_Vibrato,
              FX_Phaser, FX_Tremolo, FX_RingMod, FX_GrainShifter, FX_Count };

struct Program
{
    std::array<int16_t, kNameLength> name {};   // one ASCII code per display cell
    std::array<int16_t, P::Count> common {};
    std::array<std::array<int16_t, T::Count>, 2> timbre {};
};

struct Global
{
    std::array<int16_t, G::Count> v {};
};

constexpr int programIndex (int bank, int genre, int category) { return bank * 64 + genre * 8 + category; }
}
