#pragma once
// MidiRip transcription engine. No JUCE dependency, so the CLI benchmark and the plugin run identical code.
#include <vector>
#include <string>
#include <functional>
#include <memory>
#include <atomic>

namespace rip {

struct Note { double start = 0, end = 0; int pitch = 60; float vel = 0.7f; };   // seconds, MIDI pitch, 0..1

enum class Mode { Synth, Chords, Keys, Piano, Guitar, Strings, Bass, Lead, Vocal, Drums, Count };
const char* modeName (Mode);

struct Audio { std::vector<std::vector<float>> ch; double rate = 44100;
               double seconds() const { return ch.empty() ? 0.0 : (double) ch[0].size() / rate; } };

struct Grid { int frames = 0; double hop = 256.0 / 22050.0; std::vector<float> note, onset;   // frames x 88
              float n (int t, int p) const { return note[(size_t) t * 88 + (size_t) p]; }
              float o (int t, int p) const { return onset[(size_t) t * 88 + (size_t) p]; } };

struct Analysis {                       // everything the sliders need, so re-decoding is instant
    Mode mode = Mode::Synth;
    double seconds = 0;
    Grid poly;
    std::vector<float> f0, conf; double f0Hop = 0.016;
    std::vector<float> flux, level; double fluxHop = 0.005;      // broadband attack strength / level in dB
    std::vector<float> spec; int specFrames = 0;                  // dB, 513 bins (0-5.5 kHz), same hop as poly
    struct Cand { Note n; float f[64]; float logit = 0, ds = 0, de = 0; };
    std::vector<Cand> cands;                                      // every possible note, scored by the checker
    struct Hit { double t; float lv; float f[80]; float p[5]; }; std::vector<Hit> hits;     // drums
    std::vector<Note> fixed;                                      // models that output notes directly
};

struct Params {
    float sensitivity = 0.5f;           // 0..1
    float minNoteMs = 50;
    float overtone = 0.5f;              // 0 = off .. 1 = aggressive
    float lengthScale = 1.0f;
    int   lowNote = 0, highNote = 127;
    // raw overrides for benchmarking; <0 means "use the mode's tuned value"
    float onsetThr = -1, frameThr = -1, shift = -999;
    int   passes = -1, energyTol = -1; bool raw = false, everyHit = true;
};

using Progress = std::function<bool (float, const char*)>;       // return false to cancel

class Engine {
public:
    Engine (const std::string& modelDir, const std::string& ortLibrary);
    ~Engine();
    std::shared_ptr<Analysis> analyse (const Audio&, Mode, Progress = {}, const Params& = {});
    static std::vector<Note> decode (const Analysis&, const Params&);
    void score (Analysis&); void scoreDrums (Analysis&);
private:
    struct Impl; std::unique_ptr<Impl> d;
};

struct Clean { double bpm = 120; double offsetBeats = 0; int gridDiv = 0; float quantise = 0; float swing = 0;   // gridDiv: steps per beat, 0 = off
               int root = 0; unsigned scaleMask = 0xfff; };
std::vector<Note> applyMusical (std::vector<Note>, const Clean&);
unsigned scaleMask (int scaleIndex); extern const char* const scaleNames[]; int numScales();
void detectKey (const std::vector<Note>&, int& root, int& scaleIndex);
bool writeMidi (const std::string& path, const std::vector<Note>&, double bpm, bool drums, const std::string& name);
std::vector<unsigned char> midiBytes (const std::vector<Note>&, double bpm, bool drums, const std::string& name);
std::vector<float> resample (const std::vector<float>&, double ratio);     // ratio = out rate / in rate
}
