#pragma once

#include "Menu.h"
#include "Types.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace xl
{
enum class Button { ArpOn, Vocoder, Write, ExitShift };
enum Function { F_Assign, F_Filter, F_AmpEg, F_Effect, F_Arp, F_FullEdit };

struct LcdState
{
    std::string upper, lower;   // a '.' shares the cell of the character before it
    bool edit = false, global = false, arrowLeft = false, arrowRight = false;
    uint8_t cursor = 0;         // bit n lights the underline of lower-row cell n
};

struct LedState
{
    bool arpOn = false, vocoder = false, write = false, exitShift = false;
    bool originalValue = false, timbre1 = false, timbre2 = false;
    int octaveDown = 0, octaveUp = 0;   // 0 dark, 1 green, 2 orange, 3 red
};

// The unit's front panel as a state machine: what each knob, dial, lever and
// button does to the programs, and what the LCD and LEDs show as a result.
// It knows nothing about audio or windows. It is not thread safe.
class Panel
{
public:
    Panel();

    void setBank (int bank);
    void setGenre (int genre);
    void setCategory (int category);
    void setFunction (int function);
    void turnKnob (int knob, float position);
    void pressButton (Button, bool down);
    void pushOctaveLever (int direction);
    void pushTimbreLever (int direction);
    void setVolumeKnob (float position) { volume = position; }
    void setTempoKnob (float position) { tempo = position; }

    void receiveProgramChange (int program);
    void receiveControlChange (int controller, int value);
    void advance (double seconds);

    LcdState lcd() const;
    LedState leds() const;

    int bankPosition() const { return bank; }
    int genrePosition() const { return genre; }
    int categoryPosition() const { return category; }
    int functionPosition() const { return function; }
    float knobPosition (int knob) const { return knobs[static_cast<size_t> (knob)]; }
    float volumeKnob() const { return volume; }
    float tempoKnob() const { return tempo; }
    bool buttonDown (Button button) const { return held[static_cast<size_t> (button)]; }

    const Program& program() const { return edit; }
    const Global& globals() const { return global; }
    // The TEMPO knob's range is not in the manual; 20 to 300 BPM is assumed.
    double tempoBpm() const { return 20.0 + 280.0 * tempo; }
    int octaveShift() const { return edit.common[P::Octave]; }
    uint32_t changeCount() const { return changes; }

    std::vector<uint8_t> save() const;
    bool load (const uint8_t* data, size_t size);

private:
    enum class View { Play, Page, Param, Message, WriteTarget, WriteDestination };

    EditContext context();
    int editTimbre() const;
    void selectFromDials();
    void loadProgram (int index);
    void rebuildPage();
    void showItem (const Item&);
    void setValue (const Item&, int value);
    void turnValueKnob (int knob, const Item&, float position);
    void stepActiveItem (int direction);
    void pressWrite();
    void runUtility (const Item&);
    void showMessage (const char* text, bool hold = false);
    const int16_t* storedCounterpart (const int16_t* value) const;
    bool inWriteFlow() const { return view == View::WriteTarget || view == View::WriteDestination; }

    std::array<Program, kNumPrograms> bankData;
    Program edit;
    Global global, storedGlobal;
    UtilityState utility;

    int bank = 0, genre = 0, category = 0, function = F_Assign;
    int current = 0;
    bool mismatch = false;
    int timbreSelect = 0;
    std::array<float, 3> knobs { 0.5f, 0.5f, 0.5f };
    std::array<bool, 3> caught { false, false, false };
    float volume = 0.8f, tempo = 0.36f;
    std::array<bool, 4> held {};
    bool audioInThru = false;

    View view = View::Play;
    size_t pageIndex = 0, itemIndex = 0;
    std::vector<Page> pages;
    std::vector<Item> items;
    Item active;
    bool activeValid = false;
    int activeKnob = -1;
    std::string message;
    bool messageHeld = false;
    double messageSeconds = 0;
    bool writeGlobal = false;
    int writeDestination = 0;
    double blink = 0;
    uint32_t changes = 1;
};
}
