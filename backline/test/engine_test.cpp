// engine_test tracks.txt dir : scores key, tempo and chord recovery against known answers, and checks every written part
#include "../src/Compose.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <chrono>
using namespace bl;
static rip::Audio wav (const std::string& p) { std::ifstream f (p, std::ios::binary); std::vector<char> b ((std::istreambuf_iterator<char> (f)), {}); rip::Audio a; a.rate = 44100; a.ch.resize (1); for (size_t i = 44; i + 1 < b.size(); i += 2) { short s; memcpy (&s, &b[i], 2); a.ch[0].push_back (s / 32768.f); } return a; }
static int strong = 0, strongOk = 0, clash = 0, held = 0, repeats = 0, steps = 0, moves = 0;
int main (int, char** v)
{
    rip::Engine E (getenv ("RIP_MODELS"), getenv ("RIP_ORT")); std::ifstream list (v[1]); std::string line; struct S { int n = 0, key = 0, tempo = 0, roots = 0, chords = 0, slots = 0, top8 = 0; double fit = 0, truth = 0, secs = 0; }; std::map<std::string, S> tab; int bad = 0;
    while (std::getline (list, line)) { std::stringstream s (line); std::string name; int src, root, scale, bars, slot; double bpm; s >> name >> src >> root >> scale >> bpm >> bars >> slot; std::vector<Chord> want; std::string c; while (s >> c) want.push_back ({ want.size() * (double) slot, (double) slot, atoi (c.c_str()), c.back() == 'm' ? 1 : 0 });
        auto a = wav (std::string (v[2]) + "/" + name + ".wav"); rip::Params P; P.passes = 1; P.raw = true; auto t0 = std::chrono::steady_clock::now(); auto A = E.analyse (a, modeFor ((Source) src), {}, P); auto T = findTempo (*A); Harmony H (*A, (Source) src, bpm, 0); auto K = findKey (*A, (Source) src, H);
        auto& t = tab[name.substr (name.find ('_') + 1)]; t.secs += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); ++t.n; const bool kok = K.root == root && K.scale == scale, tok = std::abs (T.bpm - bpm) < .5; t.key += kok; t.tempo += tok;
        Shape sh; sh.loopBars = bars; sh.slotBeats = slot; sh.style = 4; const Key right = K; auto ideas = suggest (H, right, sh, 8); int bestHit = 0, first = 0; std::string got;
        for (size_t i = 0; i < ideas.size(); ++i) { int r = 0, x = 0; for (auto& w : want) for (auto& g : ideas[i].chords) if (w.start >= g.start - 1e-6 && w.start < g.start + g.len - 1e-6) { r += g.root == w.root; x += g.root == w.root && g.type == w.type; } if (i == 0) { t.roots += r; t.chords += x; first = x; for (auto& g : ideas[0].chords) got += chordName (g, useFlats (right)) + " "; } bestHit = std::max (bestHit, x); }
        t.top8 += bestHit; t.slots += (int) want.size(); Idea truth; truth.beats = bars * 4; truth.chords = want; refreshFit (H, truth); t.fit += ideas[0].fit; t.truth += truth.fit;
        if (! kok || ! tok || first < (int) want.size()) std::printf ("%-12s key %d/%d want %d/%d  bpm %.2f want %.0f conf %.2f  got %s\n", name.c_str(), K.root, K.scale, root, scale, T.bpm, bpm, T.confidence, got.c_str());
        // every style of every part must stay inside its loop, in range, without stuck or overlapping notes
        for (auto& I : ideas) for (int q = 0; q < numChordPatterns() * numVoicings() + numBassPatterns() + numDrumStyles(); ++q) { Groove g; std::vector<BeatNote> n; int kind; if (q < numChordPatterns() * numVoicings()) { g.chordPattern = q / numVoicings(); g.voicing = q % numVoicings(); n = writeChords (I, g); kind = 0; } else if (int k = q - numChordPatterns() * numVoicings(); k < numBassPatterns()) { g.bassPattern = k; n = writeBass (I, right, g); kind = 1; } else { g.drumStyle = q - numChordPatterns() * numVoicings() - numBassPatterns(); n = writeDrums (I, g, writeBass (I, right, g), 0); kind = 2; }
            const double L = partBeats (I); bool ok = ! n.empty(); std::map<int, double> end; for (auto& x : n) { if (x.len < .05 || x.start < 0 || x.start >= L || (kind < 2 && x.start + x.len > L + 1e-6) || x.vel <= 0 || x.vel > 1) ok = false; if (kind == 0 && (x.pitch < 34 || x.pitch > 100)) ok = false; if (kind == 1 && (x.pitch < 26 || x.pitch > 55)) ok = false; if (kind < 2) { if (end.count (x.pitch) && end[x.pitch] > x.start + 1e-6) ok = false; end[x.pitch] = x.start + x.len; } }
            if (! ok && bad++ < 5) std::printf ("BAD part %d in %s\n", q, name.c_str()); }
        for (int st = 0; st < numMelodyStyles(); ++st) { Groove g; g.melodyStyle = st; auto seeds = suggestMelodies (ideas[0], right, H, g, 0, 6); bool ok = seeds.size() == 6; std::vector<std::vector<int>> all;
            for (int sd : seeds) { auto n = writeMelody (ideas[0], right, H, g, sd); std::vector<int> ps; double end = 0; ok = ok && n.size() > 3; for (auto& x : n) { if (x.start < end - 1e-6 || x.start + x.len > partBeats (ideas[0]) + 1e-6 || x.pitch < 65 || x.pitch > 81 || x.len < .1) ok = false; end = x.start + x.len; if (! ps.empty()) { ++moves; steps += std::abs (x.pitch - ps.back()) <= 4; } ps.push_back (x.pitch);
                    const Chord* c = nullptr; for (auto& q : ideas[0].chords) { double b = std::fmod (x.start, ideas[0].beats); if (b >= q.start - 1e-6 && b < q.start + q.len - 1e-6) c = &q; } bool in = false, rub = false; for (int t : chordTones (c->root, c->type)) { in |= t == x.pitch % 12; rub |= (t + 1) % 12 == x.pitch % 12; } if (std::fmod (x.start, 1.0) == 0) { ++strong; strongOk += in; } if (x.len >= .9) { ++held; clash += rub && ! in; } }
                for (auto& o : all) repeats += o == ps; all.push_back (ps); }
            if (! ok) { ++bad; std::printf ("BAD melody style %d in %s\n", st, name.c_str()); }
            if (name == "0_mix") { std::printf ("%-18s", melodyStyles[st]); static const char* N[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }; for (auto& x : writeMelody (ideas[0], right, H, g, seeds[0])) if (x.start < 16) std::printf ("%s%s%d", std::fmod (x.start, 4.0) < .001 ? " | " : " ", N[x.pitch % 12], x.pitch / 12 - 1); std::printf ("\n"); } }
        auto alt = alternatives (H, right, ideas[0], 0, 8); Idea I = ideas[0]; if (alt.size() < 6 || ! passingChord (H, right, I, 0) || I.chords.size() != ideas[0].chords.size() + 1) { ++bad; std::printf ("BAD edit %s\n", name.c_str()); } }
    std::printf ("\n%-8s %3s  key   tempo  roots  chords  best-of-8   fit  (true chords' fit)  sec/track\n", "kind", "n"); for (auto& p : tab) { auto& t = p.second; std::printf ("%-8s %3d  %d/%d  %d/%d  %3d%%  %3d%%  %3d%%  %.2f (%.2f)  %.1f\n", p.first.c_str(), t.n, t.key, t.n, t.tempo, t.n, 100 * t.roots / t.slots, 100 * t.chords / t.slots, 100 * t.top8 / t.slots, t.fit / t.n, t.truth / t.n, t.secs / t.n); } std::printf ("melodies: %d%% of on-beat notes are chord notes, %d%% of moves are a third or less, %d of %d long notes rub, %d duplicates\n", 100 * strongOk / strong, 100 * steps / moves, clash, held, repeats); std::printf ("bad parts: %d\n", bad); return bad != 0;
}
