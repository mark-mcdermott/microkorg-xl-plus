#include "FxParams.h"
#include "Menu.h"

// The 17 master effects: parameter names and ranges from the manual's effect
// guide. Starting values and the two parameters each type hands to CTRL-1 and
// CTRL-2 are guesses; the manual prints neither.
namespace xl
{
namespace
{
const char* const kOffOn[] = { "OFF", "ON" };
const char* const kEnvSel[] = { "LR MIX", "LR INDIV" };
const char* const kFilterTypes[] = { "LPF24", "LPF18", "LPF12", "HPF12", "BPF12" };
const char* const kModSources[] = { "LFO", "CTRL" };
const char* const kCtrlSources[] = { "OFF", "VELOCITY", "P.BEND", "MOD.WHEEL", "MIDI1", "MIDI2", "MIDI3" };
const char* const kBand1Types[] = { "PEAKING", "SHELV LO" };
const char* const kBand4Types[] = { "PEAKING", "SHELV HI" };
const char* const kDelayTypes[] = { "STEREO", "CROSS" };
const char* const kPhase[] = { "+", "-" };
const char* const kPhaserTypes[] = { "BLUE", "U_VB" };
const char* const kRingModes[] = { "FIXED", "NOTE" };
const char* const kRingWaves[] = { "SAW", "TRIANGLE", "SINE" };
const char* const kFxLfoWaves[] = { "SAW", "SQUARE", "TRIANGLE", "SINE", "S&H" };

constexpr FxParamDef dryWet { "DRY/WET", 0, 100, 50, Fmt::DryWet };
constexpr FxParamDef level (const char* name, int initial) { return { name, 0, 127, initial }; }
constexpr FxParamDef bipolar (const char* name, int initial) { return { name, -63, 63, initial, Fmt::Signed }; }
constexpr FxParamDef percent (const char* name, int initial) { return { name, 0, 100, initial, Fmt::Percent }; }
constexpr FxParamDef onOff (const char* name, int initial) { return { name, 0, 1, initial, Fmt::List, kOffOn }; }
constexpr FxParamDef freq (const char* name, int initial) { return { name, 0, 120, initial, Fmt::LogHz, nullptr, 20.0f, 20000.0f }; }
constexpr FxParamDef q (const char* name) { return { name, 5, 100, 10, Fmt::Tenths }; }
constexpr FxParamDef gain18 (const char* name) { return { name, -36, 36, 0, Fmt::HalfDb }; }
constexpr FxParamDef spread (const char* name) { return { name, -180, 180, 0, Fmt::Degrees }; }
constexpr FxParamDef timeRatio { "TM RATIO", 5, 4000, 1000, Fmt::Tenths };
constexpr FxParamDef delayMs (const char* name, int initial, int syncParam) { return { name, 0, 1400, initial, Fmt::Milliseconds, nullptr, 0, 0, syncParam, 0 }; }
constexpr FxParamDef delayNote (const char* name, int initial, int syncParam) { return { name, 0, 14, initial, Fmt::List, kDelayNotes, 0, 0, syncParam, 1 }; }

#define XL_LFO_BLOCK(base, hz) \
    { "LFO SYNC", 0, 1, 0, Fmt::List, kOffOn }, \
    { "LFO FREQ", 0, kLfoFreqSteps, hz, Fmt::LfoHz, nullptr, 0, 0, (base) + fx::LfoSync, 0 }, \
    { "SYNC.NOTE", 0, 16, 8, Fmt::List, kSyncNotes, 0, 0, (base) + fx::LfoSync, 1 }, \
    { "LFO WAVE", 0, 4, 2, Fmt::List, kFxLfoWaves }, \
    { "LFO.SHAPE", -63, 63, 0, Fmt::Signed }, \
    { "KEY SYNC", 0, 1, 0, Fmt::List, kOffOn }, \
    { "INI.PHASE", 0, 180, 0, Fmt::Degrees }

// LFO FREQ positions on the 0…1023 log scale: 384 is about 0.3 Hz, 512 about 1 Hz, 640 about 3 Hz.
const FxParamDef kNone[] = { dryWet };

const FxParamDef kCompressor[] = {
    dryWet, { "ENV SEL", 0, 1, 0, Fmt::List, kEnvSel }, { "SENS", 1, 127, 64 },
    { "ATTACK", 1, 5000, 200, Fmt::Tenths }, level ("OUT.LEVEL", 100) };

const FxParamDef kFilter[] = {
    dryWet, { "FLT TYPE", 0, 4, 0, Fmt::List, kFilterTypes }, level ("CUT OFF", 80), level ("RESO", 50),
    level ("TRIM", 100), { "MOD SRC", 0, 1, 0, Fmt::List, kModSources }, bipolar ("MOD INT", 30),
    level ("RESPONSE", 64), XL_LFO_BLOCK (fx::filter::Lfo, 512),
    { "CTRL SRC", 0, 6, 3, Fmt::List, kCtrlSources } };

const FxParamDef kBandEq[] = {
    dryWet, level ("TRIM", 100), { "B1 TYPE", 0, 1, 1, Fmt::List, kBand1Types },
    { "B4 TYPE", 0, 1, 1, Fmt::List, kBand4Types },
    freq ("B1 FREQ", 28), q ("B1 Q"), gain18 ("B1 GAIN"), freq ("B2 FREQ", 56), q ("B2 Q"), gain18 ("B2 GAIN"),
    freq ("B3 FREQ", 80), q ("B3 Q"), gain18 ("B3 GAIN"), freq ("B4 FREQ", 104), q ("B4 Q"), gain18 ("B4 GAIN") };

const FxParamDef kDistortion[] = {
    dryWet, level ("GAIN", 80), freq ("PRE FREQ", 68), q ("PRE Q"), gain18 ("PRE GAIN"),
    freq ("B1 FREQ", 28), q ("B1 Q"), gain18 ("B1 GAIN"), freq ("B2 FREQ", 68), q ("B2 Q"), gain18 ("B2 GAIN"),
    freq ("B3 FREQ", 100), q ("B3 Q"), gain18 ("B3 GAIN"), level ("OUT.LEVEL", 80) };

const FxParamDef kDecimator[] = {
    dryWet, onOff ("PRE LPF", 1), percent ("HI DAMP", 0), { "FS", 10, 480, 120, Fmt::Tenths },
    { "BIT", 4, 24, 12, Fmt::Plain }, level ("OUT.LEVEL", 100), bipolar ("FS.MOD.INT", 0),
    XL_LFO_BLOCK (fx::decim::Lfo, 512) };

const FxParamDef kDelay[] = {
    dryWet, { "TYPE", 0, 1, 0, Fmt::List, kDelayTypes }, onOff ("BPM SYNC", 1), timeRatio,
    delayMs ("L DELAY", 375, fx::delay::BpmSync), delayNote ("L DELAY", 6, fx::delay::BpmSync),
    delayMs ("R DELAY", 375, fx::delay::BpmSync), delayNote ("R DELAY", 6, fx::delay::BpmSync),
    level ("FEEDBACK", 60), percent ("HI DAMP", 30), level ("TRIM", 127), level ("SPREAD", 127) };

const FxParamDef kLcrDelay[] = {
    dryWet, onOff ("BPM SYNC", 1), timeRatio,
    delayMs ("L DELAY", 250, fx::lcr::BpmSync), delayNote ("L DELAY", 6, fx::lcr::BpmSync),
    delayMs ("C DELAY", 500, fx::lcr::BpmSync), delayNote ("C DELAY", 9, fx::lcr::BpmSync),
    delayMs ("R DELAY", 375, fx::lcr::BpmSync), delayNote ("R DELAY", 8, fx::lcr::BpmSync),
    level ("L LEVEL", 100), level ("C LEVEL", 100), level ("R LEVEL", 100), level ("C FEEDBK", 50),
    level ("TRIM", 127), level ("SPREAD", 127) };

const FxParamDef kPanDelay[] = {
    dryWet, onOff ("BPM SYNC", 1), timeRatio,
    delayMs ("L DELAY", 375, fx::pandelay::BpmSync), delayNote ("L DELAY", 6, fx::pandelay::BpmSync),
    delayMs ("R DELAY", 375, fx::pandelay::BpmSync), delayNote ("R DELAY", 6, fx::pandelay::BpmSync),
    level ("FEEDBACK", 60), level ("MOD.DEPTH", 100), XL_LFO_BLOCK (fx::pandelay::Lfo, 512),
    spread ("LFO SPRD"), percent ("HI DAMP", 30), level ("TRIM", 127) };

const FxParamDef kModDelay[] = {
    dryWet, onOff ("BPM SYNC", 1), timeRatio,
    delayMs ("L DELAY", 375, fx::moddelay::BpmSync), delayNote ("L DELAY", 6, fx::moddelay::BpmSync),
    delayMs ("R DELAY", 375, fx::moddelay::BpmSync), delayNote ("R DELAY", 6, fx::moddelay::BpmSync),
    level ("FEEDBACK", 60), level ("MOD.DEPTH", 40), { "LFO FREQ", 0, kLfoFreqSteps, 448, Fmt::LfoHz },
    spread ("LFO SPRD") };

const FxParamDef kTapeEcho[] = {
    dryWet, onOff ("BPM SYNC", 1), timeRatio,
    delayMs ("TAP1 DLY", 375, fx::tape::BpmSync), delayNote ("TAP1 DLY", 6, fx::tape::BpmSync),
    delayMs ("TAP2 DLY", 750, fx::tape::BpmSync), delayNote ("TAP2 DLY", 9, fx::tape::BpmSync),
    level ("TAP1 LVL", 127), level ("TAP2 LVL", 0), level ("FEEDBACK", 70), percent ("HI DAMP", 40),
    percent ("LO DAMP", 20), level ("TRIM", 110), level ("SATURATN", 40),
    { "WOW.FREQ", 0, kLfoFreqSteps, 448, Fmt::LfoHz }, level ("WOW.DEPTH", 20), level ("PRE TONE", 64),
    level ("SPREAD", 100) };

const FxParamDef kChorus[] = {
    dryWet, level ("MOD.DEPTH", 80), { "LFO FREQ", 0, kLfoFreqSteps, 448, Fmt::LfoHz },
    { "LFO SPRD", -180, 180, 90, Fmt::Degrees }, { "PRE DLY L", 0, 500, 80, Fmt::Tenths },
    { "PRE DLY R", 0, 500, 120, Fmt::Tenths }, level ("TRIM", 127), { "HI.EQ.GAIN", -30, 30, 0, Fmt::HalfDb } };

const FxParamDef kFlanger[] = {
    dryWet, { "DELAY", 0, 300, 20, Fmt::Tenths }, level ("MOD.DEPTH", 90), level ("FEEDBACK", 90),
    { "PHASE", 0, 1, 0, Fmt::List, kPhase }, XL_LFO_BLOCK (fx::flanger::Lfo, 400),
    { "LFO SPRD", -180, 180, 90, Fmt::Degrees }, percent ("HI DAMP", 10) };

const FxParamDef kVibrato[] = {
    dryWet, level ("MOD.DEPTH", 40), XL_LFO_BLOCK (fx::vibrato::Lfo, 690), spread ("LFO SPRD") };

const FxParamDef kPhaser[] = {
    dryWet, { "TYPE", 0, 1, 0, Fmt::List, kPhaserTypes }, level ("MANUAL", 64), level ("MOD.DEPTH", 90),
    level ("RESO", 70), { "PHASE", 0, 1, 0, Fmt::List, kPhase }, XL_LFO_BLOCK (fx::phaser::Lfo, 400),
    { "LFO SPRD", -180, 180, 0, Fmt::Degrees }, percent ("HI DAMP", 0) };

const FxParamDef kTremolo[] = {
    dryWet, level ("MOD.DEPTH", 100), XL_LFO_BLOCK (fx::tremolo::Lfo, 690), spread ("LFO SPRD") };

const FxParamDef kRingMod[] = {
    dryWet, { "OSC MODE", 0, 1, 0, Fmt::List, kRingModes }, { "FIXD.FREQ", 0, 1200, 44, Fmt::TenHz },
    { "NOTE.OFST", -48, 48, 0, Fmt::Signed }, { "NOTE.FINE", -100, 100, 0, Fmt::Signed },
    { "OSC WAVE", 0, 2, 2, Fmt::List, kRingWaves }, bipolar ("LFO INT", 0), XL_LFO_BLOCK (fx::ringmod::Lfo, 512),
    level ("PRE LPF", 127) };

const FxParamDef kGrainShifter[] = {
    dryWet, onOff ("BPM SYNC", 1), timeRatio,
    { "DURATION", 0, 350, 125, Fmt::Milliseconds, nullptr, 0, 0, fx::grain::BpmSync, 0 },
    { "DURATION", 0, 14, 3, Fmt::List, kDelayNotes, 0, 0, fx::grain::BpmSync, 1 },
    onOff ("LFO SYNC", 1),
    { "LFO FREQ", 0, kLfoFreqSteps, 512, Fmt::LfoHz, nullptr, 0, 0, fx::grain::LfoSync, 0 },
    { "SYNC.NOTE", 0, 16, 3, Fmt::List, kSyncNotes, 0, 0, fx::grain::LfoSync, 1 },
    onOff ("KEY SYNC", 0), { "INI.PHASE", 0, 180, 0, Fmt::Degrees } };

const FxTypeDef kTypes[FX_Count] = {
    { "FX OFF", kNone, 0, 0 },
    { "COMPRESR", kCompressor, fx::comp::Sens, fx::comp::Attack },
    { "FILTER", kFilter, fx::filter::Cutoff, fx::filter::Reso },
    { "BAND EQ", kBandEq, fx::bandeq::B1Gain, fx::bandeq::B4Gain },
    { "DISTORT", kDistortion, fx::dist::Gain, fx::dist::OutLevel },
    { "DECIMATR", kDecimator, fx::decim::Fs, fx::decim::Bit },
    { "DELAY", kDelay, fx::delay::TimeRatio, fx::delay::Feedback },
    { "LCR.DELAY", kLcrDelay, fx::lcr::TimeRatio, fx::lcr::Feedback },
    { "PAN.DELAY", kPanDelay, fx::pandelay::TimeRatio, fx::pandelay::Feedback },
    { "MOD.DELAY", kModDelay, fx::moddelay::TimeRatio, fx::moddelay::Feedback },
    { "TAPE.ECHO", kTapeEcho, fx::tape::TimeRatio, fx::tape::Feedback },
    { "CHORUS", kChorus, fx::chorus::ModDepth, fx::chorus::LfoFreq },
    { "FLANGER", kFlanger, fx::flanger::ModDepth, fx::flanger::Feedback },
    { "VIBRATO", kVibrato, fx::vibrato::ModDepth, fx::vibrato::Lfo + fx::LfoFreq },
    { "PHASER", kPhaser, fx::phaser::ModDepth, fx::phaser::Reso },
    { "TREMOLO", kTremolo, fx::tremolo::ModDepth, fx::tremolo::Lfo + fx::LfoFreq },
    { "RING MOD", kRingMod, fx::ringmod::FixedFreq, fx::ringmod::LfoInt },
    { "GRAIN.SFT", kGrainShifter, fx::grain::TimeRatio, fx::grain::DurationMs },
};
}

const FxTypeDef& fxType (int type) { return kTypes[type >= 0 && type < FX_Count ? type : 0]; }

int16_t* fxBlock (Program& program, int slot) { return program.common.data() + P::Fx1Type + slot * P::kFxBlock; }
const int16_t* fxBlock (const Program& program, int slot) { return program.common.data() + P::Fx1Type + slot * P::kFxBlock; }

void initFx (Program& program, int slot, int type)
{
    const auto& def = fxType (type);
    auto* block = fxBlock (program, slot);
    block[0] = static_cast<int16_t> (type);
    block[1] = static_cast<int16_t> (def.ctrl1);
    block[2] = static_cast<int16_t> (def.ctrl2);
    auto* params = block + 3;
    for (int i = 0; i < kMaxFxParams; ++i)
        params[i] = i < static_cast<int> (def.params.size()) ? static_cast<int16_t> (def.params[static_cast<size_t> (i)].initial) : int16_t { 0 };
}
}
