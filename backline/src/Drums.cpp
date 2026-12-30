// The drummer. Each style has its own stock of kicks, backbeats, hats, percussion and fills; a seed picks and bends a set of them into one groove.
#include "Compose.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <set>

namespace bl {
const char* const drumStyles[] = { "Progressive house", "French / cyberfunk", "Breakbeat", "Techno", "Laid back", "UK garage", "Deep house", "Trance" }; int numDrumStyles() { return 8; }
const char* const busyNames[] = { "Sparse", "Light", "Normal", "Busy", "Full" }; int numBusy() { return 5; }

// Sixteenths, one or two bars long. X = accent, x = hit, o = quiet, . = rest
struct Kit {
    std::vector<const char*> kick, back, open, closed, shaker, perc, ghost, ride, fill; int backNote; float swing; bool four, crash;
};
// perc letters:  r rim, c clave, h l m congas (high, low, muted), t tambourine, b cowbell
// fill letters:  s S snare, c clap, 1 2 3 toms high to low, k kick, o open hat, r rim
static const Kit& kit (int style)
{
    static const char* F = "X...X...X...X...";
    static const std::vector<Kit> K {
        // progressive house
        { { F, "X...X...X...X...X...X...X...X..o", "X...X...X...X...X...X..oX...X..." },
          { "....X.......X...", "....X.......X......X.......X..o.", "....X.......X..o....X.......X...", "............X..............oX..." },
          { "..X...X...X...X.", "..X...x...X...x.", "..x...X...x...X...x...X...x..xX.", "..X.......X.....", "..X..oX...X..oX." },
          { "x.o.x.o.x.o.x.o.", "x..ox..ox..ox..o", "..ox..ox..ox..ox", "o..xo..xo..xo.xx", "...x..x....x..x." },
          { "ooxoooxoooxoooxo", "o.xoo.xoo.xoo.xo", "xooxoxooxooxoxoo", ".oxo.oxo.oxo.oxo" },
          { "...h..l....h.ll.", "..m..h....m..hl...m..h..l.m...l.", "c..c..c...c.c...", "r..r..r..r..r.r.", "......t.......t.", "...r..r....r..r....r..r..r.r..r." },
          { ".......o........", "..........o....o", ".......o.o......" }, { "x.o.x.o.x.o.x.o.", "..x...x...x...x." },
          { "........s.s.ssSS", "1.1.2.2.3.3.S.S.", "....c..c..c.cccc", "o.......s..s..S.", "........r.rrs.sS", "k..k..k.....SSSS" }, 39, 0, true, true },
        // French / cyberfunk
        { { F, "X...X...X...X..x", "X...X..xX...X...", "X...X...X.x.X...", "X..xX...X...X...X..xX...X.x.X..." },
          { "....X.......X...", "....X..o....X...", "....X.......X.x.", "....X.......X.......X..x....X..x" },
          { "..X...X...X...X.", "..X...X...X..xX.", "......X.......X.", "..x..X....x..X..", "..X....X..X....X" },
          { "x..xx..xx..xx..x", "xxoxxxoxxxoxxxox", "x.xxx.xxx.xxx.xx", "xo.xxo.xxo.xxoxx", "x.o.x.oxx.o.x.ox" },
          { "o.xoo.xoo.xoo.xo", "ooXoooXoooXoooXo" },
          { "b..b..b.b..b.b..", "..b..b....b..bb.", "....t.......t...", "..t...t...t..tt.", "h.m.h..ml.m.h.ml", "..h..h.l..h..hl." },
          { "..o....o.o.....o", ".......o.o....o.", "...o..o....o..o.", ".o.....o.o......" }, { "x.x.x.x.x.x.x.x.", "x..xx..xx..xx..x" },
          { "......s.s..sS.SS", "S..S..S.S.S.SSSS", "c.c.c.c.cccccccc", "1..1..2..2..3.3S", "k.s.k.s.kksskSSS", "............S.SS" }, 39, .16f, true, true },
        // breakbeat
        { { "X.x.......X.....", "X.x....x..X.....X.x.......X..x..", "X......x..X.....", "X.....x...x..x..X.x.......X.....", "X..x......X..x..", "X.x.......x.....X......x..X.x..." },
          { "....X.......X...", "....X..o.o..X..o", "....X.......X.......X..x......X.", "....X..o....X.o.....X..o..x.X..." },
          { "..............x.", "......X.........", "..........X.....", "..............x.......X........." },
          { "x.x.x.x.x.x.x.x.", "X.xoX.xoX.xoX.xo", "xxx.x.xxx.x.xxx.", "X.x.x.xxX.x.x.x." },
          { "ooxoooxoooxoooxo", "o.x.o.x.o.x.o.x." },
          { "h..l..h...l.h...", "..m.h..m..l.h.l.", "....t.......t...", "b...b...b...b...", "..h.hl....h.h.l." },
          { ".......o.o......", ".o.....o.o.....o", "......o..o.o....", ".......o........" }, { "x...x...x...x...", "x.o.x.o.x.o.x.o." },
          { "k.k.s..s..s.s.SS", "s.ks.ks.s.ksSsSS", "....s.ssS.s.ssss", "1122..3.S..S..S.", "k.....s.......S.", "S..S..S...S.S.SS" }, 38, .05f, false, true },
        // techno
        { { F, "X...X...X...X.o.", "X...X...X...X...X...X...X..oX.o.", "X..oX...X..oX..." },
          { "............x...", "....x.......x...", "............................x...", "....o.......x......", "................" },
          { "..X...X...X...X.", "..x...X...x...X.", "..X...X...X...X...X...X...X.X.X.", "......X.......X." },
          { "oooooooooooooooo", "x.xxx.xxx.xxx.xx", "xox.xox.xox.xox.", "..x...x...x...xx", "xooxooxooxooxoxo" },
          { "xoooxoooxoooxooo", "oxoooxoooxoooxoo" },
          { "...r......r.....", "..r..r..r..r..r.", "r.....r...r.....", "...m..m....m..l.", "c.......c..c....", "...r..r.r....r.....r..r...r.r..." },
          { ".o.....o.....o..", "...o...o...o...o", ".......o......o." }, { "x.x.x.x.x.x.x.x.", "..x...x...x...x.", "x...x...x...x..." },
          { "........rrrrrrrr", "k...k...k.k.kkkk", "............o...", "3..3..3..3..3.3.", "........c...c.cc", "r.r.rr.rr.rrssSS" }, 39, 0, true, true },
        // laid back
        { { "X......xX.......", "X......x..X.....", "X.........X.....X......x..X.....", "X..x......X.....", "X.........x..x..X......x..x....." },
          { "....X.......X...", "........X.......", "....X.......X.......X.......X..o", "....X..o....X..." },
          { "..............x.", "......x.........", "..............................X." },
          { "x.o.x.o.x.o.x.o.", "x...x...x...x.o.", "x.ox..o.x.ox..o.", "..x...x...x...x." },
          { "o.x.o.x.o.x.o.x.", "..x...x...x...x." },
          { "...c......c.....", "..h....l..h.....", "......t.......t.", "...r......r..r..", "h.....l...m..l.." },
          { ".......o........", "..........o....o", ".......o.o......" }, { "x...x...x...x...", "x.o.x.o.x.o.x.o." },
          { "............r.r.", "........1..2..3.", "..........s..s.s", "............S...", "......r..r..s.s." }, 37, .3f, false, false },
        // UK garage
        { { "X.........X.....", "X......x..X.....", "X.....x...X..x..", "X..x......X.....X......x..x.....", "X.........X....xX.x.......X.....", "X.....x...x.....X.........X..x.." },
          { "....X.......X...", "....X.......X..o", "....X..o....X.......X.......X.x." },
          { "..X...X...X...X.", "..x.......x.....", "......X.......X.", "..X..x....X..x.." },
          { "x..xx..xx..xx..x", "x.xx.xx.x.xx.xx.", "..xx..xx..xx..xx", "xox.xoxxxox.xoxx" },
          { "o.xoo.xoo.xoo.xo", "ooxoooxoooxoooxo" },
          { "...r..r....r..r.", "r..r...r..r..r..", "..c..c....c..c..", "...h.l.....h.ll.", "b.....b..b......" },
          { ".......o.o.....o", "...o...o.....o.o", ".o.....o.......o" }, { "x.x.x.x.x.x.x.x." },
          { "k..s..k.s..sS.SS", "........r.rrs.SS", "S...............", "..s..s..s..sS.S.", "k.k...c.....c.cc" }, 39, .32f, false, true },
        // deep house
        { { F, "X...X...X...X...X...X...X...X..o", "X...X...X..oX..." },
          { "....X.......X...", "....x.......x..o....x..o....x...", "............X...", "....X.......X.o." },
          { "..X...X...X...X.", "..x...x...x..xx.", "......X.......X.", "..X...x...X....." },
          { "...x...x...x...x", "x..ox..ox..ox..o", "..ox..o...ox..o.", ".o.x.o.x.o.x.oxx" },
          { "oxoooxoooxoooxoo", "o.xoo.xoo.xoo.xo", "ooxooxoxooxooxox" },
          { "..h..l.h..h..l..", "h..m..l.h..m.ll.", "c..c..c...c.c...", "...r..r...r..r..", "......t...t...t.", "m.h.m.l.m.h.mhl." },
          { ".......o..o.....", "...o......o....o", ".......o.o....o." }, { "..x...x...x...x.", "x..ox..ox..ox..o" },
          { "............c..c", "h.h.l.l.hhllhhll", "........r..r..rr", "..........s.s.sS", "............o...", "l..l..l..l..c.c." }, 39, .2f, true, false },
        // trance
        { { F, F, "X...X...X...X...X...X...X...X.x." },
          { "....X.......X...", "....X.......X.......X.......X.xx", "....X.......X...", "............X..............xX..." },
          { "..X...X...X...X.", "..X...X...X...X.", "..X..oX..oX..oX.", "..X...X...X...X...X...X...X..xXx" },
          { "xoxoxoxoxoxoxoxo", "xooxxooxxooxxoox", "x.xxx.xxx.xxx.xx", "oxxooxxooxxooxxo" },
          { "ooXoooXoooXoooXo", "oooooooooooooooo" },
          { "..t...t...t...t.", "....t.......t...", "...l..l....l..h.", "r..r..r..r..r...", "t.t.t.t.t.t.t.t." },
          { ".......o........", "..............oo" }, { "x.x.x.x.x.x.x.x.", "..X...X...X...X.", "x...x...x...x..." },
          { "s.s.s.s.ssssSSSS", "........s.s.SSSS", "ssssssssssssSSSS", "c...c...c.c.cccc", "............S..S", "1.1.1.2.2.2.3.3S" }, 39, 0, true, true } };
    return K[(size_t) std::max (0, std::min ((int) K.size() - 1, style))];
}
static int percNote (char c) { switch (c) { case 'r': return 37; case 'c': return 75; case 'h': return 63; case 'l': return 64; case 'm': return 62; case 't': return 54; case 'b': return 56; } return 0; }
static int fillNote (char c) { switch (c) { case 's': case 'S': return 38; case 'c': return 39; case '1': return 48; case '2': return 45; case '3': return 41; case 'k': return 36; case 'o': return 46; case 'r': return 37; } return 0; }

std::vector<BeatNote> writeDrums (const Idea& I, const Groove& g, const std::vector<BeatNote>& bass, int seed)
{
    if (seed <= 0) return writeFirstDrums (I, g);
    std::vector<BeatNote> out; if (I.chords.empty()) return out; const Kit& k = kit (g.drumStyle); const int bars = (int) std::lround (partBeats (I) / 4);
    std::mt19937 rng ((unsigned) seed * 2654435761u + 7u); auto rnd = [&] { return (float) (rng() % 10000) / 10000.f; }; auto pick = [&] (const std::vector<const char*>& v) { return std::string (v[rng() % v.size()]); };
    const float busy = .1f + .2f * (float) std::max (0, std::min (4, g.busy)); const float swing = k.swing * (.8f + .4f * rnd());
    std::string kick = pick (k.kick), back = pick (k.back), open = pick (k.open), closed = pick (k.closed), shaker = pick (k.shaker), perc = pick (k.perc), ghost = pick (k.ghost), ride = pick (k.ride), bigFill = pick (k.fill), smallFill = pick (k.fill);
    const float order = rnd();      // some grooves reach for percussion before the shaker, others the other way round
    const float needShaker = order < .5f ? .42f : .66f, needPerc = order < .5f ? .6f : .4f, needRide = .74f + .14f * rnd(), needClosed = .22f, needOpen = .14f + .1f * rnd();
    const bool answer = rnd() < .5f; const int turn = (int) (rng() % 3);        // answer: percussion only plays every other bar. turn: what happens at the halfway mark
    auto at = [] (const std::string& s, int bar, int st) { return s[(size_t) ((bar * 16 + st) % (int) s.size())]; };
    auto vel = [] (char c) { return c == 'X' ? .94f : c == 'x' ? .74f : c == 'o' ? .42f : 0.f; };
    // where the bassline lands, and where a chord changes away from the start of a bar
    std::vector<float> hits ((size_t) bars * 16, 0); for (auto& b : bass) { const int s = (int) std::lround (b.start * 4); if (s >= 0 && s < bars * 16) hits[(size_t) s] = std::max (hits[(size_t) s], b.vel); }
    std::vector<char> change ((size_t) bars * 16, 0); for (double r = 0; r < bars * 4 - 1e-6; r += I.beats) for (auto& c : I.chords) { const int s = (int) std::lround ((r + c.start) * 4); if (s >= 0 && s < bars * 16) change[(size_t) s] = 1; }
    auto put = [&] (int bar, int st, int p, float v) { if (v <= 0.02f) return; v *= .95f + .1f * rnd(); const double t = bar * 4 + st / 4.0 + (st & 1 ? swing / 4 : 0); out.push_back ({ t, p == 46 ? .35 : p == 49 || p == 51 ? .6 : .2, p, std::min (1.f, v) }); };

    for (int bar = 0; bar < bars; ++bar) {
        const int in8 = bar % 8; const bool last = in8 == 7 || bar == bars - 1, half = in8 == 3; const float lift = in8 >= 4 ? .1f : 0, level = busy + lift;       // the second half opens up a little
        int cut = 16; const std::string* fill = nullptr; int from = 16;
        if (last && busy > .15f) { fill = &bigFill; for (from = 0; from < 16 && bigFill[(size_t) from] == '.'; ++from) {} if (busy < .45f) from = std::max (from, 12); cut = from; } else if (half && busy > .35f) { fill = &smallFill; from = 13; cut = 16; }
        int extra = 0; for (int s = 0; s < 16; ++s) {
            const size_t n = (size_t) (bar * 16 + s); const bool inFill = s >= cut; const float bassHit = hits[n];
            if (g.kick && ! (inFill && ! k.four) && ! (inFill && s >= 12)) { float v = vel (at (kick, bar, s)); if (v < .5f && busy < .45f) v = 0;       // four-to-the-floor keeps going until the last beat of a fill
                if (v == 0 && ! k.four && bassHit > .84f && level > .45f && extra < 1 && s % 4 && at (back, bar, s) == '.' && at (kick, bar, (s + 15) % 16) == '.' && at (kick, bar, (s + 1) % 16) == '.') { v = .7f; ++extra; }      // lock in with the bass
                put (bar, s, 36, v * (v > .5f ? 1.04f : 1)); }
            if (! inFill) {
                float v = vel (at (back, bar, s)); if (v < .5f && busy < .45f) v = 0; put (bar, s, k.backNote, v); if (g.drumStyle == 1 && v > .9f) put (bar, s, 38, .5f);
                const float o = level > needOpen ? vel (at (open, bar, s)) : 0; put (bar, s, 46, o * .84f);
                if ((level > needClosed || ! g.kick) && o == 0) { float c = vel (at (closed, bar, s)); if (g.kick && c > 0 && c < .5f && busy < .35f) c = 0; if (c > 0) put (bar, s, 42, c * .66f * (bassHit > .84f ? 1.22f : 1)); }
                if (level > needShaker) put (bar, s, 70, vel (at (shaker, bar, s)) * .6f);
                if (level > needPerc && (! answer || bar % 2 == 1 || busy > .8f)) { const int p = percNote (at (perc, bar, s)); if (p) put (bar, s, p, (bassHit > .84f ? .68f : .54f) + .08f * rnd()); }
                if (level > .52f && at (back, bar, s) == '.') put (bar, s, 38, vel (at (ghost, bar, s)) * .72f);
                if (level > needRide) put (bar, s, 51, vel (at (ride, bar, s)) * .62f);
                if (change[n] && s && busy > .25f) { put (bar, s, 54, .62f); if (g.kick && ! k.four && at (kick, bar, s) == '.' && busy > .35f) put (bar, s, 36, .8f); }       // mark a chord that changes mid-bar
            }
            if (fill && s >= from) { const char c = (*fill)[(size_t) s]; const int p = fillNote (c); if (p && (g.kick || p != 36)) put (bar, s, p, (half ? .5f : .56f) + .36f * (float) s / 15 + (c == 'S' ? .06f : 0)); }
        }
        if (in8 == 0 && k.crash && busy > .25f) put (bar, 0, 49, .7f); if (in8 == 4 && turn == 0 && busy > .45f) put (bar, 0, k.crash ? 49 : 51, .5f); if (half && turn == 1 && busy > .25f) put (bar, 14, 46, .7f);
    }
    // one hit per drum per moment, loudest wins
    std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.start < b.start - 1e-9 || (std::abs (a.start - b.start) < 1e-9 && (a.pitch < b.pitch || (a.pitch == b.pitch && a.vel > b.vel))); });
    out.erase (std::unique (out.begin(), out.end(), [] (auto& a, auto& b) { return a.pitch == b.pitch && std::abs (a.start - b.start) < 1e-9; }), out.end()); return out;
}

std::vector<int> suggestDrums (const Idea& I, const Groove& g, const std::vector<BeatNote>& bass, int batch, int count)
{
    using Sig = std::set<int>; struct C { int seed; Sig sig; float lock; }; std::vector<C> all; Groove h = g; h.kick = true; h.busy = 2;      // choose at a fixed setting, so changing Busy or Kick never swaps your groove
    std::set<int> bs; for (auto& b : bass) bs.insert ((int) std::lround (b.start * 4));
    for (int i = 0; i < 36; ++i) { C c; c.seed = batch * 36 + i + 1; int k = 0, on = 0; for (auto& n : writeDrums (I, h, bass, c.seed)) { const int s = (int) (n.start * 4 + .01); if (n.pitch == 49) continue; c.sig.insert (s % 128 * 128 + n.pitch); if (n.vel > .6f && n.pitch != 46) { ++k; on += (int) bs.count (s); } } c.lock = k ? (float) on / (float) k : 0; all.push_back (std::move (c)); }
    if (all.empty()) return {}; std::vector<int> out; std::vector<const C*> kept; auto diff = [] (const Sig& a, const Sig& b) { int same = 0; for (int x : a) same += (int) b.count (x); const int u = (int) (a.size() + b.size()) - same; return u ? 1.f - (float) same / (float) u : 0.f; };
    while ((int) kept.size() < count && kept.size() < all.size()) { const C* best = nullptr; float bs2 = -9; for (auto& c : all) { if (std::find (kept.begin(), kept.end(), &c) != kept.end()) continue; float d = kept.empty() ? 0 : 9; for (auto* k : kept) d = std::min (d, diff (c.sig, k->sig)); const float s = d + .3f * c.lock; if (s > bs2) { bs2 = s; best = &c; } } kept.push_back (best); }
    for (auto* k : kept) out.push_back (k->seed); return out;
}
}
