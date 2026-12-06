#include "Menu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace xl
{
const char* const kSyncNotes[] = { "8/1", "4/1", "2/1", "1/1", "3/4", "1/2", "3/8", "1/3", "1/4", "3/16", "1/6",
                                   "1/8", "1/12", "1/16", "1/24", "1/32", "1/64" };
const double kSyncNoteBeats[] = { 32, 16, 8, 4, 3, 2, 1.5, 4.0 / 3, 1, 0.75, 2.0 / 3, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125, 0.0625 };
// The manual gives only the ends of this list (1/64…1/1); the steps between are a guess.
const char* const kDelayNotes[] = { "1/64", "1/32", "1/24", "1/16", "1/12", "3/32", "1/8", "1/6", "3/16", "1/4",
                                    "1/3", "3/8", "1/2", "3/4", "1/1" };
const double kDelayNoteBeats[] = { 0.0625, 0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1, 4.0 / 3, 1.5, 2, 3, 4 };
const char* const kArpResolutions[] = { "1/32", "1/24", "1/16", "1/12", "1/8", "1/6", "1/4", "1/2", "1/1" };
const double kArpResolutionBeats[] = { 0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.5, 2.0 / 3, 1, 2, 4 };

namespace
{
const char* const kOffOn[] = { "OFF", "ON" };
const char* const kDisableEnable[] = { "DISABLE", "ENABLE" };
const char* const kNoYes[] = { "NO", "YES" };
const char* const kVoiceModes[] = { "SINGLE", "LAYER", "SPLIT", "MULTI" };
const char* const kAssignModes[] = { "MONO1", "MONO2", "POLY" };
const char* const kScales[] = { "EQUAL", "MAJOR", "MINOR", "ARABIC", "PYTHA", "WERCK", "KIRN", "SLENDRO", "PELOG", "USER" };
const char* const kKeys[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char* const kChannels[] = { "GLOBAL", "01", "02", "03", "04", "05", "06", "07", "08", "09", "10", "11", "12",
                                  "13", "14", "15", "16" };
const char* const kUnisonModes[] = { "OFF", "2 VOICE", "3 VOICE", "4 VOICE" };
const char* const kOsc1Waves[] = { "SAW", "PULSE", "TRIANGLE", "SINE", "FORMANT", "NOISE", "PCM/DWGS", "AUDIO IN" };
const char* const kOsc1Mods[] = { "WAVEFORM", "CROSS", "UNISON", "VPM" };
const char* const kOsc2Waves[] = { "SAW", "PULSE", "TRIANGLE", "SINE" };
const char* const kOsc2Mods[] = { "OFF", "RING", "SYNC", "RNG.SYNC" };
const char* const kRoutings[] = { "SINGLE", "SERIAL", "PARALLEL", "INDIV" };
const char* const kFilter2Types[] = { "LPF", "HPF", "BPF" };
const char* const kWsTypes[] = { "OFF", "DRIVE", "DECIMATR", "HARD.CLIP", "OCT SAW", "MULTI.TRI", "MULTI.SIN",
                                 "SB.OSC.SAW", "SB.OSC.SQU", "SB.OSC.TRI", "SB.OSC.SIN", "LVLBOOST" };
const char* const kWsPositions[] = { "PRE FILT1", "PRE AMP" };
const char* const kLfo1Waves[] = { "SAW", "SQUARE", "TRIANGLE", "S&H", "RANDOM" };
const char* const kLfo2Waves[] = { "SAW", "SQUARE+", "SINE", "S&H", "RANDOM" };
const char* const kLfoKeySyncs[] = { "OFF", "TIMBRE", "VOICE" };
const char* const kPatchSources[] = { "EG1", "EG2", "EG3", "LFO1", "LFO2", "VELOCITY", "P.BEND", "MOD.WHEEL",
                                      "KEY TRK", "MIDI1", "MIDI2", "MIDI3" };
const char* const kPatchDests[] = {
    "PITCH", "OSC2.TUNE", "OSC1 C1", "OSC1 LVL", "OSC2 LVL", "NOISE.LVL", "FILT1.BAL", "CUTOFF1", "RESO1", "CUTOFF2",
    "WS DEPTH", "LEVEL", "PANPOT", "LFO1.FREQ", "LFO2.FREQ", "PORTMNTO", "OSC1 C2", "EG1 INT1", "KEY TRK1", "RESO2",
    "EG1 INT2", "KEY TRK2", "ATTACK1", "DECAY1", "SUSTAIN1", "RELEASE1", "ATTACK2", "DECAY2", "SUSTAIN2", "RELEASE2",
    "ATTACK3", "DECAY3", "SUSTAIN3", "RELEASE3", "P.INT1", "P.INT2", "P.INT3", "P.INT4", "P.INT5", "P.INT6" };
const char* const kArpAssigns[] = { "TIMBRE1", "TIMBRE2", "TMBR1+2" };
const char* const kArpTypes[] = { "UP", "DOWN", "ALT1", "ALT2", "RANDOM", "TRIGGER" };
const char* const kVcSources[] = { "INPUT", "TIMBRE2" };
const char* const kVelocityCurves[] = { "1", "2", "3", "4", "5", "6", "7", "8", "CONST127" };
const char* const kPositions[] = { "POST KBD", "PRE TG" };
const char* const kKnobModes[] = { "JUMP", "CATCH" };
const char* const kLcdLights[] = { "OFF", "AUTO", "ON" };
const char* const kAutoPower[] = { "DISABLE", "4 HOURS" };
const char* const kMidiRoutings[] = { "MIDI+USB", "USB", "MIDI" };
const char* const kClocks[] = { "AUTO", "INTERNAL", "EXT USB", "EXT MIDI" };
const char* const kDumpKinds[] = { "1 PROG", "ALL PROG", "GLOBAL", "ALL DATA" };
const char* const kTimbres[] = { "TIMBRE1", "TIMBRE2" };

// P.BEND, A.TOUCH, #001…#119, then the five bipolar controllers. The manual
// gives the ends of this list and its factory values; the order between is inferred.
constexpr int kMidiSourceCount = 2 + 119 + 5;
const char* const* midiSourceNames()
{
    static char storage[kMidiSourceCount][8];
    static const char* names[kMidiSourceCount];
    if (names[0] == nullptr)
    {
        names[0] = "P.BEND";
        names[1] = "A.TOUCH";
        for (int cc = 1; cc <= 119; ++cc)
        {
            std::snprintf (storage[cc + 1], 8, "#%03d", cc);
            names[cc + 1] = storage[cc + 1];
        }
        const int bipolarCcs[] = { 16, 17, 19, 20, 21 };
        for (int i = 0; i < 5; ++i)
        {
            std::snprintf (storage[121 + i], 8, "#%03d+/-", bipolarCcs[i]);
            names[121 + i] = storage[121 + i];
        }
    }
    return names;
}

const char* const kKnobTargets[] = {
    "------", "PORTMNTO", "OSC1 C1", "OSC1 C2", "OSC2.SEMI", "OSC2.TUNE", "OSC1 LVL", "OSC2 LVL", "NOISE.LVL",
    "CUTOFF1", "RESO1", "FILT1.BAL", "EG1 INT1", "CUTOFF2", "RESO2", "EG1 INT2", "LEVEL", "PANPOT", "WS DEPTH",
    "ATTACK1", "DECAY1", "SUSTAIN1", "RELEASE1", "ATTACK2", "DECAY2", "SUSTAIN2", "RELEASE2", "LFO1.FREQ",
    "LFO2.FREQ", "P.INT1", "P.INT2", "P.INT3", "P.INT4", "P.INT5", "P.INT6", "HI.EQ.GAIN", "LO.EQ.GAIN", "FX1 D/W",
    "FX1.CTRL1", "FX1.CTRL2", "FX2 D/W", "FX2.CTRL1", "FX2.CTRL2", "GATE.TIME", "OCT.RANGE", "ARP.SWING",
    "VC T1.LVL", "VC T2.LVL", "VC.HPF.LVL", "VC.FC.OFST", "VC RESO", "VC.EF.SENS", "VC.FC.MINT", "VC.DIR.LVL",
    "VC LEVEL" };
constexpr int kKnobTargetCount = static_cast<int> (std::size (kKnobTargets));

// Timbre-scope knob targets, in kKnobTargets order from PORTMNTO to LO.EQ.GAIN.
constexpr int kTimbreTargets[] = {
    T::Portamento, T::Osc1C1, T::Osc1C2, T::Osc2Semi, T::Osc2Tune, T::Osc1Level, T::Osc2Level, T::NoiseLevel,
    T::Cutoff1, T::Reso1, T::TypeBal, T::Eg1Int1, T::Cutoff2, T::Reso2, T::Eg1Int2, T::Level, T::Pan, T::WsDepth,
    T::Eg1Attack, T::Eg1Decay, T::Eg1Sustain, T::Eg1Release, T::Eg2Attack, T::Eg2Decay, T::Eg2Sustain, T::Eg2Release,
    T::Lfo1Freq, T::Lfo2Freq, T::Patch1Int, T::Patch1Int + 3, T::Patch1Int + 6, T::Patch1Int + 9, T::Patch1Int + 12,
    T::Patch1Int + 15, T::EqHiGain, T::EqLoGain };
constexpr int kFirstFxTarget = 1 + static_cast<int> (std::size (kTimbreTargets));
constexpr int kCommonTargets[] = { P::ArpGate, P::ArpOctRange, P::ArpSwing, P::VcTimbre1Level, P::VcInput2Level,
                                   P::VcHpfLevel, P::VcFcOffset, P::VcReso, P::VcEfSens, P::VcFcModInt,
                                   P::VcDirectLevel, P::VcLevel };

// Starting values are guesses throughout: the manual has no table of what
// INIT.PROG loads.
ParamDef makeTimbreDef (int id)
{
    if (id >= T::Patch1Source && id <= T::PatchLast)
    {
        switch ((id - T::Patch1Source) % 3)
        {
            case 0: return { "SOURCE", 0, 11, S_Lfo1 + (id - T::Patch1Source) / 3 % 2, Fmt::List, kPatchSources };
            case 1: return { "DEST", 0, D_Count - 1, D_Pitch, Fmt::List, kPatchDests };
            default: return { "INTENSTY", -63, 63, 0, Fmt::Signed };
        }
    }
    switch (id)
    {
        case T::Assign: return { "ASSIGN", 0, 2, Poly, Fmt::List, kAssignModes };
        case T::Knob1: return { "ASSIGN1", 0, kKnobTargetCount - 1, 1, Fmt::List, kKnobTargets };
        case T::Knob2: return { "ASSIGN2", 0, kKnobTargetCount - 1, 2, Fmt::List, kKnobTargets };
        case T::Knob3: return { "ASSIGN3", 0, kKnobTargetCount - 1, 3, Fmt::List, kKnobTargets };
        case T::UnisonMode: return { "MODE", 0, 3, 0, Fmt::List, kUnisonModes };
        case T::UnisonDetune: return { "DETUNE", 0, 99, 10, Fmt::Plain };
        case T::UnisonSpread: return { "SPREAD", 0, 127, 0 };
        case T::AnalogTune: return { "ANLG.TUNE", 0, 127, 10 };
        case T::Transpose: return { "TRANSPOS", -48, 48, 0, Fmt::Signed };
        case T::Detune: return { "DETUNE", -50, 50, 0, Fmt::Signed };
        case T::VibratoInt: return { "VIB INT", -2400, 2400, 10, Fmt::Signed };
        case T::BendRange: return { "P.BEND", -12, 12, 2, Fmt::Signed };
        case T::Portamento: return { "PORTMNTO", 0, 127, 0 };
        case T::Osc1Wave: return { "WAVE", 0, 7, W_Saw, Fmt::List, kOsc1Waves };
        case T::Osc1Mod: return { "OSC MOD", 0, 3, M_Waveform, Fmt::List, kOsc1Mods };
        case T::Osc1C1: return { "OSC1.C1", 0, 127, 0 };
        case T::Osc1C2: return { "OSC1.C2", 0, 127, 0 };
        case T::Osc2Wave: return { "WAVE", 0, 3, 0, Fmt::List, kOsc2Waves };
        case T::Osc2Mod: return { "OSC MOD", 0, 3, 0, Fmt::List, kOsc2Mods };
        case T::Osc2Semi: return { "SEMITONE", -24, 24, 0, Fmt::Signed };
        case T::Osc2Tune: return { "TUNE", -63, 63, 0, Fmt::Signed };
        case T::Osc1Level: return { "OSC1 LVL", 0, 127, 127 };
        case T::Osc2Level: return { "OSC2 LVL", 0, 127, 0 };
        case T::NoiseLevel: return { "NOISE.LVL", 0, 127, 0 };
        case T::PunchLevel: return { "PUNCH.LVL", 0, 127, 0 };
        case T::Cutoff1: return { "CUTOFF", 0, 127, 127 };
        case T::Reso1: return { "RESO", 0, 127, 20 };
        case T::TypeBal: return { "TYPE BAL", 0, 127, 0, Fmt::TypeBalance };
        case T::Routing: return { "ROUTING", 0, 3, R_Single, Fmt::List, kRoutings };
        case T::Eg1Int1: return { "EG1 INT", -63, 63, 0, Fmt::Signed };
        case T::KeyTrack1: return { "KEY TRK", -200, 200, 0, Fmt::Hundredths };
        case T::VelSens1: return { "VEL SENS", -63, 63, 0, Fmt::Signed };
        case T::Cutoff2: return { "CUTOFF", 0, 127, 127 };
        case T::Reso2: return { "RESO", 0, 127, 20 };
        case T::Type2: return { "TYPE", 0, 2, 0, Fmt::List, kFilter2Types };
        case T::Eg1Int2: return { "EG1 INT", -63, 63, 0, Fmt::Signed };
        case T::KeyTrack2: return { "KEY TRK", -200, 200, 0, Fmt::Hundredths };
        case T::VelSens2: return { "VEL SENS", -63, 63, 0, Fmt::Signed };
        case T::Level: return { "LEVEL", 0, 127, 127 };
        case T::Pan: return { "PANPOT", -63, 63, 0, Fmt::Pan };
        case T::AmpKeyTrack: return { "KEY TRK", -63, 63, 0, Fmt::Signed };
        case T::WsType: return { "TYPE", 0, 11, WS_Off, Fmt::List, kWsTypes };
        case T::WsPosition: return { "POSITION", 0, 1, 0, Fmt::List, kWsPositions };
        case T::WsDepth: return { "WS DEPTH", 0, 127, 0 };
        case T::Eg1Attack: case T::Eg2Attack: case T::Eg3Attack: return { "ATTACK", 0, 127, 0 };
        case T::Eg1Decay: case T::Eg2Decay: case T::Eg3Decay: return { "DECAY", 0, 127, 64 };
        case T::Eg1Sustain: case T::Eg3Sustain: return { "SUSTAIN", 0, 127, 64 };
        case T::Eg2Sustain: return { "SUSTAIN", 0, 127, 127 };
        case T::Eg1Release: case T::Eg2Release: case T::Eg3Release: return { "RELEASE", 0, 127, 10 };
        case T::Eg1Vel: case T::Eg2Vel: case T::Eg3Vel: return { "VEL INT", -63, 63, 0, Fmt::Signed };
        case T::Lfo1Wave: return { "WAVE", 0, 4, 2, Fmt::List, kLfo1Waves };
        case T::Lfo2Wave: return { "WAVE", 0, 4, 2, Fmt::List, kLfo2Waves };
        case T::Lfo1KeySync: case T::Lfo2KeySync: return { "KEY SYNC", 0, 2, 0, Fmt::List, kLfoKeySyncs };
        case T::Lfo1BpmSync: case T::Lfo2BpmSync: return { "BPM SYNC", 0, 1, 0, Fmt::List, kOffOn };
        case T::Lfo1Freq: return { "FREQ", 0, kLfoFreqSteps, 640, Fmt::LfoHz };
        case T::Lfo2Freq: return { "FREQ", 0, kLfoFreqSteps, 700, Fmt::LfoHz };
        case T::Lfo1Note: case T::Lfo2Note: return { "SYNC.NOTE", 0, 16, 8, Fmt::List, kSyncNotes };
        case T::EqLoFreq: return { "LO FREQ", 0, 60, 39, Fmt::LogHz, nullptr, 20.0f, 1000.0f };
        case T::EqLoGain: return { "LO GAIN", -30, 30, 0, Fmt::HalfDb };
        case T::EqHiFreq: return { "HI FREQ", 0, 60, 36, Fmt::LogHz, nullptr, 1000.0f, 20000.0f };
        case T::EqHiGain: return { "HI GAIN", -30, 30, 0, Fmt::HalfDb };
        default: return { "?", 0, 127, 0 };
    }
}

ParamDef makeCommonDef (int id)
{
    static char bandNames[2 * kNumVocoderBands][8];
    if (id >= P::ArpStep1 && id <= P::ArpStepLast) return { "TRIGGER", 0, 1, 1, Fmt::Step };
    if (id >= P::VcBandLevel1 && id <= P::VcBandLevelLast)
    {
        auto* name = bandNames[id - P::VcBandLevel1];
        std::snprintf (name, 8, "LEVEL%d", id - P::VcBandLevel1 + 1);
        return { name, 0, 127, 127 };
    }
    if (id >= P::VcBandPan1 && id <= P::VcBandPanLast)
    {
        auto* name = bandNames[kNumVocoderBands + id - P::VcBandPan1];
        std::snprintf (name, 8, "PAN%d", id - P::VcBandPan1 + 1);
        return { name, -63, 63, 0, Fmt::Pan };
    }
    switch (id)
    {
        case P::VoiceMode: return { "VOIC.MODE", 0, 3, Single, Fmt::List, kVoiceModes };
        case P::SplitKey: return { "SPLIT.KEY", 0, 127, 60, Fmt::Note };
        case P::Timbre2Channel: return { "T2MIDI.CH", 0, 16, 0, Fmt::List, kChannels };
        case P::Scale: return { "SCALE", 0, 9, 0, Fmt::List, kScales };
        case P::ScaleKey: return { "SCALE.KEY", 0, 11, 0, Fmt::List, kKeys };
        case P::ArpOn: return { "ARP ON", 0, 1, 0, Fmt::List, kOffOn };
        case P::Octave: return { "OCTAVE", -3, 3, 0, Fmt::Signed };
        case P::VocoderOn: return { "VOCODER", 0, 1, 0, Fmt::List, kOffOn };
        case P::ArpAssign: return { "ASSIGN", 0, 2, 2, Fmt::List, kArpAssigns };
        case P::ArpType: return { "TYPE", 0, 5, A_Up, Fmt::List, kArpTypes };
        case P::ArpLatch: return { "LATCH", 0, 1, 0, Fmt::List, kOffOn };
        case P::ArpOctRange: return { "OCT.RANGE", 1, 4, 1, Fmt::Plain };
        case P::ArpLastStep: return { "LAST.STEP", 1, 8, 8, Fmt::Plain };
        case P::ArpGate: return { "GATE.TIME", 0, 100, 80, Fmt::Percent };
        case P::ArpSwing: return { "SWING", -100, 100, 0, Fmt::SignedPercent };
        case P::ArpResolution: return { "RESOLUTN", 0, 8, 2, Fmt::List, kArpResolutions };
        case P::ArpKeySync: return { "KEY SYNC", 0, 1, 1, Fmt::List, kOffOn };
        case P::VcTimbre1Level: return { "TMBR1.LVL", 0, 127, 127 };
        case P::VcInput2Level: return { "INPUT2.LVL", 0, 127, 0 };
        case P::VcSource: return { "SOURCE", 0, 1, 0, Fmt::List, kVcSources };
        case P::VcGateSens: return { "GATE.SENS", 0, 127, 30 };
        case P::VcThreshold: return { "THRESHLD", 0, 127, 0 };
        case P::VcHpfGate: return { "HPF GATE", 0, 1, 1, Fmt::List, kDisableEnable };
        case P::VcHpfLevel: return { "HPF LVL", 0, 127, 20 };
        case P::VcFormantShift: return { "FRMNT.SFT", -2, 2, 0, Fmt::Signed };
        case P::VcFcOffset: return { "FC.OFFSET", -63, 63, 0, Fmt::Signed };
        case P::VcReso: return { "RESO", 0, 127, 40 };
        case P::VcFcModSource: return { "FC.MOD.SRC", 0, 11, S_ModWheel, Fmt::List, kPatchSources };
        case P::VcFcModInt: return { "FC.MOD.INT", -63, 63, 0, Fmt::Signed };
        case P::VcEfSens: return { "EF.SENS", 0, 127, 20 };
        case P::VcLevel: return { "VC LEVEL", 0, 127, 127 };
        case P::VcDirectLevel: return { "DIRCT.LVL", 0, 127, 0 };
        default: return { "?", 0, 127, 0 };
    }
}

ParamDef makeGlobalDef (int id)
{
    if (id >= G::UserScale1 && id <= G::UserScaleLast) return { kKeys[id - G::UserScale1], -63, 63, 0, Fmt::Cents };
    switch (id)
    {
        case G::MasterTune: return { "MST TUNE", 4300, 4500, 4400, Fmt::MasterTune };
        case G::Transpose: return { "TRANSPOS", -12, 12, 0, Fmt::Signed };
        case G::VelocityCurve: return { "VEL.CURVE", 0, 8, 3, Fmt::List, kVelocityCurves };
        case G::Position: return { "POSITION", 0, 1, 0, Fmt::List, kPositions };
        case G::KnobMode: return { "KNOB.MODE", 0, 1, 0, Fmt::List, kKnobModes };
        case G::Protect: return { "PROTECT", 0, 1, 0, Fmt::List, kOffOn };
        case G::LcdLight: return { "LCD.LIGHT", 0, 2, 2, Fmt::List, kLcdLights };
        case G::AutoPowerOff: return { "A.PWR.OFF", 0, 1, 1, Fmt::List, kAutoPower };
        case G::MidiChannel: return { "MIDI CH", 1, 16, 1, Fmt::List, kChannels };
        case G::Local: return { "LOCAL", 0, 1, 1, Fmt::List, kOffOn };
        case G::MidiRouting: return { "ROUTING", 0, 2, 0, Fmt::List, kMidiRoutings };
        case G::Clock: return { "CLOCK", 0, 3, 0, Fmt::List, kClocks };
        case G::FilterProgramChange: return { "PROG CHG", 0, 1, 1, Fmt::List, kDisableEnable };
        case G::FilterControlChange: return { "CTRL CHG", 0, 1, 1, Fmt::List, kDisableEnable };
        case G::FilterPitchBend: return { "P.BEND", 0, 1, 1, Fmt::List, kDisableEnable };
        case G::FilterSysEx: return { "SYS EX", 0, 1, 0, Fmt::List, kDisableEnable };
        case G::Midi1Source: return { "MIDI1.SRC", 0, kMidiSourceCount - 1, 17, Fmt::List, midiSourceNames() };
        case G::Midi2Source: return { "MIDI2.SRC", 0, kMidiSourceCount - 1, 3, Fmt::List, midiSourceNames() };
        case G::Midi3Source: return { "MIDI3.SRC", 0, kMidiSourceCount - 1, 1, Fmt::List, midiSourceNames() };
        default: return { "?", 0, 127, 0 };
    }
}

template <size_t N, ParamDef (*Make) (int)>
const ParamDef& cachedDef (int id)
{
    static const auto table = []
    {
        std::array<ParamDef, N> defs;
        for (size_t i = 0; i < N; ++i) defs[i] = Make (static_cast<int> (i));
        return defs;
    }();
    return table[static_cast<size_t> (std::clamp (id, 0, static_cast<int> (N) - 1))];
}

Item itemFrom (const ParamDef& def, int16_t* value)
{
    Item item;
    std::snprintf (item.name, sizeof (item.name), "%s", def.name);
    item.value = value;
    item.min = def.min;
    item.max = def.max;
    item.fmt = def.fmt;
    item.list = def.list;
    item.lo = def.lo;
    item.hi = def.hi;
    return item;
}

Item timbreItem (EditContext& ctx, int id)
{
    auto& values = ctx.program.timbre[static_cast<size_t> (ctx.timbre)];
    auto item = itemFrom (timbreDef (id), &values[static_cast<size_t> (id)]);
    if (id != T::Osc1C1 && id != T::Osc1C2) return item;

    // OSC1's two controls are renamed and re-ranged by its wave and modulation.
    const bool first = id == T::Osc1C1;
    const int wave = values[T::Osc1Wave];
    const int mod = wave <= W_Sine ? values[T::Osc1Mod] : int { M_Waveform };
    auto rename = [&item] (const char* name, int min, int max, Fmt fmt)
    {
        std::snprintf (item.name, sizeof (item.name), "%s", name);
        item.min = min;
        item.max = max;
        item.fmt = fmt;
    };
    if (mod == M_Cross) rename (first ? "MOD.DPT" : "LFO1.MD", 0, 127, Fmt::Number);
    else if (mod == M_Unison) rename (first ? "DETUNE" : "PHASE", 0, 127, Fmt::Number);
    else if (mod == M_Vpm) { if (first) rename ("MOD.DPT", 0, 127, Fmt::Number); else rename ("HRMNIC", 1, 32, Fmt::Number); }
    else if (wave == W_Formant) { if (first) rename ("FMT.WDT", 0, 127, Fmt::Number); else rename ("FMT.SFT", -63, 63, Fmt::Signed); }
    else if (wave == W_Noise) { if (first) rename ("RESO", 0, 127, Fmt::Number); else rename ("BAL", -63, 63, Fmt::Balance); }
    else if (wave == W_Pcm) { if (first) rename ("---", 0, 0, Fmt::Number); else rename ("WAV.SEL", 1, 64, Fmt::Number); }
    else if (wave == W_AudioIn) { if (first) rename ("GAIN", -63, 63, Fmt::Signed); else rename ("---", 0, 0, Fmt::Number); }
    else if (first) rename (wave == W_Pulse ? "PLS.WDT" : wave == W_Sine ? "WAV.SHP" : "WAVFRM", 0, 127, Fmt::Number);
    else rename ("LFO1.MD", 0, 127, Fmt::Number);
    return item;
}

Item commonItem (EditContext& ctx, int id) { return itemFrom (commonDef (id), &ctx.program.common[static_cast<size_t> (id)]); }
Item globalItem (EditContext& ctx, int id) { return itemFrom (globalDef (id), &ctx.global.v[static_cast<size_t> (id)]); }

Item fxItem (EditContext& ctx, int slot, int param)
{
    auto* block = fxBlock (ctx.program, slot);
    const auto& def = fxType (block[0]).params[static_cast<size_t> (param)];
    return itemFrom ({ def.name, def.min, def.max, def.initial, def.fmt, def.list, def.lo, def.hi }, block + 3 + param);
}

bool fxParamVisible (const Program& program, int slot, int param)
{
    const auto* block = fxBlock (program, slot);
    const auto& def = fxType (block[0]).params[static_cast<size_t> (param)];
    return def.visibleIfParam < 0 || block[3 + def.visibleIfParam] == def.visibleIfValue;
}

void buildFxPage (EditContext& ctx, int slot, std::vector<Item>& out)
{
    static const char* typeNames[FX_Count];
    static const char* ctrlNames[FX_Count][kMaxFxParams];
    for (int t = 0; t < FX_Count; ++t)
    {
        typeNames[t] = fxType (t).name;
        for (size_t p = 0; p < fxType (t).params.size(); ++p) ctrlNames[t][p] = fxType (t).params[p].name;
    }
    auto* block = fxBlock (ctx.program, slot);
    const int type = block[0];
    const int count = static_cast<int> (fxType (type).params.size());
    out.push_back (itemFrom ({ "FX.TYPE", 0, FX_Count - 1, 0, Fmt::List, typeNames }, block));
    if (type == FX_Off) return;
    out.push_back (itemFrom ({ "CTRL-1", 1, count - 1, 1, Fmt::List, ctrlNames[type] }, block + 1));
    out.push_back (itemFrom ({ "CTRL-2", 1, count - 1, 1, Fmt::List, ctrlNames[type] }, block + 2));
    for (int p = 0; p < count; ++p)
        if (fxParamVisible (ctx.program, slot, p)) out.push_back (fxItem (ctx, slot, p));
}

void addTimbreItems (EditContext& ctx, std::vector<Item>& out, std::initializer_list<int> ids)
{
    for (int id : ids) out.push_back (timbreItem (ctx, id));
}

void addCommonItems (EditContext& ctx, std::vector<Item>& out, std::initializer_list<int> ids)
{
    for (int id : ids) out.push_back (commonItem (ctx, id));
}

void addGlobalItems (EditContext& ctx, std::vector<Item>& out, std::initializer_list<int> ids)
{
    for (int id : ids) out.push_back (globalItem (ctx, id));
}

void addLfoItems (EditContext& ctx, std::vector<Item>& out, int wave)
{
    const bool synced = ctx.program.timbre[static_cast<size_t> (ctx.timbre)][static_cast<size_t> (wave + 2)] != 0;
    addTimbreItems (ctx, out, { wave, wave + 1, wave + 2, synced ? wave + 4 : wave + 3 });
}

const char* noteName (int note, char* buffer, size_t size)
{
    std::snprintf (buffer, size, "%s%d", kKeys[note % 12], note / 12 - 1);
    return buffer;
}
}

const ParamDef& timbreDef (int id) { return cachedDef<T::Count, makeTimbreDef> (id); }
const ParamDef& commonDef (int id) { return cachedDef<P::Count, makeCommonDef> (id); }
const ParamDef& globalDef (int id) { return cachedDef<G::Count, makeGlobalDef> (id); }

const char* pageName (Page page)
{
    static const char* const names[] = {
        "NAME", "COMMON", "KNOB", "UNISON", "PITCH", "OSC1", "OSC2", "MIXER", "FILTER1", "FILTER2", "AMP", "DRIVE/WS",
        "EG1", "EG2", "EG3", "LFO1", "LFO2", "PATCH1", "PATCH2", "PATCH3", "PATCH4", "PATCH5", "PATCH6", "EQ",
        "MST FX1", "MST FX2", "ARP", "ARP.STEP", "INIT.PROG", "COPY.TMBR",
        "VC CARRI", "VC MOD", "VC FILT", "VC AMP", "VC BAND",
        "GLOBAL", "MIDI", "MIDI FLT", "MIDI.CTRL", "USR.SCALE", "MIDI.DUMP", "PRELOAD" };
    return names[static_cast<int> (page)];
}

bool pageIsGlobal (Page page) { return page >= Page::Global; }

bool pageVisible (Page page, const Program& program, int timbre)
{
    if (page == Page::Filter2) return program.timbre[static_cast<size_t> (timbre)][T::Routing] != R_Single;
    if (page >= Page::VcCarrier && page <= Page::VcBand) return program.common[P::VocoderOn] != 0;
    return true;
}

std::vector<Page> visiblePages (const Program& program, int timbre)
{
    std::vector<Page> pages;
    for (int p = 0; p < static_cast<int> (Page::Count); ++p)
        if (pageVisible (static_cast<Page> (p), program, timbre)) pages.push_back (static_cast<Page> (p));
    return pages;
}

void buildPage (Page page, EditContext& ctx, std::vector<Item>& out)
{
    out.clear();
    const auto& timbre = ctx.program.timbre[static_cast<size_t> (ctx.timbre)];
    switch (page)
    {
        case Page::Name:
            for (int i = 0; i < kNameLength; ++i)
            {
                // The manual does not print the character set; printable ASCII is assumed.
                auto item = itemFrom ({ "NAME", 32, 122, 32, Fmt::Character }, &ctx.program.name[static_cast<size_t> (i)]);
                item.kind = ItemKind::NameChar;
                item.index = i;
                out.push_back (item);
            }
            break;
        case Page::Common:
        {
            const int mode = ctx.program.common[P::VoiceMode];
            out.push_back (commonItem (ctx, P::VoiceMode));
            if (mode == Split) out.push_back (commonItem (ctx, P::SplitKey));
            if (mode == Layer || mode == Multi) out.push_back (commonItem (ctx, P::Timbre2Channel));
            out.push_back (timbreItem (ctx, T::Assign));
            addCommonItems (ctx, out, { P::Scale, P::ScaleKey });
            break;
        }
        case Page::Knob: addTimbreItems (ctx, out, { T::Knob1, T::Knob2, T::Knob3 }); break;
        case Page::Unison:
            out.push_back (timbreItem (ctx, T::UnisonMode));
            if (timbre[T::UnisonMode] != 0) addTimbreItems (ctx, out, { T::UnisonDetune, T::UnisonSpread });
            break;
        case Page::Pitch:
            addTimbreItems (ctx, out, { T::AnalogTune, T::Transpose, T::Detune, T::VibratoInt, T::BendRange, T::Portamento });
            break;
        case Page::Osc1: addTimbreItems (ctx, out, { T::Osc1Wave, T::Osc1Mod, T::Osc1C1, T::Osc1C2 }); break;
        case Page::Osc2: addTimbreItems (ctx, out, { T::Osc2Wave, T::Osc2Mod, T::Osc2Semi, T::Osc2Tune }); break;
        case Page::Mixer: addTimbreItems (ctx, out, { T::Osc1Level, T::Osc2Level, T::NoiseLevel, T::PunchLevel }); break;
        case Page::Filter1:
            addTimbreItems (ctx, out, { T::Cutoff1, T::Reso1, T::TypeBal, T::Routing, T::Eg1Int1, T::KeyTrack1, T::VelSens1 });
            break;
        case Page::Filter2:
            addTimbreItems (ctx, out, { T::Cutoff2, T::Reso2, T::Type2, T::Eg1Int2, T::KeyTrack2, T::VelSens2 });
            break;
        case Page::Amp: addTimbreItems (ctx, out, { T::Level, T::Pan, T::AmpKeyTrack }); break;
        case Page::DriveWs: addTimbreItems (ctx, out, { T::WsType, T::WsPosition, T::WsDepth }); break;
        case Page::Eg1: addTimbreItems (ctx, out, { T::Eg1Attack, T::Eg1Decay, T::Eg1Sustain, T::Eg1Release, T::Eg1Vel }); break;
        case Page::Eg2: addTimbreItems (ctx, out, { T::Eg2Attack, T::Eg2Decay, T::Eg2Sustain, T::Eg2Release, T::Eg2Vel }); break;
        case Page::Eg3: addTimbreItems (ctx, out, { T::Eg3Attack, T::Eg3Decay, T::Eg3Sustain, T::Eg3Release, T::Eg3Vel }); break;
        case Page::Lfo1: addLfoItems (ctx, out, T::Lfo1Wave); break;
        case Page::Lfo2: addLfoItems (ctx, out, T::Lfo2Wave); break;
        case Page::Patch1: case Page::Patch2: case Page::Patch3: case Page::Patch4: case Page::Patch5: case Page::Patch6:
        {
            const int first = T::Patch1Source + 3 * (static_cast<int> (page) - static_cast<int> (Page::Patch1));
            addTimbreItems (ctx, out, { first, first + 1, first + 2 });
            break;
        }
        case Page::Eq: addTimbreItems (ctx, out, { T::EqLoFreq, T::EqLoGain, T::EqHiFreq, T::EqHiGain }); break;
        case Page::MstFx1: buildFxPage (ctx, 0, out); break;
        case Page::MstFx2: buildFxPage (ctx, 1, out); break;
        case Page::Arp:
            addCommonItems (ctx, out, { P::ArpAssign, P::ArpType, P::ArpLatch, P::ArpOctRange, P::ArpLastStep, P::ArpGate,
                                        P::ArpSwing, P::ArpResolution, P::ArpKeySync });
            break;
        case Page::ArpStep:
            for (int i = 0; i < kNumArpSteps; ++i)
            {
                auto item = commonItem (ctx, P::ArpStep1 + i);
                item.kind = ItemKind::ArpStep;
                item.index = i;
                out.push_back (item);
            }
            break;
        case Page::InitProgram:
        {
            auto item = itemFrom ({ "SURE Y/N", 0, 1, 0, Fmt::List, kNoYes }, &ctx.utility.confirm);
            item.kind = ItemKind::Confirm;
            out.push_back (item);
            break;
        }
        case Page::CopyTimbre:
        {
            auto source = itemFrom ({ "COPY.TMBR", 0, kNumPrograms - 1, 0, Fmt::Plain }, &ctx.utility.copyProgram);
            source.kind = ItemKind::CopyProgram;
            out.push_back (source);
            auto which = itemFrom ({ "COPY.TMBR", 0, 1, 0, Fmt::List, kTimbres }, &ctx.utility.copyTimbre);
            which.kind = ItemKind::CopyTimbre;
            out.push_back (which);
            break;
        }
        case Page::VcCarrier: addCommonItems (ctx, out, { P::VcTimbre1Level, P::VcInput2Level }); break;
        case Page::VcMod: addCommonItems (ctx, out, { P::VcSource, P::VcGateSens, P::VcThreshold, P::VcHpfGate, P::VcHpfLevel }); break;
        case Page::VcFilter:
            addCommonItems (ctx, out, { P::VcFormantShift, P::VcFcOffset, P::VcReso, P::VcFcModSource, P::VcFcModInt, P::VcEfSens });
            break;
        case Page::VcAmp: addCommonItems (ctx, out, { P::VcLevel, P::VcDirectLevel }); break;
        case Page::VcBand:
            for (int i = 0; i < kNumVocoderBands; ++i) out.push_back (commonItem (ctx, P::VcBandLevel1 + i));
            for (int i = 0; i < kNumVocoderBands; ++i) out.push_back (commonItem (ctx, P::VcBandPan1 + i));
            break;
        case Page::Global:
            addGlobalItems (ctx, out, { G::MasterTune, G::Transpose, G::VelocityCurve, G::Position, G::KnobMode, G::Protect,
                                        G::LcdLight, G::AutoPowerOff });
            break;
        case Page::Midi: addGlobalItems (ctx, out, { G::MidiChannel, G::Local, G::MidiRouting, G::Clock }); break;
        case Page::MidiFilter:
            addGlobalItems (ctx, out, { G::FilterProgramChange, G::FilterControlChange, G::FilterPitchBend, G::FilterSysEx });
            break;
        case Page::MidiCtrl: addGlobalItems (ctx, out, { G::Midi1Source, G::Midi2Source, G::Midi3Source }); break;
        case Page::UserScale:
            for (int i = 0; i < 12; ++i) out.push_back (globalItem (ctx, G::UserScale1 + i));
            break;
        case Page::MidiDump: out.push_back (itemFrom ({ "MIDI.DUMP", 0, 3, 0, Fmt::List, kDumpKinds }, &ctx.utility.dumpKind)); break;
        case Page::Preload: out.push_back (itemFrom ({ "PRELOAD", 0, 3, 0, Fmt::List, kDumpKinds }, &ctx.utility.preloadKind)); break;
        case Page::Count: break;
    }
}

int knobTargetCount() { return kKnobTargetCount; }
const char* const* knobTargetNames() { return kKnobTargets; }

bool itemForKnobTarget (int target, EditContext& ctx, Item& out)
{
    if (target <= 0 || target >= kKnobTargetCount) return false;
    const auto& timbre = ctx.program.timbre[static_cast<size_t> (ctx.timbre)];
    if (target < kFirstFxTarget)
    {
        int id = kTimbreTargets[target - 1];
        if (id == T::Lfo1Freq && timbre[T::Lfo1BpmSync] != 0) id = T::Lfo1Note;
        if (id == T::Lfo2Freq && timbre[T::Lfo2BpmSync] != 0) id = T::Lfo2Note;
        out = timbreItem (ctx, id);
    }
    else if (target < kFirstFxTarget + 6)
    {
        const int slot = (target - kFirstFxTarget) / 3;
        const int which = (target - kFirstFxTarget) % 3;
        const auto* block = fxBlock (ctx.program, slot);
        if (block[0] == FX_Off) return false;
        const int count = static_cast<int> (fxType (block[0]).params.size());
        out = fxItem (ctx, slot, which == 0 ? 0 : std::clamp<int> (block[which], 1, count - 1));
    }
    else
    {
        out = commonItem (ctx, kCommonTargets[target - kFirstFxTarget - 6]);
    }
    // A knob shows what it was assigned by the KNOB page's name for it.
    std::snprintf (out.name, sizeof (out.name), "%s", kKnobTargets[target]);
    return true;
}

bool itemForFunctionKnob (int function, int knob, EditContext& ctx, Item& out)
{
    static constexpr int filterRow[] = { T::TypeBal, T::Cutoff1, T::Reso1 };
    static constexpr int ampRow[] = { T::Eg2Attack, T::Eg2Decay, T::Eg2Release };
    static constexpr int effectRow[] = { kFirstFxTarget, kFirstFxTarget + 3, kFirstFxTarget + 1 };
    static constexpr int arpRow[] = { P::ArpType, P::ArpLatch, P::ArpGate };
    const auto k = static_cast<size_t> (knob);
    switch (function)
    {
        case 0: return itemForKnobTarget (ctx.program.timbre[static_cast<size_t> (ctx.timbre)][T::Knob1 + k], ctx, out);
        case 1: out = timbreItem (ctx, filterRow[k]); return true;
        case 2: out = timbreItem (ctx, ampRow[k]); return true;
        case 3: return itemForKnobTarget (effectRow[k], ctx, out);
        case 4: out = commonItem (ctx, arpRow[k]); return true;
        default: return false;
    }
}

double lfoHz (int steps) { return 0.01 * std::pow (10.0, 4.0 * std::clamp (steps, 0, kLfoFreqSteps) / kLfoFreqSteps); }

double logHz (const Item& item, int value)
{
    const double t = item.max > item.min ? static_cast<double> (value - item.min) / (item.max - item.min) : 0.0;
    return item.lo * std::pow (static_cast<double> (item.hi) / item.lo, t);
}

int clampToItem (const Item& item, int value) { return std::clamp (value, item.min, item.max); }

std::string formatValue (const Item& item, int value)
{
    char text[24] = "";
    auto print = [&text] (const char* format, auto... args) { std::snprintf (text, sizeof (text), format, args...); };
    auto printHz = [&print] (double hz, bool suffix)
    {
        if (hz < 999.5) print (suffix ? "%dHZ" : "%04d", static_cast<int> (std::lround (hz)));
        else if (hz < 9995) print (suffix ? "%.2fK" : "%.2f", hz / 1000);
        else print (suffix ? "%.1fK" : "%.1f", hz / 1000);
    };
    switch (item.fmt)
    {
        case Fmt::Number: print ("%03d", value); break;
        case Fmt::Plain: print ("%d", value); break;
        case Fmt::Signed: case Fmt::Cents: print (value == 0 ? " 00" : "%+03d", value); break;
        case Fmt::List: print ("%s", item.list != nullptr ? item.list[value] : "?"); break;
        case Fmt::Note: noteName (value, text, sizeof (text)); break;
        case Fmt::Pan: print (value == 0 ? "CNT" : value < 0 ? "L%02d" : "R%02d", std::abs (value)); break;
        case Fmt::Balance: print (value == 0 ? "CNT" : value < 0 ? "LPF%02d" : "HPF%02d", std::abs (value)); break;
        case Fmt::Hundredths: print ("%+.2f", value / 100.0); break;
        case Fmt::HalfDb: print ("%+.1f", value / 2.0); break;
        case Fmt::LfoHz: { const double hz = lfoHz (value); print (hz < 9.995 ? "%.2f" : "%.1f", hz); break; }
        case Fmt::LogHz: printHz (logHz (item, value), item.lo < 1000 && item.hi > 1000); break;
        case Fmt::DryWet:
            if (value <= 0) print ("DRY");
            else if (value >= 100) print ("WET");
            else print ("%d:%d", 100 - value, value);
            break;
        case Fmt::Percent: print ("%03d%%", value); break;
        case Fmt::SignedPercent: print ("%+04d%%", value); break;
        case Fmt::Tenths: print ("%05.1f", value / 10.0); break;
        case Fmt::Milliseconds: print ("%04d", value); break;
        case Fmt::Degrees: print ("%03d", value); break;
        case Fmt::TenHz: printHz (value * 10.0, true); break;
        case Fmt::MasterTune: print ("%.1f", value / 10.0); break;
        case Fmt::TypeBalance:
            if (value == 0) print ("LPF24");
            else if (value >= 31 && value <= 33) print ("LPF12");
            else if (value >= 63 && value <= 65) print ("HPF");
            else if (value >= 95 && value <= 97) print ("BPF");
            else if (value == 127) print ("THRU");
            else print ("%03d", value);
            break;
        case Fmt::Character: print ("%c", static_cast<char> (value)); break;
        case Fmt::Step: print ("%s", value != 0 ? "O" : "-"); break;
    }
    return text;
}

void valueChanged (EditContext& ctx, const int16_t* changed)
{
    for (int slot = 0; slot < 2; ++slot)
        if (changed == fxBlock (ctx.program, slot)) initFx (ctx.program, slot, *changed);

    auto& timbre = ctx.program.timbre[static_cast<size_t> (ctx.timbre)];
    if (changed == &timbre[T::Osc1Wave] || changed == &timbre[T::Osc1Mod])
        for (int id : { T::Osc1C1, T::Osc1C2 })
        {
            const auto item = timbreItem (ctx, id);
            *item.value = static_cast<int16_t> (clampToItem (item, *item.value));
        }
}
}
