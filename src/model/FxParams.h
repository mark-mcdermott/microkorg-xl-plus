#pragma once

// Where each master effect keeps its parameters inside a program's effect
// block. Index 0 is always DRY/WET. The order is the manual's, which is taken
// to be the order knob 2 scrolls them in.
namespace xl::fx
{
enum { DryWet = 0 };

// The LFO block several effects share, as offsets from where it starts.
enum Lfo { LfoSync, LfoFreq, LfoNote, LfoWave, LfoShape, LfoKeySync, LfoPhase, LfoSize };

namespace comp { enum { EnvSel = 1, Sens, Attack, OutLevel }; }
namespace filter { enum { Type = 1, Cutoff, Reso, Trim, ModSource, ModInt, Response, Lfo, CtrlSource = Lfo + LfoSize }; }
namespace bandeq { enum { Trim = 1, B1Type, B4Type, B1Freq, B1Q, B1Gain, B2Freq, B2Q, B2Gain, B3Freq, B3Q, B3Gain, B4Freq, B4Q, B4Gain }; }
namespace dist { enum { Gain = 1, PreFreq, PreQ, PreGain, B1Freq, B1Q, B1Gain, B2Freq, B2Q, B2Gain, B3Freq, B3Q, B3Gain, OutLevel }; }
namespace decim { enum { PreLpf = 1, HiDamp, Fs, Bit, OutLevel, FsModInt, Lfo }; }
namespace delay { enum { Type = 1, BpmSync, TimeRatio, LeftMs, LeftNote, RightMs, RightNote, Feedback, HiDamp, Trim, Spread }; }
namespace lcr { enum { BpmSync = 1, TimeRatio, LeftMs, LeftNote, CentreMs, CentreNote, RightMs, RightNote, LeftLevel, CentreLevel, RightLevel, Feedback, Trim, Spread }; }
namespace pandelay { enum { BpmSync = 1, TimeRatio, LeftMs, LeftNote, RightMs, RightNote, Feedback, ModDepth, Lfo, LfoSpread = Lfo + LfoSize, HiDamp, Trim }; }
namespace moddelay { enum { BpmSync = 1, TimeRatio, LeftMs, LeftNote, RightMs, RightNote, Feedback, ModDepth, LfoFreq, LfoSpread }; }
namespace tape { enum { BpmSync = 1, TimeRatio, Tap1Ms, Tap1Note, Tap2Ms, Tap2Note, Tap1Level, Tap2Level, Feedback, HiDamp, LoDamp, Trim, Saturation, WowFreq, WowDepth, PreTone, Spread }; }
namespace chorus { enum { ModDepth = 1, LfoFreq, LfoSpread, PreDelayL, PreDelayR, Trim, HiEqGain }; }
namespace flanger { enum { Delay = 1, ModDepth, Feedback, Phase, Lfo, LfoSpread = Lfo + LfoSize, HiDamp }; }
namespace vibrato { enum { ModDepth = 1, Lfo, LfoSpread = Lfo + LfoSize }; }
namespace phaser { enum { Type = 1, Manual, ModDepth, Reso, Phase, Lfo, LfoSpread = Lfo + LfoSize, HiDamp }; }
namespace tremolo { enum { ModDepth = 1, Lfo, LfoSpread = Lfo + LfoSize }; }
namespace ringmod { enum { OscMode = 1, FixedFreq, NoteOffset, NoteFine, OscWave, LfoInt, Lfo, PreLpf = Lfo + LfoSize }; }
namespace grain { enum { BpmSync = 1, TimeRatio, DurationMs, DurationNote, LfoSync, LfoFreq, LfoNote, KeySync, IniPhase }; }
}
