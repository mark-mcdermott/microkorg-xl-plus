#pragma once

#include "Types.h"

#include <span>
#include <string>
#include <vector>

// What the three knobs can reach: the Full Edit pages, the parameters on each,
// their ranges, and how the LCD words every value.
namespace xl
{
enum class Fmt : uint8_t
{
    Number,        // 000…127 style, zero padded to three digits
    Plain,         // unpadded integer
    Signed,        // -63…+63
    List,
    Note,          // C-1…G9
    Pan,           // L63…CNT…R63
    Balance,       // LPF63…CNT…HPF63
    Hundredths,    // -2.00…+2.00
    HalfDb,        // half-dB steps shown as dB
    LfoHz,         // 0…kLfoFreqSteps on a log scale from 0.01 to 100 Hz
    LogHz,         // index on a log scale between lo and hi
    DryWet,        // DRY, 99:1…1:99, WET
    Percent,
    SignedPercent,
    Tenths,        // value / 10
    Milliseconds,
    Degrees,
    TenHz,         // value * 10 Hz
    Cents,
    MasterTune,    // tenths of a Hz
    TypeBalance,   // 0…127 with the five filter types named where they sit
    Character,
    Step,
};

enum class ItemKind : uint8_t { Normal, NameChar, ArpStep, Confirm, CopyProgram, CopyTimbre };

struct Item
{
    char name[12] {};
    int16_t* value = nullptr;
    int min = 0, max = 127;
    Fmt fmt = Fmt::Number;
    const char* const* list = nullptr;
    float lo = 0, hi = 0;
    ItemKind kind = ItemKind::Normal;
    int index = 0;   // cursor position for NameChar and ArpStep items
};

enum class Page : int
{
    Name, Common, Knob, Unison, Pitch, Osc1, Osc2, Mixer, Filter1, Filter2, Amp, DriveWs,
    Eg1, Eg2, Eg3, Lfo1, Lfo2, Patch1, Patch2, Patch3, Patch4, Patch5, Patch6, Eq,
    MstFx1, MstFx2, Arp, ArpStep, InitProgram, CopyTimbre,
    VcCarrier, VcMod, VcFilter, VcAmp, VcBand,
    Global, Midi, MidiFilter, MidiCtrl, UserScale, MidiDump, Preload,
    Count
};

// Values the utility pages edit; they belong to no program.
struct UtilityState
{
    int16_t confirm = 0;
    int16_t copyProgram = 0;
    int16_t copyTimbre = 0;
    int16_t dumpKind = 0;
    int16_t preloadKind = 0;
};

struct EditContext
{
    Program& program;
    Global& global;
    UtilityState& utility;
    int timbre = 0;
};

const char* pageName (Page);
bool pageIsGlobal (Page);
bool pageVisible (Page, const Program&, int timbre);
std::vector<Page> visiblePages (const Program&, int timbre);
void buildPage (Page, EditContext&, std::vector<Item>& out);

// The KNOB page's targets, which are also what the ASSIGN knobs can play.
int knobTargetCount();
const char* const* knobTargetNames();
bool itemForKnobTarget (int target, EditContext&, Item& out);

// The fixed knob rows of the FILTER, AMP EG, EFFECT and ARP dial positions.
bool itemForFunctionKnob (int function, int knob, EditContext&, Item& out);

struct ParamDef
{
    const char* name;
    int min, max, initial;
    Fmt fmt = Fmt::Number;
    const char* const* list = nullptr;
    float lo = 0, hi = 0;
};

const ParamDef& timbreDef (int id);
const ParamDef& commonDef (int id);
const ParamDef& globalDef (int id);

std::string formatValue (const Item&, int value);
double lfoHz (int steps);
double logHz (const Item&, int value);
int clampToItem (const Item&, int value);

// Keeps dependent values legal after an edit: a new FX.TYPE loads that
// effect's defaults, a new OSC1 wave re-ranges its two controls.
void valueChanged (EditContext&, const int16_t* changed);

struct FxParamDef
{
    const char* name;
    int min, max, initial;
    Fmt fmt = Fmt::Number;
    const char* const* list = nullptr;
    float lo = 0, hi = 0;
    int visibleIfParam = -1, visibleIfValue = 0;
};

struct FxTypeDef
{
    const char* name;
    std::span<const FxParamDef> params;
    int ctrl1, ctrl2;
};

const FxTypeDef& fxType (int type);
void initFx (Program&, int slot, int type);
int16_t* fxBlock (Program&, int slot);
const int16_t* fxBlock (const Program&, int slot);

extern const char* const kSyncNotes[];      // 8/1…1/64, 17 entries
extern const double kSyncNoteBeats[];       // length of each in quarter notes
extern const char* const kDelayNotes[];     // 1/64…1/1, 15 entries
extern const double kDelayNoteBeats[];
extern const char* const kArpResolutions[]; // 1/32…1/1, 9 entries
extern const double kArpResolutionBeats[];
}
