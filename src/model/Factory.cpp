#include "Factory.h"

#include "FxParams.h"
#include "Menu.h"

#include <cstring>
#include <initializer_list>
#include <string_view>
#include <utility>

namespace xl
{
namespace
{
// Bank, genre, category order: A11…A18, A21…, B88. A trailing * marks a
// program stored with the arpeggiator on.
const char* const kNames[kNumPrograms] = {
    "ANALOG", "MG BASS", "WAKELEAD", "TIMELINE*", "TAPE STR", "TAPE FLT", "KROSS FX", "VOC PULS",
    "OB JUMPR", "BAKIN'BS", "ROBOSYNC", "VPM ARP*", "PWM STR", "VOX ORG", "SYN DRUM", "VOC ENS",
    "SYNBRASS", "VELOSLAP", "FUSIONLD", "MINDTRIP*", "WHOO PAD", "SG PIANO", "8BIT GAL", "A FEMALE",
    "DAYNITE", "JAMI BS", "WHEEL LD", "BTRFLYFX", "WARM PAD", "PHASE EP", "DOMIN8OR", "GALAKTIC",
    "SLIP PAD", "SATISFAC", "8VESAW", "BUILDER", "EVOLTION", "M1 ORGAN", "CHORDHIT", "ROBOTVOC",
    "FILLER", "EVILSTEP", "SCARY LD", "MODSWEEP", "BPF PLUS", "RADIATE", "GROWLFX", "DEVILVOX",
    "DUO SIGN", "MS-101", "PHUNKYLD", "TRIPCYCL", "LAGOON", "ICEFIELD", "P6 CHORD", "SPECTMOD",
    "LOFI SYN", "DIRTY", "UNISONSQ", "RHYZMICA*", "MELTYPAD", "SYN CLAV", "JUNGLE*", "V-CHANGE",
    "POLYLINE", "ODDSY BS", "ARPELEON", "Z-FIELD*", "SOLINSTR", "WURLY EP", "INSPACE", "VOC 5TH",
    "SEP WAVE", "SMACK IT", "MG 5THLD", "AMBDRIVE", "MOTHER", "C-PIANO", "SIREN", "AIRY VOC",
    "BRASSENS", "VPM BASS", "POCKETLD", "S&H PAD", "AIRGLASS", "DYNO EP", "ORGCHORD", "A MALE",
    "TIKTOK", "BUT BASS", "FUN LEAD", "TLKVOXER*", "LOW PAD", "PLAYTHAT", "FROM2036", "WISPAVOC",
    "TRANCER", "DEE I EM", "SCREAMLD", "DIGIPUMP*", "FLASHPAD", "ORGAN", "2MANYOSC", "VOC FLNG",
    "SCREAMER", "TECHSTEP", "SCIENCE", "X-STEP*", "BELLY", "TUBULAR", "BITBUG", "VOC WAH",
    "IDM5100", "REV BASS", "EDGE LD", "FLAPPER*", "SWEEPPAD", "DEEPBELL", "ESKAYTWO*", "VOC DWGS",
    "SQ COMP", "KAMELEON", "DA LEAD", "PHAZKIT*", "HIGH STR", "VPM EP", "BOMBDROP", "AUDIO IN",
};

using Settings = std::initializer_list<std::pair<int, int>>;

void setTimbre (Program& program, int timbre, Settings settings)
{
    for (auto [id, value] : settings) program.timbre[static_cast<size_t> (timbre)][static_cast<size_t> (id)] = static_cast<int16_t> (value);
}

void setCommon (Program& program, Settings settings)
{
    for (auto [id, value] : settings) program.common[static_cast<size_t> (id)] = static_cast<int16_t> (value);
}

void setFx (Program& program, int slot, int type, Settings settings)
{
    initFx (program, slot, type);
    auto* params = fxBlock (program, slot) + 3;
    for (auto [index, value] : settings) params[index] = static_cast<int16_t> (value);
}

void patch (Program& program, int slot, int source, int dest, int intensity)
{
    const int first = T::Patch1Source + 3 * slot;
    setTimbre (program, 0, { { first, source }, { first + 1, dest }, { first + 2, intensity } });
}

bool has (std::string_view name, std::string_view part) { return name.find (part) != std::string_view::npos; }

void polySynth (Program& p)
{
    setTimbre (p, 0, { { T::Osc2Level, 110 }, { T::Osc2Tune, 6 }, { T::Cutoff1, 88 }, { T::Reso1, 28 }, { T::Eg1Int1, 22 },
                       { T::Eg1Decay, 72 }, { T::Eg1Sustain, 40 }, { T::Eg1Release, 40 }, { T::Eg2Attack, 2 },
                       { T::Eg2Decay, 85 }, { T::Eg2Sustain, 100 }, { T::Eg2Release, 42 }, { T::Eg2Vel, 30 } });
    setFx (p, 0, FX_Chorus, { { fx::DryWet, 40 } });
}

void bass (Program& p)
{
    setTimbre (p, 0, { { T::Assign, Mono1 }, { T::Transpose, -12 }, { T::Osc2Wave, 1 }, { T::Osc2Level, 100 },
                       { T::Osc2Semi, -12 }, { T::Cutoff1, 52 }, { T::Reso1, 45 }, { T::Eg1Int1, 34 }, { T::Eg1Decay, 52 },
                       { T::Eg1Sustain, 18 }, { T::Eg1Release, 20 }, { T::Eg2Decay, 80 }, { T::Eg2Sustain, 100 },
                       { T::Eg2Release, 12 }, { T::Eg2Vel, 25 }, { T::VelSens1, 20 } });
}

void lead (Program& p)
{
    setTimbre (p, 0, { { T::Assign, Mono2 }, { T::Osc1Mod, M_Unison }, { T::Osc1C1, 40 }, { T::Osc2Wave, 1 },
                       { T::Osc2Level, 70 }, { T::Osc2Semi, 12 }, { T::Cutoff1, 100 }, { T::Reso1, 30 },
                       { T::Portamento, 22 }, { T::VibratoInt, 20 }, { T::Eg2Release, 28 }, { T::Eg2Vel, 20 } });
    setFx (p, 0, FX_Delay, { { fx::DryWet, 28 }, { fx::delay::Feedback, 50 } });
}

void arpMotion (Program& p)
{
    setTimbre (p, 0, { { T::Osc1Wave, W_Pulse }, { T::Osc1C1, 30 }, { T::Osc2Level, 80 }, { T::Osc2Semi, 12 },
                       { T::Cutoff1, 70 }, { T::Reso1, 50 }, { T::Eg1Int1, 30 }, { T::Eg1Decay, 48 }, { T::Eg1Sustain, 10 },
                       { T::Eg2Decay, 58 }, { T::Eg2Sustain, 30 }, { T::Eg2Release, 40 } });
    setCommon (p, { { P::ArpOctRange, 2 }, { P::ArpGate, 60 } });
    setFx (p, 0, FX_Delay, { { fx::DryWet, 32 }, { fx::delay::Type, 1 }, { fx::delay::LeftNote, 8 }, { fx::delay::Feedback, 64 } });
}

void pad (Program& p)
{
    setTimbre (p, 0, { { T::UnisonMode, 1 }, { T::UnisonDetune, 14 }, { T::UnisonSpread, 100 }, { T::Osc2Level, 110 },
                       { T::Osc2Tune, -7 }, { T::Cutoff1, 72 }, { T::Reso1, 18 }, { T::Eg1Int1, 14 }, { T::Eg1Attack, 70 },
                       { T::Eg1Decay, 90 }, { T::Eg1Sustain, 80 }, { T::Eg2Attack, 62 }, { T::Eg2Decay, 90 },
                       { T::Eg2Sustain, 110 }, { T::Eg2Release, 78 } });
    setFx (p, 0, FX_Chorus, { { fx::DryWet, 50 } });
    setFx (p, 1, FX_Delay, { { fx::DryWet, 22 }, { fx::delay::LeftNote, 9 }, { fx::delay::RightNote, 11 } });
}

void keys (Program& p)
{
    setTimbre (p, 0, { { T::Osc1Wave, W_Sine }, { T::Osc1Mod, M_Vpm }, { T::Osc1C1, 36 }, { T::Osc1C2, 1 },
                       { T::Cutoff1, 110 }, { T::Eg2Decay, 96 }, { T::Eg2Sustain, 0 }, { T::Eg2Release, 34 },
                       { T::Eg2Vel, 45 }, { T::VelSens1, 20 } });
    patch (p, 0, S_Eg2, D_Osc1C1, 30);
    patch (p, 1, S_Velocity, D_Osc1C1, 25);
}

void effectHit (Program& p)
{
    setTimbre (p, 0, { { T::Osc1Wave, W_Sine }, { T::Osc1Mod, M_Cross }, { T::Osc1C1, 80 }, { T::Osc2Level, 60 },
                       { T::Osc2Mod, O2_Ring }, { T::Osc2Semi, 7 }, { T::NoiseLevel, 50 }, { T::Cutoff1, 80 },
                       { T::Reso1, 70 }, { T::Eg2Decay, 80 }, { T::Eg2Sustain, 0 }, { T::Eg2Release, 80 },
                       { T::Eg3Decay, 85 }, { T::Eg3Sustain, 0 }, { T::Lfo1Freq, 420 } });
    patch (p, 0, S_Eg3, D_Pitch, 40);
    patch (p, 1, S_Lfo1, D_Cutoff1, 35);
    setFx (p, 0, FX_Delay, { { fx::DryWet, 40 }, { fx::delay::Feedback, 85 } });
}

void vocoderCarrier (Program& p)
{
    setTimbre (p, 0, { { T::Osc1Mod, M_Unison }, { T::Osc1C1, 30 }, { T::Osc2Wave, 1 }, { T::Osc2Level, 90 },
                       { T::Cutoff1, 110 }, { T::Eg2Release, 40 } });
    setCommon (p, { { P::VocoderOn, 1 } });
    setFx (p, 0, FX_Chorus, { { fx::DryWet, 30 } });
}

void byGenre (Program& p, int genre, int category)
{
    auto& t = p.timbre[0];
    switch (genre)
    {
        case 0: t[T::AnalogTune] = 30; t[T::Reso1] = static_cast<int16_t> (t[T::Reso1] + 8); break;
        case 1: setTimbre (p, 0, { { T::WsType, WS_Drive }, { T::WsDepth, 50 } }); break;
        case 3: t[T::Cutoff1] = static_cast<int16_t> (t[T::Cutoff1] - 10); t[T::EqLoGain] = 8; break;
        case 4: t[T::Cutoff1] = static_cast<int16_t> (std::min (127, t[T::Cutoff1] + 14)); break;
        case 5:
            if (category == 1 || category == 2 || category == 6)
            {
                setTimbre (p, 0, { { T::Lfo1BpmSync, 1 }, { T::Lfo1Note, 11 }, { T::Lfo1Wave, 2 }, { T::WsType, WS_Drive }, { T::WsDepth, 70 } });
                patch (p, 3, S_Lfo1, D_Cutoff1, 34);
            }
            break;
        case 6: setFx (p, 1, FX_Decimator, { { fx::DryWet, 30 } }); break;
        default: break;
    }
}

void byName (Program& p, std::string_view name)
{
    if (has (name, "PWM"))
    {
        setTimbre (p, 0, { { T::Osc1Wave, W_Pulse }, { T::Osc1C1, 40 }, { T::Osc1C2, 70 }, { T::Lfo1Freq, 560 } });
    }
    if (has (name, "SQ") || has (name, "101") || has (name, "8BIT"))
        setTimbre (p, 0, { { T::Osc1Wave, W_Pulse }, { T::Osc1Mod, M_Waveform }, { T::Osc1C1, 0 } });
    if (has (name, "5TH"))
        setTimbre (p, 0, { { T::Osc2Semi, 7 }, { T::Osc2Level, 110 } });
    if (has (name, "8VE"))
        setTimbre (p, 0, { { T::Osc1Mod, M_Waveform }, { T::Osc2Wave, 0 }, { T::Osc2Semi, 12 }, { T::Osc2Level, 120 } });
    if (has (name, "VPM"))
        setTimbre (p, 0, { { T::Osc1Wave, W_Sine }, { T::Osc1Mod, M_Vpm }, { T::Osc1C1, 60 }, { T::Osc1C2, 2 } });
    if (has (name, "S&H"))
    {
        setTimbre (p, 0, { { T::Lfo1Wave, 3 }, { T::Lfo1Freq, 700 } });
        patch (p, 2, S_Lfo1, D_Cutoff1, 30);
    }
    if (has (name, "BRASS"))
        setTimbre (p, 0, { { T::Eg1Attack, 40 }, { T::Eg1Int1, 34 }, { T::Cutoff1, 62 }, { T::Eg2Attack, 22 } });
    if (has (name, "STR"))
        setTimbre (p, 0, { { T::Cutoff1, 96 }, { T::Eg2Attack, 48 }, { T::Eg1Int1, 0 } });
    if (has (name, "ORG"))
    {
        setTimbre (p, 0, { { T::Osc1Wave, W_Pcm }, { T::Osc1Mod, M_Waveform }, { T::Osc1C2, has (name, "VOX") ? 13 : has (name, "M1") ? 11 : 9 },
                           { T::Eg2Sustain, 127 }, { T::Eg2Release, 4 }, { T::Eg2Vel, 0 } });
        setTimbre (p, 0, { { T::Patch1Int, 0 }, { T::Patch1Int + 3, 0 } });
        setFx (p, 0, FX_Vibrato, { { fx::DryWet, 30 } });
    }
    if (has (name, "PIANO") || has (name, " EP") || has (name, "CLAV") || has (name, "TAPE") || has (name, "BELL") || has (name, "TUBULAR"))
    {
        const int wave = has (name, "SG") ? 1 : has (name, "C-PIANO") ? 5 : has (name, "WURLY") ? 4 : has (name, "DYNO") ? 3
                       : has (name, "PHASE") ? 2 : has (name, "CLAV") ? 6 : has (name, "TAPE FLT") ? 15
                       : has (name, "TAPE STR") ? 16 : has (name, "TUBULAR") ? 24 : has (name, "BELL") ? 23 : 0;
        if (wave > 0)
        {
            setTimbre (p, 0, { { T::Osc1Wave, W_Pcm }, { T::Osc1Mod, M_Waveform }, { T::Osc1C2, wave }, { T::Osc2Level, 0 } });
            setTimbre (p, 0, { { T::Patch1Int, 0 }, { T::Patch1Int + 3, 0 } });
        }
        if (has (name, "TAPE")) setTimbre (p, 0, { { T::Eg2Sustain, 127 }, { T::Eg2Attack, 20 }, { T::UnisonMode, 0 } });
        if (has (name, "PHASE")) setFx (p, 0, FX_Phaser, { { fx::DryWet, 50 } });
    }
    if (has (name, "UNISON") || has (name, "TRANCER"))
        setTimbre (p, 0, { { T::UnisonMode, 3 }, { T::UnisonDetune, 22 }, { T::UnisonSpread, 110 } });
}
}

const char* factoryProgramName (int index)
{
    static char names[kNumPrograms][kNameLength + 1];
    if (names[0][0] == 0)
        for (int i = 0; i < kNumPrograms; ++i)
        {
            std::string_view name (kNames[i]);
            if (name.ends_with ('*')) name.remove_suffix (1);
            std::memcpy (names[i], name.data(), name.size());
        }
    return names[index];
}

void setProgramName (Program& program, const char* name)
{
    const size_t length = std::strlen (name);
    for (size_t i = 0; i < kNameLength; ++i) program.name[i] = i < length ? name[i] : ' ';
}

Program initProgram()
{
    Program program;
    setProgramName (program, "INIT PRG");
    for (int id = 0; id < P::Count; ++id) program.common[static_cast<size_t> (id)] = static_cast<int16_t> (commonDef (id).initial);
    for (auto& timbre : program.timbre)
        for (int id = 0; id < T::Count; ++id) timbre[static_cast<size_t> (id)] = static_cast<int16_t> (timbreDef (id).initial);
    initFx (program, 0, FX_Off);
    initFx (program, 1, FX_Off);
    return program;
}

namespace
{
struct Fitted
{
    int index;
    int16_t values[P::Count + 2 * T::Count];
};

// Patches fitted to recordings of the hardware by tools/fit. Generated by tools/fit/embed.py.
constexpr Fitted kFitted[] = {
    { -1, {} },
#include "FittedPrograms.inc"
};
}

Program standInProgram (int index)
{
    auto program = initProgram();
    const int genre = (index / 8) % 8;
    const int category = index % 8;
    const std::string_view name (factoryProgramName (index));
    setProgramName (program, name.data());

    using Template = void (*) (Program&);
    static constexpr Template templates[] = { polySynth, bass, lead, arpMotion, pad, keys, effectHit, vocoderCarrier };
    templates[category] (program);
    byGenre (program, genre, category);
    byName (program, name);
    program.common[P::ArpOn] = std::string_view (kNames[index]).ends_with ('*') ? 1 : 0;
    return program;
}

Program factoryProgram (int index)
{
    auto program = standInProgram (index);
    for (const auto& fitted : kFitted)
    {
        if (fitted.index != index) continue;
        const int16_t arpOn = program.common[P::ArpOn];
        const auto* value = fitted.values;
        for (auto& slot : program.common) slot = *value++;
        for (auto& timbre : program.timbre)
            for (auto& slot : timbre) slot = *value++;
        program.common[P::ArpOn] = arpOn;
    }
    return program;
}

Global factoryGlobal()
{
    Global global;
    for (int id = 0; id < G::Count; ++id) global.v[static_cast<size_t> (id)] = static_cast<int16_t> (globalDef (id).initial);
    return global;
}
}
