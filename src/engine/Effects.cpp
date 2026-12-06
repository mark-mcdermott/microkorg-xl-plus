#include "Effects.h"

#include "../model/FxParams.h"
#include "../model/Menu.h"
#include "Units.h"

#include <algorithm>
#include <cmath>

namespace xl
{
using namespace units;

namespace
{
constexpr float kMaxDelaySeconds = 5.7f;

float onePoleCoefficient (float hz, double fs) { return 1.0f - std::exp (-kTwoPi * hz / static_cast<float> (fs)); }
float highDampHz (int percent) { return 20000.0f * std::pow (0.02f, percent / 100.0f); }
float lowDampHz (int percent) { return 20.0f * std::pow (50.0f, percent / 100.0f); }
float logFreq (int index) { return 20.0f * std::pow (1000.0f, index / 120.0f); }
float frac (float x) { return x - std::floor (x); }
}

float MasterFx::Line::read (float delaySamples) const
{
    const auto size = static_cast<int> (data.size());
    const float clamped = std::clamp (delaySamples, 1.0f, static_cast<float> (size - 2));
    const float position = static_cast<float> (write) - clamped;
    const float floored = std::floor (position);
    const float t = position - floored;
    int i0 = static_cast<int> (floored);
    while (i0 < 0) i0 += size;
    const int i1 = i0 + 1 >= size ? 0 : i0 + 1;
    return data[static_cast<size_t> (i0)] * (1.0f - t) + data[static_cast<size_t> (i1)] * t;
}

void MasterFx::Biquad::peaking (float hz, float q, float db, float fs)
{
    const float a = std::pow (10.0f, db / 40.0f);
    const float w = kTwoPi * std::min (hz, fs * 0.45f) / fs;
    const float alpha = std::sin (w) / (2.0f * q);
    const float a0 = 1.0f + alpha / a;
    b0 = (1.0f + alpha * a) / a0;
    b1 = -2.0f * std::cos (w) / a0;
    b2 = (1.0f - alpha * a) / a0;
    a1 = b1;
    a2 = (1.0f - alpha / a) / a0;
}

void MasterFx::Biquad::shelf (float hz, float db, bool high, float fs)
{
    const float a = std::pow (10.0f, db / 40.0f);
    const float w = kTwoPi * std::min (hz, fs * 0.45f) / fs;
    const float cs = std::cos (w);
    const float beta = std::sin (w) * std::sqrt (a) * 1.41421356f;
    const float sign = high ? -1.0f : 1.0f;
    const float a0 = (a + 1) + sign * (a - 1) * cs + beta;
    b0 = a * ((a + 1) - sign * (a - 1) * cs + beta) / a0;
    b1 = sign * 2 * a * ((a - 1) - sign * (a + 1) * cs) / a0;
    b2 = a * ((a + 1) - sign * (a - 1) * cs - beta) / a0;
    a1 = -sign * 2 * ((a - 1) + sign * (a + 1) * cs) / a0;
    a2 = ((a + 1) + sign * (a - 1) * cs - beta) / a0;
}

float MasterFx::Biquad::run (float x, int ch)
{
    const float y = b0 * x + z1[ch];
    z1[ch] = b1 * x - a1 * y + z2[ch];
    z2[ch] = b2 * x - a2 * y;
    return y;
}

void MasterFx::Svf::run (float x, float g, float k, int ch)
{
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float v3 = x - ic2[ch];
    const float v1 = a1 * ic1[ch] + a2 * v3;
    const float v2 = ic2[ch] + a2 * ic1[ch] + g * a2 * v3;
    ic1[ch] = 2.0f * v1 - ic1[ch];
    ic2[ch] = 2.0f * v2 - ic2[ch];
    lp = v2;
    bp = v1;
    hp = x - k * v1 - v2;
}

float MasterFx::Sweep::value (int wave, float shape, float offset)
{
    const float ph = frac (phase + offset);
    float v = 0;
    switch (wave)
    {
        case 0: v = 1.0f - 2.0f * ph; break;
        case 1: v = ph < 0.5f ? 1.0f : -1.0f; break;
        case 2: v = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
        case 3: v = std::sin (kTwoPi * ph); break;
        default: v = offset == 0.0f ? held : heldSpread; break;
    }
    if (shape != 0.0f) v = std::copysign (std::pow (std::abs (v), std::exp2 (-shape / 32.0f)), v);
    return v;
}

void MasterFx::Sweep::advance (float cycles)
{
    phase += cycles;
    if (phase < 1.0f) return;
    phase -= std::floor (phase);
    auto random = [this]
    {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float> (seed >> 8) / 8388608.0f - 1.0f;
    };
    held = random();
    heldSpread = random();
}

void MasterFx::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& line : lines) line.resize (static_cast<int> (kMaxDelaySeconds * sampleRate) + 8);
    clearState();
}

void MasterFx::clearState()
{
    for (auto& line : lines) std::fill (line.data.begin(), line.data.end(), 0.0f);
    eq = {};
    svf = {};
    for (auto& s : smoothed) s = 0;
    for (auto& d : damp) d[0] = d[1] = 0;
    for (auto& a : allpass) std::fill (std::begin (a), std::end (a), 0.0f);
    envelope[0] = envelope[1] = held[0] = held[1] = feedback[0] = feedback[1] = 0;
    holdPhase = carrier = control = 0;
    grainPos = 0;
}

void MasterFx::setParams (const int16_t* block)
{
    if (block[0] != type)
    {
        type = block[0];
        clearState();
    }
    std::copy (block + 3, block + 3 + kMaxFxParams, p.begin());
    const auto rate = static_cast<float> (fs);
    if (type == FX_BandEq)
    {
        using namespace fx::bandeq;
        for (size_t band = 0; band < 4; ++band)
        {
            const float hz = logFreq (p[B1Freq + 3 * band]);
            const float db = p[B1Gain + 3 * band] / 2.0f;
            const bool shelving = (band == 0 && p[B1Type] != 0) || (band == 3 && p[B4Type] != 0);
            if (shelving) eq[band].shelf (hz, db, band == 3, rate);
            else eq[band].peaking (hz, p[B1Q + 3 * band] / 10.0f, db, rate);
        }
    }
    else if (type == FX_Distortion)
    {
        using namespace fx::dist;
        eq[0].peaking (logFreq (p[PreFreq]), p[PreQ] / 10.0f, p[PreGain] / 2.0f, rate);
        for (size_t band = 0; band < 3; ++band)
            eq[band + 1].peaking (logFreq (p[B1Freq + 3 * band]), p[B1Q + 3 * band] / 10.0f, p[B1Gain + 3 * band] / 2.0f, rate);
    }
    else if (type == FX_Chorus)
    {
        eq[0].shelf (4000.0f, p[fx::chorus::HiEqGain] / 2.0f, true, rate);
    }
}

float MasterFx::lfoRate (int base, const FxContext& context) const
{
    const double hz = p[static_cast<size_t> (base + fx::LfoSync)] != 0
                          ? context.bpm / 60.0 / kSyncNoteBeats[p[static_cast<size_t> (base + fx::LfoNote)]]
                          : lfoHz (p[static_cast<size_t> (base + fx::LfoFreq)]);
    return static_cast<float> (hz / fs);
}

float MasterFx::delaySamples (int ms, int note, bool sync, const FxContext& context) const
{
    // TM RATIO sits right after BPM SYNC in every delay type.
    const double seconds = sync ? kDelayNoteBeats[note] * 60.0 / context.bpm : ms / 1000.0;
    return static_cast<float> (std::min<double> (seconds, kMaxDelaySeconds - 0.05) * fs);
}

void MasterFx::process (float* left, float* right, int numSamples, const FxContext& context)
{
    if (type == FX_Off) return;
    const float wet = p[fx::DryWet] / 100.0f;
    const float dry = 1.0f - wet;
    const auto rate = static_cast<float> (fs);
    auto mix = [&] (int i, float w0, float w1)
    {
        left[i] = dry * left[i] + wet * w0;
        right[i] = dry * right[i] + wet * w1;
    };
    auto glide = [this] (int index, float target)
    {
        if (smoothed[index] <= 0) smoothed[index] = target;
        smoothed[index] += (target - smoothed[index]) * 0.0006f;
        return smoothed[index];
    };
    auto syncLfo = [&] (int base)
    {
        if (context.noteStarted && p[static_cast<size_t> (base + fx::LfoKeySync)] != 0)
            lfo.phase = p[static_cast<size_t> (base + fx::LfoPhase)] / 360.0f;
    };
    auto lfoValue = [&] (int base, float offset)
    {
        return lfo.value (p[static_cast<size_t> (base + fx::LfoWave)], p[static_cast<size_t> (base + fx::LfoShape)], offset);
    };

    switch (type)
    {
        case FX_Compressor:
        {
            using namespace fx::comp;
            const float attack = onePoleCoefficient (1000.0f / (p[Attack] / 10.0f) / kTwoPi, fs);
            const float release = onePoleCoefficient (1.0f, fs);
            const float threshold = -p[Sens] / 127.0f * 36.0f;
            const float makeup = levelGain (p[OutLevel]) * 1.6f * decibelsToGain (-threshold * 0.35f);
            for (int i = 0; i < numSamples; ++i)
            {
                float in[2] = { std::abs (left[i]), std::abs (right[i]) };
                if (p[EnvSel] == 0) in[0] = in[1] = std::max (in[0], in[1]);
                float gain[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    envelope[ch] += (in[ch] - envelope[ch]) * (in[ch] > envelope[ch] ? attack : release);
                    const float over = 20.0f * std::log10 (std::max (envelope[ch], 1.0e-5f)) - threshold;
                    gain[ch] = makeup * (over > 0 ? decibelsToGain (-over * 0.75f) : 1.0f);
                }
                mix (i, left[i] * gain[0], right[i] * gain[1]);
            }
            break;
        }
        case FX_Filter:
        {
            using namespace fx::filter;
            syncLfo (Lfo);
            const float inc = lfoRate (Lfo, context);
            const float trim = levelGain (p[Trim]);
            const float k = 2.0f - 1.96f * p[Reso] / 127.0f;
            const float response = onePoleCoefficient (0.5f * std::pow (400.0f, 1.0f - p[Response] / 127.0f), fs);
            for (int i = 0; i < numSamples; ++i)
            {
                const float source = p[ModSource] == 0 ? lfoValue (Lfo, 0) : context.controlSources[p[CtrlSource]];
                control += (source - control) * response;
                lfo.advance (inc);
                const float hz = std::min (cutoffHz (p[Cutoff] + p[ModInt] / 63.0f * 127.0f * control), rate * 0.45f);
                const float g = std::tan (kPi * hz / rate);
                float out[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float x = (ch == 0 ? left[i] : right[i]) * trim;
                    svf[0].run (x, g, k, ch);
                    const float lp12 = svf[0].lp, hp = svf[0].hp, bp = svf[0].bp;
                    svf[1].run (lp12, g, 1.4f, ch);
                    const float choices[] = { svf[1].lp, 0.5f * (lp12 + svf[1].lp), lp12, hp, bp };
                    out[ch] = choices[p[Type]];
                }
                mix (i, out[0], out[1]);
            }
            break;
        }
        case FX_BandEq:
        {
            const float trim = levelGain (p[fx::bandeq::Trim]);
            for (int i = 0; i < numSamples; ++i)
            {
                float out[2] = { left[i] * trim, right[i] * trim };
                for (int ch = 0; ch < 2; ++ch)
                    for (auto& band : eq) out[ch] = band.run (out[ch], ch);
                mix (i, out[0], out[1]);
            }
            break;
        }
        case FX_Distortion:
        {
            using namespace fx::dist;
            const float drive = 1.0f + 40.0f * levelGain (p[Gain]);
            const float level = levelGain (p[OutLevel]);
            for (int i = 0; i < numSamples; ++i)
            {
                float out[2] = { left[i], right[i] };
                for (int ch = 0; ch < 2; ++ch)
                {
                    float x = std::tanh (eq[0].run (out[ch], ch) * drive);
                    for (size_t band = 1; band < 4; ++band) x = eq[band].run (x, ch);
                    out[ch] = x * level;
                }
                mix (i, out[0], out[1]);
            }
            break;
        }
        case FX_Decimator:
        {
            using namespace fx::decim;
            syncLfo (Lfo);
            const float inc = lfoRate (Lfo, context);
            const float steps = std::exp2 (static_cast<float> (p[Bit] - 1));
            const float level = levelGain (p[OutLevel]) * 1.6f;
            const float damping = onePoleCoefficient (highDampHz (p[HiDamp]), fs);
            for (int i = 0; i < numSamples; ++i)
            {
                const float hz = p[Fs] * 100.0f * std::exp2 (p[FsModInt] / 63.0f * 2.0f * lfoValue (Lfo, 0));
                lfo.advance (inc);
                const float pre = p[PreLpf] != 0 ? onePoleCoefficient (std::min (hz * 0.5f, rate * 0.45f), fs) : 1.0f;
                damp[1][0] += (left[i] - damp[1][0]) * pre;
                damp[1][1] += (right[i] - damp[1][1]) * pre;
                holdPhase += hz / rate;
                if (holdPhase >= 1.0f)
                {
                    holdPhase -= std::floor (holdPhase);
                    held[0] = std::round (damp[1][0] * steps) / steps;
                    held[1] = std::round (damp[1][1] * steps) / steps;
                }
                damp[0][0] += (held[0] - damp[0][0]) * damping;
                damp[0][1] += (held[1] - damp[0][1]) * damping;
                mix (i, damp[0][0] * level, damp[0][1] * level);
            }
            break;
        }
        case FX_Delay:
        case FX_PanDelay:
        case FX_ModDelay:
        {
            // The three share a layout up to FEEDBACK; what follows differs.
            using namespace fx::delay;
            const bool plain = type == FX_Delay;
            const bool sync = p[plain ? BpmSync : fx::pandelay::BpmSync] != 0;
            const int first = plain ? LeftMs : fx::pandelay::LeftMs;
            const float ratio = p[plain ? TimeRatio : fx::pandelay::TimeRatio] / 1000.0f;
            const float targetL = delaySamples (p[first], p[first + 1], sync, context) * ratio;
            const float targetR = delaySamples (p[first + 2], p[first + 3], sync, context) * ratio;
            const float amount = p[plain ? Feedback : fx::pandelay::Feedback] / 127.0f * 0.98f;
            const int dampPercent = plain ? p[HiDamp] : type == FX_PanDelay ? p[fx::pandelay::HiDamp] : 0;
            const float damping = onePoleCoefficient (highDampHz (dampPercent), fs);
            const float trim = plain ? levelGain (p[Trim]) : type == FX_PanDelay ? levelGain (p[fx::pandelay::Trim]) : 1.0f;
            const float width = plain ? p[Spread] / 127.0f : 1.0f;
            const bool cross = plain && p[Type] != 0;
            const float depth = plain ? 0.0f : p[fx::pandelay::ModDepth] / 127.0f;
            float inc = 0, offset = 0;
            if (type == FX_PanDelay)
            {
                syncLfo (fx::pandelay::Lfo);
                inc = lfoRate (fx::pandelay::Lfo, context);
                offset = p[fx::pandelay::LfoSpread] / 360.0f;
            }
            else if (type == FX_ModDelay)
            {
                inc = static_cast<float> (lfoHz (p[fx::moddelay::LfoFreq]) / fs);
                offset = p[fx::moddelay::LfoSpread] / 360.0f;
            }
            for (int i = 0; i < numSamples; ++i)
            {
                float timeL = glide (0, targetL), timeR = glide (1, targetR);
                float lfoL = 0, lfoR = 0;
                if (type == FX_PanDelay) { lfoL = lfoValue (fx::pandelay::Lfo, 0); lfoR = lfoValue (fx::pandelay::Lfo, offset); }
                if (type == FX_ModDelay)
                {
                    lfoL = lfo.value (3, 0, 0);
                    lfoR = lfo.value (3, 0, offset);
                    timeL += depth * 0.003f * rate * (1.0f + lfoL);
                    timeR += depth * 0.003f * rate * (1.0f + lfoR);
                }
                lfo.advance (inc);
                const float tapL = lines[0].read (timeL), tapR = lines[1].read (timeR);
                damp[0][0] += (tapL - damp[0][0]) * damping;
                damp[0][1] += (tapR - damp[0][1]) * damping;
                lines[0].push (left[i] * trim + (cross ? damp[0][1] : damp[0][0]) * amount);
                lines[1].push (right[i] * trim + (cross ? damp[0][0] : damp[0][1]) * amount);
                float outL = tapL * (0.5f + 0.5f * width) + tapR * (0.5f - 0.5f * width);
                float outR = tapR * (0.5f + 0.5f * width) + tapL * (0.5f - 0.5f * width);
                if (type == FX_PanDelay)
                {
                    outL *= 1.0f - depth * 0.5f * (1.0f - lfoL);
                    outR *= 1.0f - depth * 0.5f * (1.0f + lfoR);
                }
                mix (i, outL, outR);
            }
            break;
        }
        case FX_LcrDelay:
        {
            using namespace fx::lcr;
            const bool sync = p[BpmSync] != 0;
            const float ratio = p[TimeRatio] / 1000.0f;
            const float targets[3] = { delaySamples (p[LeftMs], p[LeftNote], sync, context) * ratio,
                                       delaySamples (p[CentreMs], p[CentreNote], sync, context) * ratio,
                                       delaySamples (p[RightMs], p[RightNote], sync, context) * ratio };
            const float levels[3] = { levelGain (p[LeftLevel]), levelGain (p[CentreLevel]), levelGain (p[RightLevel]) };
            const float amount = p[Feedback] / 127.0f * 0.98f;
            const float trim = levelGain (p[Trim]);
            const float width = p[Spread] / 127.0f;
            for (int i = 0; i < numSamples; ++i)
            {
                const float tapL = lines[0].read (glide (0, targets[0])) * levels[0];
                const float tapC = lines[0].read (glide (1, targets[1]));
                const float tapR = lines[0].read (glide (2, targets[2])) * levels[2];
                lines[0].push (0.5f * (left[i] + right[i]) * trim + tapC * amount);
                const float centre = tapC * levels[1] * 0.7071f;
                mix (i, tapL * (0.5f + 0.5f * width) + tapR * (0.5f - 0.5f * width) + centre,
                     tapR * (0.5f + 0.5f * width) + tapL * (0.5f - 0.5f * width) + centre);
            }
            break;
        }
        case FX_TapeEcho:
        {
            using namespace fx::tape;
            const bool sync = p[BpmSync] != 0;
            const float ratio = p[TimeRatio] / 1000.0f;
            const float target1 = delaySamples (p[Tap1Ms], p[Tap1Note], sync, context) * ratio;
            const float target2 = delaySamples (p[Tap2Ms], p[Tap2Note], sync, context) * ratio;
            const float level1 = levelGain (p[Tap1Level]), level2 = levelGain (p[Tap2Level]);
            const float amount = p[Feedback] / 127.0f * 1.05f;
            const float high = onePoleCoefficient (highDampHz (p[HiDamp]), fs);
            const float low = onePoleCoefficient (lowDampHz (p[LoDamp]), fs);
            const float tone = onePoleCoefficient (1500.0f, fs);
            const float brightness = (p[PreTone] - 64) / 64.0f;
            const float trim = levelGain (p[Trim]);
            const float saturation = 1.0f + 5.0f * p[Saturation] / 127.0f;
            const float wow = p[WowDepth] / 127.0f * 0.002f * rate;
            const float inc = static_cast<float> (lfoHz (p[WowFreq]) / fs);
            const float width = p[Spread] / 127.0f;
            for (int i = 0; i < numSamples; ++i)
            {
                const float wobble = wow * (1.0f + lfo.value (3, 0, 0));
                lfo.advance (inc);
                const float tap1 = lines[0].read (glide (0, target1) + wobble);
                const float tap2 = lines[0].read (glide (1, target2) + wobble);
                float in = 0.5f * (left[i] + right[i]) * trim;
                damp[0][1] += (in - damp[0][1]) * tone;
                in = brightness < 0 ? in + (damp[0][1] - in) * -brightness : in + (in - damp[0][1]) * brightness;
                float loop = tap1 * level1 + tap2 * level2;
                damp[0][0] += (loop - damp[0][0]) * high;
                damp[1][0] += (damp[0][0] - damp[1][0]) * low;
                loop = damp[0][0] - damp[1][0];
                lines[0].push (std::tanh ((in + loop * amount) * saturation) / saturation);
                const float echo1 = tap1 * level1, echo2 = tap2 * level2;
                mix (i, echo1 * (0.5f + 0.5f * width) + echo2 * (0.5f - 0.5f * width),
                     echo2 * (0.5f + 0.5f * width) + echo1 * (0.5f - 0.5f * width));
            }
            break;
        }
        case FX_Chorus:
        case FX_Flanger:
        case FX_Vibrato:
        {
            float base[2], depth, amount = 0, damping = 1.0f, trim = 1.0f, inc = 0, offset = 0;
            int lfoBase = -1;
            if (type == FX_Chorus)
            {
                using namespace fx::chorus;
                base[0] = p[PreDelayL] / 10000.0f * rate;
                base[1] = p[PreDelayR] / 10000.0f * rate;
                depth = p[ModDepth] / 127.0f * 0.006f * rate;
                trim = levelGain (p[Trim]);
                inc = static_cast<float> (lfoHz (p[LfoFreq]) / fs);
                offset = p[LfoSpread] / 360.0f;
            }
            else if (type == FX_Flanger)
            {
                using namespace fx::flanger;
                base[0] = base[1] = p[Delay] / 10000.0f * rate;
                depth = p[ModDepth] / 127.0f * 0.004f * rate;
                amount = p[Feedback] / 127.0f * 0.95f * (p[Phase] != 0 ? -1.0f : 1.0f);
                damping = onePoleCoefficient (highDampHz (p[HiDamp]), fs);
                lfoBase = Lfo;
                offset = p[LfoSpread] / 360.0f;
            }
            else
            {
                using namespace fx::vibrato;
                base[0] = base[1] = 0.001f * rate;
                depth = p[ModDepth] / 127.0f * 0.006f * rate;
                lfoBase = Lfo;
                offset = p[LfoSpread] / 360.0f;
            }
            if (lfoBase >= 0) { syncLfo (lfoBase); inc = lfoRate (lfoBase, context); }
            for (int i = 0; i < numSamples; ++i)
            {
                const float lfoL = lfoBase >= 0 ? lfoValue (lfoBase, 0) : lfo.value (2, 0, 0);
                const float lfoR = lfoBase >= 0 ? lfoValue (lfoBase, offset) : lfo.value (2, 0, offset);
                lfo.advance (inc);
                float out[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto c = static_cast<size_t> (ch);
                    const float x = (ch == 0 ? left[i] : right[i]) * trim;
                    out[ch] = lines[c].read (base[ch] + 2.0f + depth * 0.5f * (1.0f + (ch == 0 ? lfoL : lfoR)));
                    damp[0][ch] += (out[ch] - damp[0][ch]) * damping;
                    lines[c].push (x + damp[0][ch] * amount);
                    if (type == FX_Chorus) out[ch] = eq[0].run (out[ch], ch);
                }
                mix (i, out[0], out[1]);
            }
            break;
        }
        case FX_Phaser:
        {
            using namespace fx::phaser;
            syncLfo (Lfo);
            const float inc = lfoRate (Lfo, context);
            const float offset = p[LfoSpread] / 360.0f;
            const float resonance = p[Reso] / 127.0f * 0.9f;
            const float sign = p[Phase] != 0 ? -1.0f : 1.0f;
            const float depth = p[ModDepth] / 127.0f * 2.0f;
            // BLUE is modelled as four matched stages, U_VB as four staggered ones.
            static constexpr float stagger[2][4] = { { 1, 1, 1, 1 }, { 0.6f, 1.15f, 2.0f, 3.7f } };
            const float damping = onePoleCoefficient (highDampHz (p[HiDamp]), fs);
            for (int i = 0; i < numSamples; ++i)
            {
                const float mod[2] = { lfoValue (Lfo, 0), lfoValue (Lfo, offset) };
                lfo.advance (inc);
                float out[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float centre = 200.0f * std::exp2 (p[Manual] / 127.0f * 4.0f + depth * mod[ch]);
                    float x = (ch == 0 ? left[i] : right[i]) + feedback[ch] * resonance;
                    for (int stage = 0; stage < 4; ++stage)
                    {
                        const float t = std::tan (kPi * std::min (centre * stagger[p[Type]][stage], rate * 0.45f) / rate);
                        const float a = (t - 1.0f) / (t + 1.0f);
                        const float y = a * x + allpass[ch][stage];
                        allpass[ch][stage] = x - a * y;
                        x = y;
                    }
                    damp[0][ch] += (x - damp[0][ch]) * damping;
                    feedback[ch] = damp[0][ch];
                    out[ch] = x * sign;
                }
                mix (i, out[0], out[1]);
            }
            break;
        }
        case FX_Tremolo:
        {
            using namespace fx::tremolo;
            syncLfo (Lfo);
            const float inc = lfoRate (Lfo, context);
            const float offset = p[LfoSpread] / 360.0f;
            const float depth = p[ModDepth] / 127.0f;
            for (int i = 0; i < numSamples; ++i)
            {
                const float gainL = 1.0f - depth * 0.5f * (1.0f + lfoValue (Lfo, 0));
                const float gainR = 1.0f - depth * 0.5f * (1.0f + lfoValue (Lfo, offset));
                lfo.advance (inc);
                mix (i, left[i] * gainL, right[i] * gainR);
            }
            break;
        }
        case FX_RingMod:
        {
            using namespace fx::ringmod;
            syncLfo (Lfo);
            const float inc = lfoRate (Lfo, context);
            const float baseHz = p[OscMode] == 0 ? p[FixedFreq] * 10.0f
                                                 : context.noteHz * std::exp2 ((p[NoteOffset] + p[NoteFine] / 100.0f) / 12.0f);
            const float filter = onePoleCoefficient (cutoffHz (p[PreLpf]), fs);
            for (int i = 0; i < numSamples; ++i)
            {
                const float hz = baseHz * std::exp2 (p[LfoInt] / 63.0f * 2.0f * lfoValue (Lfo, 0));
                lfo.advance (inc);
                carrier = frac (carrier + std::min (hz, rate * 0.45f) / rate);
                const float osc = p[OscWave] == 0 ? 2.0f * carrier - 1.0f
                                : p[OscWave] == 1 ? (carrier < 0.5f ? 4.0f * carrier - 1.0f : 3.0f - 4.0f * carrier)
                                                  : std::sin (kTwoPi * carrier);
                damp[0][0] += (left[i] - damp[0][0]) * filter;
                damp[0][1] += (right[i] - damp[0][1]) * filter;
                mix (i, damp[0][0] * osc, damp[0][1] * osc);
            }
            break;
        }
        case FX_GrainShifter:
        {
            using namespace fx::grain;
            if (context.noteStarted && p[KeySync] != 0) lfo.phase = p[IniPhase] / 360.0f;
            const double cycleHz = p[LfoSync] != 0 ? context.bpm / 60.0 / kSyncNoteBeats[p[LfoNote]] : lfoHz (p[LfoFreq]);
            const float inc = static_cast<float> (cycleHz / fs);
            const float ratio = p[TimeRatio] / 1000.0f;
            const int length = std::max (64, static_cast<int> (delaySamples (p[DurationMs], p[DurationNote], p[BpmSync] != 0, context) * ratio));
            const int size = static_cast<int> (lines[0].data.size());
            for (int i = 0; i < numSamples; ++i)
            {
                lines[0].push (0.5f * (left[i] + right[i]));
                lfo.advance (inc);
                if (lfo.phase < lastLfoPhase)
                {
                    grainLength = std::min (length, size - 8);
                    grainStart = (lines[0].write - grainLength + size) % size;
                    grainPos = 0;
                }
                lastLfoPhase = lfo.phase;
                const float edge = static_cast<float> (std::min (grainPos, grainLength - grainPos)) / 32.0f;
                const float sample = lines[0].data[static_cast<size_t> ((grainStart + grainPos) % size)] * std::min (1.0f, edge);
                if (++grainPos >= grainLength) grainPos = 0;
                mix (i, sample, sample);
            }
            break;
        }
        default: break;
    }
}
}
