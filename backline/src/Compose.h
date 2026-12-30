#pragma once
// BackLine songwriting engine: works out key, tempo and harmony from a MidiRip analysis, then writes parts to fit.
// No JUCE dependency, so tests and the plugin run identical code.
#include "../../src/Engine.h"
#include <array>
#include <string>
#include <vector>

namespace bl {

enum class Source { Mix, Instrument, Vocal, Bass, Count };
const char* sourceName (Source);
rip::Mode modeFor (Source);

using Chroma = std::array<float, 12>;

struct Tempo { double bpm = 0; float confidence = 0; double phase = 0; };      // phase: seconds of the first beat
struct Key { int root = 0, scale = 1; float confidence = 0; };                // scale: index into rip::scaleNames

struct Chord { double start = 0, len = 4; int root = 0, type = 0; bool locked = false; };   // beats from bar 1 of the loop; locked chords survive a reroll
const char* typeName (int type);  int numTypes();
std::string chordName (const Chord&, bool flats);
std::vector<int> chordTones (int root, int type);                             // pitch classes, root first
bool useFlats (const Key&);

struct Idea { std::vector<Chord> chords; float fit = 0; double beats = 16; };  // fit: 0..1, share of the audio's notes that sit well

struct Shape { int loopBars = 4; double slotBeats = 4; int style = 0; int seed = 0; };   // loopBars 0 = follow the whole part

// What the audio says about harmony, on a quarter-beat grid
class Harmony {
public:
    Harmony() = default;
    Harmony (const rip::Analysis&, Source, double bpm, double originSeconds);
    bool empty() const { return cells.empty(); }
    double beats() const { return (double) cells.size() / 4; }
    Chroma at (double startBeat, double lenBeats, double loopBeats, Chroma* low = nullptr) const;   // loopBeats > 0 folds every repeat together
private:
    std::vector<Chroma> cells, lows;
};

Tempo findTempo (const rip::Analysis&);
Key findKey (const rip::Analysis&, Source, const Harmony&);
std::vector<Idea> suggest (const Harmony&, const Key&, const Shape&, int count);
float chordFit (const Harmony&, const Chord&, double loopBeats);              // same scale as Idea::fit
std::vector<Chord> alternatives (const Harmony&, const Key&, const Idea&, int index, int count);
bool passingChord (const Harmony&, const Key&, Idea&, int index);             // splits a chord and leads into the next one
void refreshFit (const Harmony&, Idea&);

// ---- the Chords page: progressions written from nothing, no audio needed
struct Recipe { int style = 0, chords = 4; double slotBeats = 4; int colour = 0; int seed = 0; };   // seed 0 = the built-in library, anything else = freshly generated
extern const char* const colours[]; int numColours();                         // As written, Plain, Sevenths, Ninths, Suspended
std::vector<Idea> progressions (const Key&, const Recipe&, int count);
void reroll (const Key&, const Recipe&, Idea&, int index, unsigned seed);     // index -1 = every chord that isn't locked
void recolour (const Key&, Idea&, int colour);                                // leaves locked chords alone
void transpose (Idea&, int semitones);

// ---- parts
struct BeatNote { double start = 0, len = 1; int pitch = 60; float vel = .8f; };
struct Groove { int chordPattern = 0, voicing = 0, bassPattern = 0, drumStyle = 0; bool kick = true; int octave = 0, bassOctave = 0; int pedal = 0, tonic = 0; int melodyStyle = 0, melodyOctave = 0; int busy = 2; };   // pedal: 0 off, 1 hold the key note, 2 hold each chord's root
struct Style { const char* name; int chordPattern, voicing, bassPattern, drumStyle; bool rich; int melodyStyle; };
extern const Style styles[]; int numStyles();
extern const char* const chordPatterns[]; int numChordPatterns();
extern const char* const pedals[];        int numPedals();
extern const char* const voicings[];      int numVoicings();
extern const char* const bassPatterns[];  int numBassPatterns();
extern const char* const drumStyles[];    int numDrumStyles();
extern const char* const melodyStyles[];  int numMelodyStyles();

double partBeats (const Idea&);                                               // loop length of the written parts
std::vector<BeatNote> writeChords (const Idea&, const Groove&);
std::vector<BeatNote> writeBass   (const Idea&, const Key&, const Groove&);
extern const char* const busyNames[];     int numBusy();
// Like melodies, a groove is described by its seed. It listens to the bassline and to where chords change. Seed 0 is the original fixed pattern
std::vector<BeatNote> writeDrums  (const Idea&, const Groove&, const std::vector<BeatNote>& bass, int seed);
std::vector<int> suggestDrums     (const Idea&, const Groove&, const std::vector<BeatNote>& bass, int batch, int count);
std::vector<BeatNote> writeFirstDrums (const Idea&, const Groove&);
// A melody is fully described by its seed, so it adapts when a chord changes instead of being replaced
std::vector<BeatNote> writeMelody (const Idea&, const Key&, const Harmony&, const Groove&, int seed, float* cost = nullptr);
std::vector<int> suggestMelodies  (const Idea&, const Key&, const Harmony&, const Groove&, int batch, int count);      // seeds, best first
}
