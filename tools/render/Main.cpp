// Command-line access to the engine for fitting patches to recordings.
//
//   xl_render describe                         parameter names and ranges as JSON
//   xl_render dump <program 0-127>             a program's stand-in as patch text
//   xl_render render <patch> <notes> <out.wav> [seconds] [bpm]
//
// Patch text is every common value followed by both timbres' values, as
// whitespace-separated integers. The notes file has lines of
// "n start duration note velocity" (seconds, velocity 0 to 1) and
// "b time amount" (pitch wheel from -1 to 1, ramped between points).

#include "engine/Synth.h"
#include "model/Factory.h"
#include "model/Menu.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr double kSampleRate = 44100.0;
constexpr int kBlock = 64;

struct Event { double time; bool on; int note; float velocity; };

void describe()
{
    std::printf ("{\"timbre\":[");
    for (int id = 0; id < xl::T::Count; ++id)
    {
        const auto& def = xl::timbreDef (id);
        std::printf ("%s{\"name\":\"%s\",\"min\":%d,\"max\":%d}", id ? "," : "", def.name, def.min, def.max);
    }
    std::printf ("],\"common\":[");
    for (int id = 0; id < xl::P::Fx1Type; ++id)
    {
        const auto& def = xl::commonDef (id);
        std::printf ("%s{\"name\":\"%s\",\"min\":%d,\"max\":%d}", id ? "," : "", def.name, def.min, def.max);
    }
    std::printf ("],\"fxOffsets\":[%d,%d],\"fx\":[", static_cast<int> (xl::P::Fx1Type), static_cast<int> (xl::P::Fx2Type));
    for (int type = 0; type < xl::FX_Count; ++type)
    {
        const auto& def = xl::fxType (type);
        std::printf ("%s{\"name\":\"%s\",\"params\":[", type ? "," : "", def.name);
        bool first = true;
        for (const auto& param : def.params)
        {
            std::printf ("%s{\"name\":\"%s\",\"min\":%d,\"max\":%d,\"initial\":%d}", first ? "" : ",", param.name, param.min, param.max, param.initial);
            first = false;
        }
        std::printf ("]}");
    }
    std::printf ("]}\n");
}

void dump (int index)
{
    const auto program = xl::standInProgram (index);
    for (auto value : program.common) std::printf ("%d ", value);
    for (const auto& timbre : program.timbre)
        for (auto value : timbre) std::printf ("%d ", value);
    std::printf ("\n");
}

bool readPatch (const char* path, xl::Program& program)
{
    std::ifstream in (path);
    int value = 0;
    for (auto& slot : program.common) { if (! (in >> value)) return false; slot = static_cast<int16_t> (value); }
    for (auto& timbre : program.timbre)
        for (auto& slot : timbre) { if (! (in >> value)) return false; slot = static_cast<int16_t> (value); }
    return true;
}

void writeWav (const char* path, const std::vector<float>& left, const std::vector<float>& right)
{
    std::ofstream out (path, std::ios::binary);
    const auto frames = static_cast<uint32_t> (left.size());
    const uint32_t dataBytes = frames * 4, rate = static_cast<uint32_t> (kSampleRate);
    auto u32 = [&out] (uint32_t v) { out.write (reinterpret_cast<const char*> (&v), 4); };
    auto u16 = [&out] (uint16_t v) { out.write (reinterpret_cast<const char*> (&v), 2); };
    out.write ("RIFF", 4); u32 (36 + dataBytes); out.write ("WAVEfmt ", 8);
    u32 (16); u16 (1); u16 (2); u32 (rate); u32 (rate * 4); u16 (4); u16 (16);
    out.write ("data", 4); u32 (dataBytes);
    for (uint32_t i = 0; i < frames; ++i)
        for (float sample : { left[i], right[i] })
            u16 (static_cast<uint16_t> (static_cast<int16_t> (std::clamp (sample, -1.0f, 1.0f) * 32767.0f)));
}

int render (int argc, char* argv[])
{
    xl::Program program;
    if (! readPatch (argv[2], program)) { std::fprintf (stderr, "bad patch file\n"); return 1; }
    std::vector<Event> events;
    std::ifstream notes (argv[3]);
    std::vector<std::pair<double, float>> bends;
    double start = 0, duration = 0, velocity = 0, end = 0;
    int note = 0;
    char kind = 0;
    while (notes >> kind)
    {
        if (kind == 'b' && notes >> start >> velocity) bends.emplace_back (start, static_cast<float> (velocity));
        else if (kind == 'n' && notes >> start >> duration >> note >> velocity)
        {
            events.push_back ({ start, true, note, static_cast<float> (velocity) });
            events.push_back ({ start + duration, false, note, 0.0f });
            end = std::max (end, start + duration);
        }
        else break;
    }
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
    const double seconds = argc > 5 ? std::atof (argv[5]) : end + 2.0;

    xl::Synth synth;
    synth.prepare (kSampleRate);
    synth.setProgram (program, xl::factoryGlobal());
    synth.setTempo (argc > 6 ? std::atof (argv[6]) : 120.0);
    synth.setVolume (1.0f);

    const auto total = static_cast<size_t> (seconds * kSampleRate);
    std::vector<float> left (total + kBlock), right (total + kBlock);
    size_t next = 0, bend = 0;
    for (size_t position = 0; position < total; position += kBlock)
    {
        const double time = static_cast<double> (position) / kSampleRate;
        while (bend + 1 < bends.size() && bends[bend + 1].first <= time) ++bend;
        if (! bends.empty())
        {
            const auto& from = bends[bend];
            const auto& to = bends[std::min (bend + 1, bends.size() - 1)];
            const double span = to.first - from.first;
            const double along = span > 0 ? std::clamp ((time - from.first) / span, 0.0, 1.0) : 0.0;
            synth.pitchBend (from.second + (to.second - from.second) * static_cast<float> (along));
        }
        for (; next < events.size() && events[next].time <= time; ++next)
        {
            if (events[next].on) synth.noteOn (events[next].note, events[next].velocity, 1);
            else synth.noteOff (events[next].note, 1);
        }
        synth.render (left.data() + position, right.data() + position, kBlock);
    }
    left.resize (total);
    right.resize (total);
    writeWav (argv[4], left, right);
    return 0;
}
}

int main (int argc, char* argv[])
{
    if (argc >= 2 && std::strcmp (argv[1], "describe") == 0) { describe(); return 0; }
    if (argc >= 3 && std::strcmp (argv[1], "dump") == 0) { dump (std::atoi (argv[2])); return 0; }
    if (argc >= 5 && std::strcmp (argv[1], "render") == 0) return render (argc, argv);
    std::fprintf (stderr, "usage: xl_render describe | dump <program> | render <patch> <notes> <out.wav> [seconds] [bpm]\n");
    return 2;
}
