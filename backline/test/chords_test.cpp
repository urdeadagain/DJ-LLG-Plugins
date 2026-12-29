// chords_test: checks every progression the Chords page can write. Needs no audio or models.
#include "../src/Compose.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
using namespace bl;
static int bad = 0; static void ok (bool b, const char* what, const std::string& where = {}) { if (! b && bad++ < 15) std::printf ("BAD %s  %s\n", what, where.c_str()); }
static std::string names (const Idea& I, const Key& k) { std::string s; for (auto& c : I.chords) s += chordName (c, useFlats (k)) + " "; return s; }
int main (int n, char**)
{
    long made = 0, rolls = 0, stuck = 0, outside = 0, notes = 0;
    for (int st = 0; st < numStyles(); ++st) for (int sc = 1; sc < 7; ++sc) for (int root = 0; root < 12; ++root) for (int col = 0; col < numColours(); ++col) for (int seed = 0; seed < 3; ++seed) for (int len : { 4, 8 }) for (double slot : { 2., 4., 8. }) {
        const Key k { root, sc, 1 }; Recipe R; R.style = st; R.chords = len; R.slotBeats = slot; R.colour = col; R.seed = seed; auto v = progressions (k, R, 8); const std::string w = std::string (styles[st].name) + " " + rip::scaleNames[sc] + " colour " + std::to_string (col) + " seed " + std::to_string (seed);
        ok (seed == 0 ? v.size() >= 5 : v.size() == 8, "too few ideas", w + " " + std::to_string (v.size())); const unsigned mask = rip::scaleMask (sc);
        for (auto& I : v) { ++made; ok ((int) I.chords.size() == len && std::abs (I.beats - len * slot) < 1e-9, "length", w); double at = 0; for (auto& c : I.chords) { ok (std::abs (c.start - at) < 1e-9, "gap", w); at += c.len; ok (c.type >= 0 && c.type < numTypes() && c.type != 2, "type", w); for (int t : chordTones (c.root, c.type)) { ++notes; outside += ! (mask >> ((t - root + 12) % 12) & 1); } }
            if (slot != 4 || root % 5 || col % 2) continue;
            // reroll keeps locked chords, changes the others, and never moves the timing
            Idea J = I; J.chords[1].locked = true; reroll (k, R, J, -1, (unsigned) made); for (size_t i = 0; i < J.chords.size(); ++i) { auto &a = I.chords[i], &b = J.chords[i]; const bool same = a.root == b.root && a.type == b.type; ok (a.start == b.start && a.len == b.len, "reroll moved time", w); if (i == 1) ok (same && b.locked, "lock ignored", w); else { ++rolls; stuck += same; } }
            Idea T = I; transpose (T, 5); transpose (T, -5); ok (names (T, k) == names (I, k), "transpose", w); Idea C = I; C.chords[0].locked = true; recolour (k, C, 3); ok (C.chords[0].type == I.chords[0].type, "recolour ignored lock", w);
            for (int ped = 0; ped < numPedals(); ++ped) for (int vo = 0; vo < numVoicings(); ++vo) for (int cp = 0; cp < numChordPatterns(); ++cp) for (int oct = (cp % 3) - 1, once = 1; once--;) { Groove g; g.pedal = ped; g.tonic = root; g.voicing = vo; g.chordPattern = cp; g.octave = oct; auto p = writeChords (I, g); const double L = partBeats (I); std::map<int, double> end; bool fine = ! p.empty(); int lo = 127; for (auto& x : p) { lo = std::min (lo, x.pitch); if (x.len < .05 || x.start < 0 || x.start + x.len > L + 1e-6 || x.pitch < 12 || x.pitch > 112) fine = false; if (end.count (x.pitch) && end[x.pitch] > x.start + 1e-6) fine = false; end[x.pitch] = x.start + x.len; } ok (fine, "part", w + " pattern " + std::to_string (cp) + " pedal " + std::to_string (ped)); if (ped == 1) ok (lo % 12 == root, "pedal is not the key note", w); } } }
    // no audio: swapping and passing chords must still work
    { Harmony none; Key k { 11, 2, 1 }; auto I = progressions (k, {}, 8)[0]; auto a = alternatives (none, k, I, 1, 12); ok (a.size() >= 8, "alternatives without audio"); std::printf ("swaps for %s in %s:", chordName (I.chords[1], false).c_str(), names (I, k).c_str()); for (auto& c : a) std::printf (" %s", chordName (c, false).c_str()); std::puts (""); ok (passingChord (none, k, I, 0) && I.chords.size() == 5, "passing chord without audio"); std::printf ("with a passing chord: %s\n", names (I, k).c_str()); }
    if (n > 1) for (int st = 0; st < numStyles(); ++st) for (int sc : { 2, 1 }) for (int seed : { 0, 1 }) { Key k { sc == 2 ? 11 : 0, sc, 1 }; Recipe R; R.style = st; R.seed = seed; std::printf ("\n%s, %s, %s\n", styles[st].name, sc == 2 ? "B minor" : "C major", seed ? "generated" : "library"); for (auto& I : progressions (k, R, 8)) std::printf ("   %s\n", names (I, k).c_str()); }
    std::printf ("\n%ld progressions, %ld rerolled chords (%ld unchanged), %.1f%% of notes outside the scale, %d problems\n", made, rolls, stuck, 100. * outside / notes, bad); return bad != 0;
}
