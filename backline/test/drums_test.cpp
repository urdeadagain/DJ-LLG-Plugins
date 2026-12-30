// drums_test: checks every style, busyness and kick setting over many grooves. Needs no audio or models.
#include "../src/Compose.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
using namespace bl;
static std::set<int> sig (const std::vector<BeatNote>& n) { std::set<int> s; for (auto& x : n) if (x.pitch != 49) s.insert ((int) (x.start * 4 + .01) * 128 + x.pitch); return s; }
static float diff (const std::set<int>& a, const std::set<int>& b) { int k = 0; for (int x : a) k += (int) b.count (x); return 1 - (float) k / (float) (a.size() + b.size() - (size_t) k); }
int main()
{
    int bad = 0, total = 0; auto fail = [&] (const char* w, int st, int sd) { if (bad++ < 12) std::printf ("BAD %s, %s seed %d\n", w, drumStyles[st], sd); };
    Key key { 11, 2, 1 }; auto four = progressions (key, {}, 1)[0]; Recipe r8; r8.chords = 8; r8.slotBeats = 2; auto fast = progressions (key, r8, 1)[0]; Idea odd = four; odd.chords[1].len = 3; odd.chords.insert (odd.chords.begin() + 2, Chord { 7, 1, 6, 1 });
    for (int st = 0; st < numDrumStyles(); ++st) {
        Groove g; g.drumStyle = st; g.bassPattern = 5; auto bass = writeBass (four, key, g); std::vector<double> dens; float least = 9, sum = 0; int pairs = 0;
        for (auto* I : { &four, &fast, &odd }) for (int sd = 1; sd <= 200; ++sd) { size_t before = 0; for (int b = 0; b < numBusy(); ++b) for (bool kick : { true, false }) { g.busy = b; g.kick = kick; auto n = writeDrums (*I, g, writeBass (*I, key, g), sd); ++total; const double L = partBeats (*I); if (n.empty()) fail ("empty", st, sd); int kicks = 0; std::set<std::pair<long, int>> seen;
                    for (auto& x : n) { kicks += x.pitch == 36; if (x.start < 0 || x.start >= L || x.vel <= 0 || x.vel > 1 || x.pitch < 36 || x.pitch > 75) fail ("note", st, sd); if (! seen.insert ({ std::lround (x.start * 1000), x.pitch }).second) fail ("doubled hit", st, sd); } if (kick != (kicks > 0)) fail ("kick switch", st, sd); if (kick) { if (n.size() + 2 < before) fail ("busier but fewer hits", st, sd); before = n.size(); } if (kick && sd == 1 && I == &four) dens.push_back (n.size() / L * 4); } }
        g.busy = 2; g.kick = true; std::printf ("%-20s hits per bar, sparse to full:", drumStyles[st]); for (double d : dens) std::printf (" %.0f", d);
        for (int batch = 0; batch < 3; ++batch) { auto s = suggestDrums (four, g, bass, batch, 6); if (s.size() != 6) fail ("six", st, batch); for (size_t a = 0; a < s.size(); ++a) for (size_t b = 0; b < a; ++b) { const float d = diff (sig (writeDrums (four, g, bass, s[a])), sig (writeDrums (four, g, bass, s[b]))); least = std::min (least, d); sum += d; ++pairs; } }
        Groove h = g; h.bassPattern = 6; int moved = 0; for (int sd = 1; sd <= 50; ++sd) { auto a = writeDrums (four, g, bass, sd), b = writeDrums (four, g, writeBass (four, key, h), sd); bool same = a.size() == b.size(); for (size_t i = 0; same && i < a.size(); ++i) same = a[i].pitch == b[i].pitch && std::abs (a[i].vel - b[i].vel) < 1e-6; moved += ! same; }
        std::printf ("   six grooves differ by %.0f%% on average, %.0f%% at least   %d of 50 react to a new bassline\n", 100 * sum / pairs, 100 * least, moved); if (least < .2f) fail ("too alike", st, 0);
    }
    std::printf ("%d grooves, %d problems\n", total, bad); return bad != 0;
}
