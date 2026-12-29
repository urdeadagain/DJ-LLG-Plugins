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
    void drum (Voice& v, float* l, float* r, int n)
    {
        const double tau = juce::MathConstants<double>::twoPi;
        for (int i = 0; i < n; ++i) {
            if (v.delay > 0) { --v.delay; continue; }
            const double t = v.t++ / rate; v.seed = v.seed * 1664525u + 1013904223u; const float w = (float) (int) v.seed / 2147483648.f; const float hp = w - v.hp; v.hp = w; double x = 0, life = .5;
            switch (v.pitch) {
                case 36: x = std::sin (tau * (47 * t + 5.6 * (1 - std::exp (-t * 38)))) * std::exp (-t * 11) * 1.15 + hp * .25 * std::exp (-t * 400); break;
                case 38: x = std::sin (tau * (185 * t + 1.2 * (1 - std::exp (-t * 60)))) * std::exp (-t * 24) * .5 + hp * .34 * std::exp (-t * 19); break;
                case 39: x = hp * .42 * (t < .024 ? std::exp (-std::fmod (t, .008) * 260) : std::exp (-(t - .024) * 20)); break;
                case 37: x = std::sin (tau * 1720 * t) * std::exp (-t * 120) * .5 + hp * .1 * std::exp (-t * 200); break;
                case 42: x = hp * .24 * std::exp (-t * 75); break;
                case 46: x = hp * .24 * std::exp (-t * 13); break;
                case 70: x = hp * .17 * juce::jmin (1.0, t / .012) * std::exp (-t * 48); break;
                case 49: x = hp * .22 * std::exp (-t * 2.6); life = 2; break;
                default: { const double f = v.pitch == 41 ? 82 : v.pitch == 45 ? 110 : 146; x = std::sin (tau * (f * t + 1.6 * (1 - std::exp (-t * 30)))) * std::exp (-t * 12) * .7; } }
            if (t > life) { v.on = false; return; } const float o = (float) x * v.vel * .62f; l[i] += o; r[i] += o;
        }
    }
};
inline float pumpGain (double beat, float depth) { const double f = beat - std::floor (beat); return 1.f - depth * (float) std::pow (juce::jmax (0.0, 1.0 - f / .62), 1.6); }
