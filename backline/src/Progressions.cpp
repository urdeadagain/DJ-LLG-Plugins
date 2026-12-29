// The Chords page: writes progressions from a key and a style, with no audio to follow.
#include "Compose.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>

namespace bl {
static int mod12 (int v) { return ((v % 12) + 12) % 12; }
enum { Maj, Min, Dim, Sus2, Sus4, Maj7, Min7, Dom7, Add9, MinAdd9, Maj9, Min9 };      // same order as the chord vocabulary in Compose.cpp
const char* const colours[] = { "As written", "Plain", "Sevenths", "Ninths", "Suspended" }; int numColours() { return 5; }

// ------------------------------------------------------------------ building chords from scale steps
struct Steps { std::vector<int> d; unsigned mask; bool minor; };
static Steps stepsOf (int scale) { Steps s; const int sc = scale <= 0 ? 1 : scale == 7 ? 2 : scale == 8 ? 1 : scale; s.mask = rip::scaleMask (sc); for (int i = 0; i < 12; ++i) if (s.mask >> i & 1) s.d.push_back (i); s.minor = ! (s.mask >> 4 & 1); return s; }
static bool isMajor (int t) { return t == Maj || t == Maj7 || t == Dom7 || t == Add9 || t == Maj9; }
static bool isMinor (int t) { return t == Min || t == Min7 || t == MinAdd9 || t == Min9; }

// the richest chord of this colour that stays in the scale. r is semitones above the key note
static int dress (const Steps& s, int r, bool major, char colour)
{
    auto in = [&] (int i) { return (s.mask >> mod12 (r + i) & 1) != 0; }; const bool nine = in (2);
    switch (colour) {
        case '7': return major ? (in (11) ? Maj7 : in (10) ? Dom7 : Maj) : in (10) ? Min7 : Min;
        case '9': if (! nine) return dress (s, r, major, '7'); return major ? (in (11) ? Maj9 : Add9) : in (10) ? Min9 : MinAdd9;
        case 'a': return ! nine ? (major ? Maj : Min) : major ? Add9 : MinAdd9;
        case '2': return nine ? Sus2 : in (5) ? Sus4 : major ? Maj : Min;
        case '4': return in (5) ? Sus4 : nine ? Sus2 : major ? Maj : Min;
        default:  return major ? Maj : Min;
    }
}
static bool majorOn (const Steps& s, int r) { return s.mask >> mod12 (r + 4) & 1; }
static bool diminished (const Steps& s, int r) { return ! (s.mask >> mod12 (r + 7) & 1); }

// "1a 6 3 7s": scale step, then an optional M or m to force major or minor, then a colour (7, 9, a = add9, 2 and 4 = suspended)
static std::vector<Chord> parse (const char* text, const Key& key, double slot)
{
    const auto s = stepsOf (key.scale); std::vector<Chord> out; std::istringstream is (text); std::string w;
    while (is >> w) { int step = w[0] - '1'; size_t at = 1; char force = 0, col = 0; if (at < w.size() && (w[at] == 'M' || w[at] == 'm')) force = w[at++]; if (at < w.size()) col = w[at];
        if (! force && diminished (s, s.d[(size_t) step])) { const int a = (step + 5) % 7, b = (step + 2) % 7; const int prev = out.empty() ? -1 : out.back().root; step = mod12 (key.root + s.d[(size_t) a]) != prev && ! diminished (s, s.d[(size_t) a]) ? a : b; }   // other scales: use the chord that shares two notes
        const int r = s.d[(size_t) step]; const bool major = force ? force == 'M' : majorOn (s, r); out.push_back ({ (double) out.size() * slot, slot, mod12 (key.root + r), force && ! col ? (major ? Maj : Min) : force ? (col == '7' && major ? Dom7 : dress (s, r, major, col)) : dress (s, r, major, col) }); }
    return out;
}

// ------------------------------------------------------------------ the library, eight minor and eight major per style
static const char* const library[7][2][8] = {
    { { "1a 6 3 7", "1a 3 7 4a", "6a 7 1a 1a", "1a 7 6a 7", "4a 1a 6 7", "1a 5 6a 4", "6a 3 7 1a", "1a 62 3a 74" },                 // Balearic prog
      { "1a 5 6a 4a", "4a 5 6a 1", "6a 4a 1a 5", "1a 3 4a 5", "4a 1a 5 6a", "1a 6 2 54", "6a 5 4a 1a", "4a 6 5 52" } },
    { { "17 47 77 37", "17 57 67 77", "67 77 57 17", "19 49 17 57", "47 57 17 77", "17 37 47 57", "69 57 49 17", "17 4M7 17 77" },     // Cyberfunk
      { "17 67 27 57", "47 37 27 17", "27 57 17 67", "49 57 37 67", "17 47 37 67", "67 27 57 17", "47 57 67 37", "29 37 49 57" } },
    { { "1 6 3 7", "1 7 6 5M", "1 4 6 5", "6 7 1 1", "1 3 7 6", "1 6 4 5M", "1 7 4 6", "4 6 1 7" },                                  // 90s piano rave
      { "1 5 6 4", "1 4 5 4", "6 4 1 5", "1 6 4 5", "4 5 1 6", "1 3 4 5", "1 4 6 5", "6 5 4 5" } },
    { { "19 49 19 57", "19 69 49 57", "49 19 69 57", "19 77 69 57", "69 77 19 19", "19 39 49 77", "49 57 19 39", "17 4M7 19 4M7" },    // Deep house
      { "29 57 19 69", "49 37 29 19", "19 49 27 57", "69 29 57 19", "49 57 67 19", "19 37 49 57", "29 37 49 37", "19 69 49 57" } },
    { { "6 7 1 1", "1 6 3 7", "6 3 7 1", "1 3 6 7", "4 6 1 7", "1 7 6 7", "6 4 1 7", "1 5 6 5M" },                                   // Uplifting trance
      { "4 5 6 6", "6 4 1 5", "4 1 5 6", "1 5 4 5", "6 5 4 5", "4 6 1 5", "1 6 4 5", "4 5 3 6" } },
    { { "1 1 6 1", "1 1 1 7", "1 4 1 5", "1 6 1 7", "1 14 1 6", "12 1 4 1", "1 3 1 4", "1 1 6 5" },                                  // Techno
      { "1 1 4 1", "1 2 1 5", "1 14 1 4", "6 6 4 6", "1 6 1 5", "12 1 5 1", "6 3 6 4", "1 4 1 2" } },
    { { "1a 69 3a 72", "69 1a 49 1a", "19 3a 69 4a", "4a 69 1a 5", "1a 72 69 4a", "69 79 1a 3a", "1a 49 69 74", "3a 72 1a 69" },       // Chilled pads
      { "1a 4a 6a 52", "49 1a 49 6a", "19 3 49 54", "4a 5 6a 3", "69 49 1a 52", "19 2 49 1a", "49 52 1a 6a", "1a 6a 49 49" } } };

// ------------------------------------------------------------------ fresh chords
struct Pick { int root, type; float w; };
// how often each step turns up as a home for a chord, and how well one step leads to another
static float stepWeight (const Steps& s, int i) { static const float mi[] = { 1, 0, .8f, .75f, .55f, 1, .85f }, ma[] = { 1, .5f, .4f, 1, .9f, .95f, 0 }; return diminished (s, s.d[(size_t) i]) ? 0 : std::max (.25f, (s.minor ? mi : ma)[i]); }
static float lead (int from, int to) { switch (mod12 (to - from)) { case 0: return .04f; case 5: return 1.25f; case 7: return 1; case 3: case 4: return .85f; case 8: case 9: return 1; case 2: case 10: return .95f; case 6: return .1f; default: return .4f; } }
static const char* palette (int style) { static const char* p[] = { "  aaa2", "7777 9", "     4", "99997 ", "     a", "    24", "aa9927" }; return p[style]; }
static char colourChar (int c) { static const char k[] = { 0, ' ', '7', '9', '4' }; return k[c]; }

static Chord fresh (const Key& key, const Recipe& R, const Chord& at, const Chord* before, const Chord* after, const Chord* across, bool first, bool last, std::mt19937& rng)
{
    const auto s = stepsOf (key.scale); std::vector<Pick> v; const char* pal = palette (R.style);
    auto weight = [&] (int root) { float w = 1; if (before) w *= lead (before->root, root); if (after) w *= lead (root, after->root); if (across && across->root == root) w *= .45f; return w; };      // across: two chords away, so loops don't see-saw
    for (int i = 0; i < (int) s.d.size(); ++i) { float w = stepWeight (s, i); if (w <= 0) continue; const int r = s.d[(size_t) i], root = mod12 (key.root + r); w *= weight (root); if (first && i == 0) w *= 2.2f; if (last && (i == 4 || i == 6 || i == 3)) w *= 1.4f; const char c = R.colour > 0 ? colourChar (R.colour) : pal[rng() % 6]; v.push_back ({ root, dress (s, r, majorOn (s, r), c), w * w }); }
    // now and then, a chord from outside the scale: major five or four in minor, flat seven or minor four in major
    if (R.style != 5) { struct B { int r; bool major; }; const B bm[] = { { 7, true }, { 5, true } }, bM[] = { { 10, true }, { 5, false } }; for (auto& b : s.minor ? bm : bM) { const int root = mod12 (key.root + b.r); const float w = weight (root) * (last && b.r == 7 ? .5f : .28f); v.push_back ({ root, b.major ? (R.style == 1 || R.style == 3 ? Dom7 : Maj) : (R.style == 1 || R.style == 3 ? Min7 : Min), w * w }); } }
    float tot = 0; for (auto& p : v) { if (p.root == at.root && at.type != Dim) p.w = p.type == at.type ? 0 : p.w * .12f; tot += p.w; } if (tot <= 0) return at;      // a reroll must sound different
    float x = std::uniform_real_distribution<float> (0, tot) (rng); for (auto& p : v) { x -= p.w; if (x <= 0 && p.w > 0) return { at.start, at.len, p.root, p.type }; } return at;
}
void reroll (const Key& key, const Recipe& R, Idea& I, int index, unsigned seed)
{
    std::mt19937 rng (seed * 2654435761u + 101u); const int n = (int) I.chords.size(); if (n == 0) return; auto one = [&] (int i, const Chord& was) { const Chord *b = n > 1 ? &I.chords[(size_t) ((i + n - 1) % n)] : nullptr, *a = n > 1 ? &I.chords[(size_t) ((i + 1) % n)] : nullptr; const Chord* x = n > 3 ? &I.chords[(size_t) ((i + 2) % n)] : nullptr; auto c = fresh (key, R, was, b && b->type != Dim ? b : nullptr, a && a->type != Dim ? a : nullptr, x && x->type != Dim ? x : nullptr, i == 0, i == n - 1, rng); I.chords[(size_t) i].root = c.root; I.chords[(size_t) i].type = c.type; };
    if (index >= 0) { if (index < n) one (index, I.chords[(size_t) index]); return; }
    // twice round, so the first chords also get to hear the later ones. The second pass still steers away from the chord we started with
    const auto was = I.chords; for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < n; ++i) if (! was[(size_t) i].locked) one (i, was[(size_t) i]);
}
void recolour (const Key& key, Idea& I, int colour)
{
    if (colour <= 0) return; const auto s = stepsOf (key.scale);
    for (auto& c : I.chords) { if (c.locked || c.type == Dim) continue; const int r = mod12 (c.root - key.root); const bool major = isMajor (c.type) || (! isMinor (c.type) && majorOn (s, r)), home = (s.mask >> r & 1) && major == majorOn (s, r);
        if (home) c.type = dress (s, r, major, colourChar (colour)); else c.type = colour == 1 ? (major ? Maj : Min) : colour == 4 ? Sus4 : major ? (colour == 3 ? Add9 : Dom7) : colour == 3 ? Min9 : Min7; }      // borrowed chords
}
void transpose (Idea& I, int n) { for (auto& c : I.chords) c.root = mod12 (c.root + n); }

std::vector<Idea> progressions (const Key& key, const Recipe& R0, int count)
{
    Recipe R = R0; R.style = std::max (0, std::min (numStyles() - 1, R.style)); const auto s = stepsOf (key.scale); std::vector<Idea> out; auto same = [] (const Idea& a, const Idea& b) { for (size_t i = 0; i < a.chords.size(); ++i) if (a.chords[i].root != b.chords[i].root || a.chords[i].type != b.chords[i].type) return false; return true; };
    for (int k = 0; (int) out.size() < count && k < count * 60; ++k) {
        Idea I; const unsigned seed = (unsigned) R.seed * 7919u + (unsigned) k * 104729u + (unsigned) R.style * 15485863u;
        if (R.seed == 0) { if (k >= 8) break; I.chords = parse (library[R.style][s.minor ? 0 : 1][k], key, R.slotBeats); }
        else { for (int i = 0; i < 4; ++i) I.chords.push_back ({ i * R.slotBeats, R.slotBeats, key.root, Dim }); reroll (key, R, I, -1, seed); std::vector<int> roots; for (auto& c : I.chords) if (std::find (roots.begin(), roots.end(), c.root) == roots.end()) roots.push_back (c.root); if (roots.size() < (R.style == 5 ? 2u : 3u) || std::find (roots.begin(), roots.end(), key.root) == roots.end()) continue; }      // Dim marks a chord not written yet. A fresh idea must visit home and move about
        if (R.chords > 4) { auto a = I.chords; for (auto c : a) { c.start += 4 * R.slotBeats; I.chords.push_back (c); } reroll (key, R, I, 6, seed + 1); reroll (key, R, I, 7, seed + 2); }      // the second half answers the first with a new ending
        I.beats = (double) I.chords.size() * R.slotBeats; if (R.seed == 0) recolour (key, I, R.colour);
        if (std::none_of (out.begin(), out.end(), [&] (const Idea& o) { return same (o, I); })) out.push_back (std::move (I)); }
    return out;
}
}
