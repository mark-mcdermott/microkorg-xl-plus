#include "Panel.h"

#include "Factory.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace xl
{
namespace
{
constexpr double kMessageSeconds = 1.2;
constexpr uint32_t kStateMagic = 0x4b584c31;   // "KXL1"

std::string programLabel (int index)
{
    char text[8];
    std::snprintf (text, sizeof (text), "%c.%d%d", index < 64 ? 'A' : 'B', (index / 8) % 8 + 1, index % 8 + 1);
    return text;
}

std::string nameOf (const Program& program)
{
    std::string name;
    for (auto c : program.name) name += static_cast<char> (c);
    return name;
}

bool within (const int16_t* value, const void* object, size_t size)
{
    const auto* p = reinterpret_cast<const char*> (value);
    const auto* base = static_cast<const char*> (object);
    return p >= base && p < base + size;
}

// The factory control-change map (manual p.92). The CC MAP page that would
// let it be changed is not built yet.
struct CcRoute { int controller; bool timbre; int id; };
constexpr CcRoute kCcRoutes[] = {
    { 3, true, T::UnisonMode }, { 5, true, T::Portamento }, { 8, true, T::Osc1Wave }, { 9, true, T::Osc1Mod },
    { 15, true, T::Osc1C1 }, { 17, true, T::Osc1C2 }, { 18, true, T::Osc2Wave }, { 19, true, T::Osc2Mod },
    { 20, true, T::Osc2Semi }, { 21, true, T::Osc2Tune }, { 23, true, T::Osc1Level }, { 24, true, T::Osc2Level },
    { 25, true, T::NoiseLevel }, { 74, true, T::Cutoff1 }, { 71, true, T::Reso1 }, { 27, true, T::TypeBal },
    { 26, true, T::Routing }, { 79, true, T::Eg1Int1 }, { 28, true, T::KeyTrack1 }, { 30, true, T::Cutoff2 },
    { 68, true, T::Reso2 }, { 29, true, T::Type2 }, { 69, true, T::Eg1Int2 }, { 82, true, T::KeyTrack2 },
    { 7, true, T::Level }, { 10, true, T::Pan }, { 83, true, T::WsDepth },
    { 85, true, T::Eg1Attack }, { 86, true, T::Eg1Decay }, { 87, true, T::Eg1Sustain }, { 88, true, T::Eg1Release },
    { 73, true, T::Eg2Attack }, { 75, true, T::Eg2Decay }, { 70, true, T::Eg2Sustain }, { 72, true, T::Eg2Release },
    { 89, true, T::Lfo1Wave }, { 90, true, T::Lfo1Freq }, { 102, true, T::Lfo2Wave }, { 76, true, T::Lfo2Freq },
    { 103, true, T::Patch1Int }, { 104, true, T::Patch1Int + 3 }, { 105, true, T::Patch1Int + 6 },
    { 106, true, T::Patch1Int + 9 }, { 107, true, T::Patch1Int + 12 }, { 108, true, T::Patch1Int + 15 },
    { 109, true, T::EqHiGain }, { 110, true, T::EqLoGain },
};
struct FxCcRoute { int controller, slot, which; };
constexpr FxCcRoute kFxCcRoutes[] = { { 115, 0, 0 }, { 12, 0, 1 }, { 112, 0, 2 }, { 116, 1, 0 }, { 13, 1, 1 }, { 113, 1, 2 } };

int scaleController (int value, int min, int max)
{
    // Bipolar ±63 values put 64 at zero, as the manual specifies.
    if (min == -63 && max == 63) return std::clamp (value - 64, -63, 63);
    return min + static_cast<int> (std::lround (value / 127.0 * (max - min)));
}
}

Panel::Panel()
{
    for (int i = 0; i < kNumPrograms; ++i) bankData[static_cast<size_t> (i)] = factoryProgram (i);
    global = storedGlobal = factoryGlobal();
    loadProgram (0);
}

EditContext Panel::context() { return { edit, global, utility, editTimbre() }; }

int Panel::editTimbre() const { return edit.common[P::VoiceMode] == Single ? 0 : timbreSelect; }

void Panel::loadProgram (int index)
{
    current = std::clamp (index, 0, kNumPrograms - 1);
    edit = bankData[static_cast<size_t> (current)];
    mismatch = current != programIndex (bank, genre, category);
    utility = {};
    caught.fill (false);
    activeValid = false;
    view = function == F_FullEdit ? View::Page : View::Play;
    if (function == F_FullEdit) rebuildPage();
    ++changes;
}

void Panel::selectFromDials() { loadProgram (programIndex (bank, genre, category)); }

void Panel::setBank (int value) { bank = std::clamp (value, 0, 1); selectFromDials(); }
void Panel::setGenre (int value) { genre = std::clamp (value, 0, 7); selectFromDials(); }
void Panel::setCategory (int value) { category = std::clamp (value, 0, 7); selectFromDials(); }

void Panel::setFunction (int value)
{
    function = std::clamp (value, 0, 5);
    caught.fill (false);
    activeValid = false;
    if (inWriteFlow()) return;
    if (function == F_FullEdit) { rebuildPage(); view = View::Page; }
    else view = View::Play;
}

void Panel::rebuildPage()
{
    pages = visiblePages (edit, editTimbre());
    pageIndex = std::min (pageIndex, pages.size() - 1);
    auto ctx = context();
    buildPage (pages[pageIndex], ctx, items);
    itemIndex = std::min (itemIndex, items.size() - 1);
}

void Panel::showItem (const Item& item)
{
    active = item;
    activeValid = true;
    view = View::Param;
}

void Panel::setValue (const Item& item, int value)
{
    const auto clamped = static_cast<int16_t> (clampToItem (item, value));
    if (*item.value == clamped) return;
    *item.value = clamped;
    auto ctx = context();
    valueChanged (ctx, item.value);
    ++changes;
}

void Panel::turnValueKnob (int knob, const Item& item, float position)
{
    const auto k = static_cast<size_t> (knob);
    const int target = item.min + static_cast<int> (std::lround (position * (item.max - item.min)));
    const bool sameItem = activeValid && active.value == item.value && activeKnob == knob;
    if (! sameItem) caught[k] = false;
    activeKnob = knob;

    if (global.v[G::KnobMode] == 0) caught[k] = true;
    else if (! caught[k])
    {
        // CATCH: the value holds until the knob passes through it.
        const float range = static_cast<float> (std::max (1, item.max - item.min));
        const float at = (*item.value - item.min) / range;
        const float previous = knobs[k];
        caught[k] = (previous - at) * (position - at) <= 0 || std::abs (position - at) <= 0.5f / range;
    }
    if (caught[k]) setValue (item, target);
    showItem (item);
}

void Panel::turnKnob (int knob, float position)
{
    const auto k = static_cast<size_t> (knob);
    position = std::clamp (position, 0.0f, 1.0f);
    const float previous = knobs[k];

    if (view == View::Message && messageHeld) { knobs[k] = position; return; }
    if (view == View::WriteTarget)
    {
        if (knob == 0) writeGlobal = position >= 0.5f;
    }
    else if (view == View::WriteDestination)
    {
        if (knob == 0) writeDestination = static_cast<int> (std::lround (position * (kNumPrograms - 1)));
    }
    else if (function == F_FullEdit)
    {
        if (knob == 0)
        {
            pages = visiblePages (edit, editTimbre());
            pageIndex = static_cast<size_t> (std::lround (position * static_cast<float> (pages.size() - 1)));
            itemIndex = 0;
            rebuildPage();
            activeValid = false;
            view = View::Page;
        }
        else
        {
            rebuildPage();
            if (knob == 1)
            {
                itemIndex = static_cast<size_t> (std::lround (position * static_cast<float> (items.size() - 1)));
                caught[2] = false;
                showItem (items[itemIndex]);
            }
            else
            {
                turnValueKnob (2, items[itemIndex], position);
                // An edit can add or remove parameters (ROUTING reveals FILTER2,
                // BPM SYNC swaps a time for a note), so the page is built again.
                rebuildPage();
            }
        }
    }
    else
    {
        Item item;
        auto ctx = context();
        if (itemForFunctionKnob (function, knob, ctx, item)) turnValueKnob (knob, item, position);
        else if (function == F_Effect) showMessage ("INVALID");
    }
    knobs[k] = position;
    (void) previous;
}

void Panel::stepActiveItem (int direction)
{
    if (! activeValid || view != View::Param) return;
    setValue (active, *active.value + direction);
    if (function == F_FullEdit) rebuildPage();
}

void Panel::pushOctaveLever (int direction)
{
    if (held[static_cast<size_t> (Button::ExitShift)]) { stepActiveItem (direction); return; }
    auto& octave = edit.common[P::Octave];
    const auto shifted = static_cast<int16_t> (std::clamp (octave + direction, -3, 3));
    if (shifted != octave) { octave = shifted; ++changes; }
}

void Panel::pushTimbreLever (int direction)
{
    if (edit.common[P::VoiceMode] == Single) return;
    timbreSelect = direction > 0 ? 1 : 0;
    caught.fill (false);
    if (function == F_FullEdit && ! inWriteFlow())
    {
        rebuildPage();
        if (view == View::Param) showItem (items[itemIndex]);
    }
    else if (view == View::Param) view = View::Play;
}

void Panel::showMessage (const char* text, bool hold)
{
    message = text;
    messageHeld = hold;
    messageSeconds = 0;
    view = View::Message;
}

void Panel::runUtility (const Item& item)
{
    const Page page = pages[pageIndex];
    if (page == Page::InitProgram)
    {
        if (utility.confirm == 0) return;
        const auto octave = edit.common[P::Octave];
        edit = initProgram();
        edit.common[P::Octave] = octave;
        utility.confirm = 0;
    }
    else if (page == Page::CopyTimbre)
    {
        const auto& source = bankData[static_cast<size_t> (utility.copyProgram)];
        edit.timbre[static_cast<size_t> (editTimbre())] = source.timbre[static_cast<size_t> (utility.copyTimbre)];
    }
    else if (page == Page::Preload)
    {
        if (global.v[G::Protect] != 0) { showMessage ("ERROR", true); return; }
        const int kind = utility.preloadKind;
        if (kind == 0) bankData[static_cast<size_t> (current)] = factoryProgram (current);
        if (kind == 1 || kind == 3)
            for (int i = 0; i < kNumPrograms; ++i) bankData[static_cast<size_t> (i)] = factoryProgram (i);
        if (kind == 2 || kind == 3) global = storedGlobal = factoryGlobal();
        if (kind != 2) edit = bankData[static_cast<size_t> (current)];
    }
    // MIDI.DUMP has nowhere to send a dump yet; it completes without sending.
    (void) item;
    ++changes;
    showMessage ("COMPLETE");
}

void Panel::pressWrite()
{
    if (view == View::Message) return;
    if (view == View::WriteTarget)
    {
        if (global.v[G::Protect] != 0) { showMessage ("ERROR", true); return; }
        if (writeGlobal) { storedGlobal = global; showMessage ("COMPLETE"); }
        else { writeDestination = current; view = View::WriteDestination; }
        return;
    }
    if (view == View::WriteDestination)
    {
        bankData[static_cast<size_t> (writeDestination)] = edit;
        current = writeDestination;
        mismatch = current != programIndex (bank, genre, category);
        showMessage ("COMPLETE");
        return;
    }
    if (function == F_FullEdit && (view == View::Param || view == View::Page))
    {
        const Page page = pages[pageIndex];
        if (page == Page::InitProgram || page == Page::CopyTimbre || page == Page::MidiDump || page == Page::Preload)
        {
            if (view == View::Param) runUtility (items[itemIndex]);
            return;
        }
        writeGlobal = pageIsGlobal (page);
    }
    else writeGlobal = false;
    view = View::WriteTarget;
}

void Panel::pressButton (Button button, bool down)
{
    held[static_cast<size_t> (button)] = down;
    if (! down) return;
    const bool shift = held[static_cast<size_t> (Button::ExitShift)];
    switch (button)
    {
        case Button::ArpOn:
            // With EXIT/SHIFT held this starts the demo songs, which do not exist here.
            if (! shift) { edit.common[P::ArpOn] ^= 1; ++changes; }
            break;
        case Button::Vocoder:
            if (shift) audioInThru = ! audioInThru;
            else
            {
                edit.common[P::VocoderOn] ^= 1;
                ++changes;
                if (function == F_FullEdit && ! inWriteFlow() && view != View::Message) { rebuildPage(); view = View::Page; }
            }
            break;
        case Button::Write: pressWrite(); break;
        case Button::ExitShift:
            if (inWriteFlow() || view == View::Message)
            {
                view = function == F_FullEdit ? View::Page : View::Play;
                if (function == F_FullEdit) rebuildPage();
            }
            break;
    }
}

void Panel::receiveProgramChange (int program)
{
    if (global.v[G::FilterProgramChange] == 0) return;
    loadProgram (program);
}

void Panel::receiveControlChange (int controller, int value)
{
    if (global.v[G::FilterControlChange] == 0) return;
    EditContext ctx { edit, global, utility, 0 };
    auto apply = [&] (int16_t* target, int min, int max)
    {
        const auto scaled = static_cast<int16_t> (scaleController (value, min, max));
        if (*target == scaled) return;
        *target = scaled;
        valueChanged (ctx, target);
        ++changes;
    };
    for (const auto& route : kCcRoutes)
        if (route.controller == controller)
        {
            const auto& def = timbreDef (route.id);
            apply (&edit.timbre[0][static_cast<size_t> (route.id)], def.min, def.max);
        }
    for (const auto& route : kFxCcRoutes)
        if (route.controller == controller)
        {
            auto* block = fxBlock (edit, route.slot);
            if (block[0] == FX_Off) continue;
            const auto& type = fxType (block[0]);
            const int param = route.which == 0 ? 0 : std::clamp<int> (block[route.which], 1, static_cast<int> (type.params.size()) - 1);
            const auto& def = type.params[static_cast<size_t> (param)];
            apply (block + 3 + param, def.min, def.max);
        }
}

void Panel::advance (double seconds)
{
    blink = std::fmod (blink + seconds, 0.5);
    if (view != View::Message || messageHeld) return;
    messageSeconds += seconds;
    if (messageSeconds < kMessageSeconds) return;
    view = function == F_FullEdit ? View::Page : View::Play;
    if (function == F_FullEdit) rebuildPage();
}

const int16_t* Panel::storedCounterpart (const int16_t* value) const
{
    if (within (value, &edit, sizeof (edit)))
    {
        const auto offset = reinterpret_cast<const char*> (value) - reinterpret_cast<const char*> (&edit);
        return reinterpret_cast<const int16_t*> (reinterpret_cast<const char*> (&bankData[static_cast<size_t> (current)]) + offset);
    }
    if (within (value, &global, sizeof (global)))
    {
        const auto offset = reinterpret_cast<const char*> (value) - reinterpret_cast<const char*> (&global);
        return reinterpret_cast<const int16_t*> (reinterpret_cast<const char*> (&storedGlobal) + offset);
    }
    return nullptr;
}

LcdState Panel::lcd() const
{
    LcdState state;
    state.edit = std::memcmp (&edit, &bankData[static_cast<size_t> (current)], sizeof (Program)) != 0;
    state.global = function == F_FullEdit && (view == View::Page || view == View::Param) && ! pages.empty()
                   && pageIsGlobal (pages[pageIndex]);
    switch (view)
    {
        // What Play mode shows is described only as "program number and
        // program name"; number above, name below is a guess.
        case View::Play:
            state.upper = programLabel (current);
            state.lower = nameOf (edit);
            break;
        case View::Page:
            state.upper = pageName (pages[pageIndex]);
            state.lower = items[itemIndex].kind == ItemKind::NameChar ? nameOf (edit) : std::string (items[itemIndex].name);
            break;
        case View::Param:
        {
            state.upper = active.name;
            switch (active.kind)
            {
                case ItemKind::NameChar:
                    state.lower = nameOf (edit);
                    state.cursor = static_cast<uint8_t> (1u << active.index);
                    break;
                case ItemKind::ArpStep:
                    state.upper = "ARP.STEP";
                    for (int i = 0; i < kNumArpSteps; ++i) state.lower += edit.common[static_cast<size_t> (P::ArpStep1 + i)] != 0 ? 'O' : '-';
                    state.cursor = static_cast<uint8_t> (1u << active.index);
                    break;
                case ItemKind::CopyProgram:
                case ItemKind::CopyTimbre:
                    // Source program left, source timbre middle, destination timbre right.
                    state.lower = programLabel (utility.copyProgram) + " " + std::to_string (utility.copyTimbre + 1) + "  "
                                + std::to_string (editTimbre() + 1);
                    state.cursor = active.kind == ItemKind::CopyProgram ? 0x07 : 0x10;
                    break;
                default:
                    state.lower = formatValue (active, *active.value);
                    break;
            }
            if (activeKnob >= 0 && global.v[G::KnobMode] != 0 && ! caught[static_cast<size_t> (activeKnob)])
            {
                const float at = static_cast<float> (*active.value - active.min) / static_cast<float> (std::max (1, active.max - active.min));
                state.arrowRight = at > knobs[static_cast<size_t> (activeKnob)];
                state.arrowLeft = ! state.arrowRight;
            }
            break;
        }
        case View::Message: state.lower = message; break;
        case View::WriteTarget:
            state.upper = "WRITE";
            state.lower = writeGlobal ? "GLOBAL" : "PROGRAM";
            break;
        case View::WriteDestination:
            state.upper = "PROGRAM";
            state.lower = programLabel (writeDestination);
            break;
    }
    return state;
}

LedState Panel::leds() const
{
    LedState state;
    state.arpOn = edit.common[P::ArpOn] != 0;
    state.vocoder = edit.common[P::VocoderOn] != 0;
    // Which LEDs blink while a write waits for confirmation is not documented.
    const bool blinkOn = blink < 0.25;
    state.write = inWriteFlow() && blinkOn;
    state.exitShift = inWriteFlow() && blinkOn;
    if (edit.common[P::VoiceMode] != Single)
    {
        state.timbre1 = timbreSelect == 0;
        state.timbre2 = timbreSelect == 1;
    }
    if (view == View::Param && activeValid)
        if (const auto* stored = storedCounterpart (active.value)) state.originalValue = *stored == *active.value;
    const int octave = edit.common[P::Octave];
    state.octaveDown = octave < 0 ? -octave : 0;
    state.octaveUp = octave > 0 ? octave : 0;
    return state;
}

std::vector<uint8_t> Panel::save() const
{
    struct Header { uint32_t magic, programSize, globalSize; int32_t fields[10]; float knobs[5]; };
    Header header { kStateMagic, sizeof (Program), sizeof (Global),
                    { bank, genre, category, function, current, timbreSelect, mismatch ? 1 : 0, 0, 0, 0 },
                    { knobs[0], knobs[1], knobs[2], volume, tempo } };
    std::vector<uint8_t> data (sizeof (Header) + sizeof (bankData) + sizeof (Program) + 2 * sizeof (Global));
    auto* out = data.data();
    auto put = [&out] (const void* source, size_t size) { std::memcpy (out, source, size); out += size; };
    put (&header, sizeof (header));
    put (bankData.data(), sizeof (bankData));
    put (&edit, sizeof (edit));
    put (&global, sizeof (global));
    put (&storedGlobal, sizeof (storedGlobal));
    return data;
}

bool Panel::load (const uint8_t* data, size_t size)
{
    struct Header { uint32_t magic, programSize, globalSize; int32_t fields[10]; float knobs[5]; };
    Header header;
    const size_t expected = sizeof (Header) + sizeof (bankData) + sizeof (Program) + 2 * sizeof (Global);
    if (size != expected) return false;
    std::memcpy (&header, data, sizeof (header));
    // State from a build with a different parameter layout cannot be read back.
    if (header.magic != kStateMagic || header.programSize != sizeof (Program) || header.globalSize != sizeof (Global)) return false;
    const auto* in = data + sizeof (header);
    auto get = [&in] (void* target, size_t bytes) { std::memcpy (target, in, bytes); in += bytes; };
    get (bankData.data(), sizeof (bankData));
    get (&edit, sizeof (edit));
    get (&global, sizeof (global));
    get (&storedGlobal, sizeof (storedGlobal));
    bank = std::clamp (header.fields[0], 0, 1);
    genre = std::clamp (header.fields[1], 0, 7);
    category = std::clamp (header.fields[2], 0, 7);
    function = std::clamp (header.fields[3], 0, 5);
    current = std::clamp (header.fields[4], 0, kNumPrograms - 1);
    timbreSelect = std::clamp (header.fields[5], 0, 1);
    mismatch = header.fields[6] != 0;
    for (size_t i = 0; i < 3; ++i) knobs[i] = std::clamp (header.knobs[i], 0.0f, 1.0f);
    volume = std::clamp (header.knobs[3], 0.0f, 1.0f);
    tempo = std::clamp (header.knobs[4], 0.0f, 1.0f);
    utility = {};
    caught.fill (false);
    activeValid = false;
    view = function == F_FullEdit ? View::Page : View::Play;
    if (function == F_FullEdit) rebuildPage();
    ++changes;
    return true;
}
}
