#pragma once
#include <JuceHeader.h>
#include "../src/Compose.h"

// Simple built-in sounds so ideas can be heard straight away. The same code plays live and renders the WAV exports.
class PartSynth {
public:
    enum Part { Chords, Bass, Drums, Melody, NumParts };
    void prepare (double r) { rate = r; reset(); }
    void reset() { for (auto& v : voices) v.on = false; }
    void release() { for (auto& v : voices) if (v.on && v.part != Drums) v.len = juce::jmin (v.len, v.t); }
    void start (Part part, int pitch, float vel, double seconds, int delay)
    {
        Voice* pick = nullptr; for (auto& v : voices) if (! v.on) { pick = &v; break; }
        if (! pick) { pick = &voices[0]; for (auto& v : voices) if (v.t > pick->t) pick = &v; }
        auto& v = *pick; v = Voice(); v.on = true; v.part = part; v.pitch = pitch; v.vel = vel; v.delay = delay; v.len = (int) (seconds * rate); v.freq = 440.0 * std::pow (2.0, (pitch - 69) / 12.0); v.seed = (juce::uint32) (pitch * 7919 + 1); for (int k = 0; k < 3; ++k) v.ph[k] = k * .37 - std::floor (k * .37);
    }
    // adds n samples of one part into l and r
    void render (Part part, float* l, float* r, int n) { for (auto& v : voices) if (v.on && v.part == part) { if (part == Drums) drum (v, l, r, n); else tone (v, l, r, n); } }
private:
    struct Voice { bool on = false; Part part = Chords; int pitch = 60, delay = 0, t = 0, len = 0; float vel = 1; double freq = 440, ph[3] = {}; float s1[2] = {}, s2[2] = {}, hp = 0; juce::uint32 seed = 1; };
    std::array<Voice, 72> voices; double rate = 44100;

    static float saw (double& ph, double dt) { ph += dt; if (ph >= 1) ph -= 1; double x = 2 * ph - 1; if (ph < dt) { double t = ph / dt; x -= t + t - t * t - 1; } else if (ph > 1 - dt) { double t = (ph - 1) / dt; x -= t * t + t + t + 1; } return (float) x; }
    void tone (Voice& v, float* l, float* r, int n)
    {
        const bool bass = v.part == Bass, lead = v.part == Melody; const int att = (int) (rate * (bass ? .003 : .006)), rel = (int) (rate * (bass ? .04 : lead ? .2 : .12)); const float level = (bass ? .34f : lead ? .2f : .11f) * v.vel;
        const double d0 = v.freq / rate; const double det[3] = { d0, d0 * (bass ? .5 : 1.0046), d0 * (bass ? 1.0 : .9954) }; float g = 0, k = bass ? 1.1f : 1.3f;
        for (int i = 0; i < n; ++i) {
            if (v.delay > 0) { --v.delay; continue; }
            if ((v.t & 15) == 0 || i == 0) { const double s = v.t / rate; const double cut = bass ? 130 + 1500 * v.vel * std::exp (-s * 9) + v.freq * 2 : lead ? 1500 + 5200 * v.vel * std::exp (-s * 2.4) + v.freq : 500 + 3600 * v.vel * std::exp (-s * 3.2) + v.freq; g = (float) std::tan (juce::MathConstants<double>::pi * juce::jmin (.45, cut / rate)); }
            float env = juce::jmin (1.f, (float) v.t / (float) att) * (bass ? 1.f : lead ? .7f + .3f * (float) std::exp (-v.t / rate * 3) : .45f + .55f * (float) std::exp (-v.t / rate * 2.2)); if (v.t > v.len) { env *= 1.f - (float) (v.t - v.len) / (float) rel; if (env <= 0) { v.on = false; return; } }
            const float a = saw (v.ph[0], det[0]), b = saw (v.ph[1], det[1]), c = saw (v.ph[2], det[2]); float in[2] = { bass ? a * .7f + b * .6f : a * .7f + b, bass ? a * .7f + b * .6f : a * .7f + c };
            for (int q = 0; q < (bass ? 1 : 2); ++q) { const float h = (in[q] - (k + g) * v.s1[q] - v.s2[q]) / (1 + g * (g + k)); const float bp = g * h + v.s1[q]; v.s1[q] = g * h + bp; const float lp = g * bp + v.s2[q]; v.s2[q] = g * bp + lp; in[q] = lp; } if (bass) in[1] = in[0];
            l[i] += in[0] * env * level; r[i] += in[1] * env * level; ++v.t;
        }
    }
    // one kit per drum style, in the order of bl::drumStyles
    struct Kit { double kickHz, kickSweep, kickDecay, kickClick, kickDrive, snareHz, snareTone, snareDecay, clapDecay, hatDecay, openDecay, metal, crush; };
    static const Kit& kitOf (int i)
    {
        static const Kit k[] = {
            { 47, 5.6, 11,  .25, 1.0, 185, .50, 19, 20, 75, 13, .15, 0 },       // progressive house: round and clean
            { 52, 4.2, 14,  .45, 1.9, 205, .65, 15, 15, 62, 15, .35, .55 },     // French / cyberfunk: crunchy, squashed
            { 58, 3.2, 15,  .60, 1.4, 228, .75, 13, 24, 52, 10, .25, .30 },     // breakbeat: woody and loose
            { 43, 7.5, 8,   .55, 2.6, 170, .40, 26, 28, 95, 17, .70, .20 },     // techno: hard, long, metallic
            { 49, 2.6, 13,  .08, 0.8, 172, .45, 17, 14, 60, 12, .05, .15 },     // laid back: soft
            { 55, 3.8, 18,  .50, 1.2, 240, .55, 24, 26, 88, 18, .30, 0 },       // UK garage: short and snappy
            { 45, 3.4, 9.5, .10, 1.1, 180, .40, 21, 17, 68, 12, .10, .10 },     // deep house: warm and subby
            { 50, 8.5, 12,  .70, 1.7, 195, .45, 14, 13, 80, 11, .45, 0 } };     // trance: big click, bright
        return k[juce::jlimit (0, 7, i)];
    }
    int kit = 0;
public:
    void setKit (int k) { kit = k; }
private:
    void drum (Voice& v, float* l, float* r, int n)
    {
        const double tau = juce::MathConstants<double>::twoPi; const Kit& K = kitOf (kit); const auto sq = [] (double x) { return x - std::floor (x) < .5 ? 1.0 : -1.0; };
        for (int i = 0; i < n; ++i) {
            if (v.delay > 0) { --v.delay; continue; }
            const double t = v.t++ / rate; v.seed = v.seed * 1664525u + 1013904223u; const float w = (float) (int) v.seed / 2147483648.f; const float hp = w - v.hp; v.hp = w; double x = 0, life = .5, pan = 0;
            const auto metal = [&] { return (sq (t * 3215) + sq (t * 4337) + sq (t * 5479) + sq (t * 6791)) * .22; }; const auto conga = [&] (double f, double d) { return std::sin (tau * (f * t + .5 * (1 - std::exp (-t * 55)))) * std::exp (-t * d) * .5 + hp * .12 * std::exp (-t * 260); };
            switch (v.pitch) {
                case 36: x = std::tanh (std::sin (tau * (K.kickHz * t + K.kickSweep * (1 - std::exp (-t * 38)))) * std::exp (-t * K.kickDecay) * (1 + K.kickDrive * .6)) * 1.12 + hp * K.kickClick * std::exp (-t * 400); life = .7; break;
                case 38: x = std::sin (tau * (K.snareHz * t + 1.2 * (1 - std::exp (-t * 60)))) * std::exp (-t * 24) * K.snareTone + hp * .36 * std::exp (-t * K.snareDecay); break;
                case 39: x = hp * .42 * (t < .024 ? std::exp (-std::fmod (t, .008) * 260) : std::exp (-(t - .024) * K.clapDecay)); break;
                case 37: x = std::sin (tau * 1720 * t) * std::exp (-t * 120) * .5 + hp * .1 * std::exp (-t * 200); pan = -.3; break;
                case 42: x = (hp * .24 * (1 - K.metal * .5) + metal() * K.metal * .65) * std::exp (-t * K.hatDecay); pan = .12; break;
                case 46: x = (hp * .24 * (1 - K.metal * .5) + metal() * K.metal * .65) * std::exp (-t * K.openDecay); pan = .12; break;
                case 51: x = (metal() * .17 + hp * .07) * std::exp (-t * 7); life = 1; pan = .3; break;
                case 54: x = (hp * .13 + metal() * .14) * std::exp (-t * 26); pan = -.35; break;
                case 56: x = (sq (t * 562) + sq (t * 845)) * .15 * (.35 * std::exp (-t * 11) + .65 * std::exp (-t * 60)); pan = .25; break;
                case 62: x = conga (330, 42); pan = .35; break;
                case 63: x = conga (300, 15); pan = .35; break;
                case 64: x = conga (205, 13); pan = -.25; break;
                case 75: x = std::sin (tau * 2480 * t) * std::exp (-t * 85) * .4; pan = -.35; break;
                case 70: x = hp * .17 * juce::jmin (1.0, t / .012) * std::exp (-t * 48); pan = -.2; break;
                case 49: x = hp * .22 * std::exp (-t * 2.6); life = 2; break;
                default: { const double f = v.pitch == 41 ? 82 : v.pitch == 45 ? 110 : 146; x = std::sin (tau * (f * t + 1.6 * (1 - std::exp (-t * 30)))) * std::exp (-t * 12) * .7; } }
            if (t > life) { v.on = false; return; } if (K.crush > 0 && v.pitch != 36) x = x * (1 - K.crush) + std::tanh (x * 4) * .42 * K.crush; const float o = (float) x * v.vel * .62f; l[i] += o * (float) (1 - juce::jmax (0.0, pan)); r[i] += o * (float) (1 + juce::jmin (0.0, pan));
        }
    }
};
inline float pumpGain (double beat, float depth) { const double f = beat - std::floor (beat); return 1.f - depth * (float) std::pow (juce::jmax (0.0, 1.0 - f / .62), 1.6); }
