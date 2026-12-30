#include "Compose.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

namespace bl {
static int mod12 (int v) { return ((v % 12) + 12) % 12; }

const char* sourceName (Source s) { static const char* n[] = { "Full mix", "Instrument", "Vocal", "Bass" }; return n[(int) s]; }
rip::Mode modeFor (Source s) { return s == Source::Vocal ? rip::Mode::Vocal : s == Source::Bass ? rip::Mode::Bass : rip::Mode::Synth; }

// ------------------------------------------------------------------ chord vocabulary
struct Type { const char* name; std::vector<int> iv; };
static const std::vector<Type>& types()
{
    static const std::vector<Type> t {
        { "", { 0,4,7 } }, { "m", { 0,3,7 } }, { "dim", { 0,3,6 } }, { "sus2", { 0,2,7 } }, { "sus4", { 0,5,7 } },
        { "maj7", { 0,4,7,11 } }, { "m7", { 0,3,7,10 } }, { "7", { 0,4,7,10 } }, { "add9", { 0,4,7,2 } }, { "m(add9)", { 0,3,7,2 } },
        { "maj9", { 0,4,7,11,2 } }, { "m9", { 0,3,7,10,2 } } };
    return t;
}
enum { Maj, Min, Dim, Sus2, Sus4, Maj7, Min7, Dom7, Add9, MinAdd9, Maj9, Min9 };
const char* typeName (int t) { return types()[(size_t) t].name; }
int numTypes() { return (int) types().size(); }
std::vector<int> chordTones (int root, int type) { std::vector<int> o; for (int i : types()[(size_t) type].iv) o.push_back (mod12 (root + i)); return o; }
bool useFlats (const Key& k)
{
    // judge by the relative major, so D minor reads with B flat and B minor with F sharp
    static const int toMajor[] = { 0, 0, 3, 3, 10, 8, 5, 3, 0 };
    const int maj = mod12 (k.root + toMajor[std::max (0, std::min (8, k.scale))]);
    return maj == 0 || maj == 5 || maj == 10 || maj == 3 || maj == 8 || maj == 1;
}
std::string chordName (const Chord& c, bool flats)
{
    static const char* s[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    static const char* f[] = { "C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B" };
    return std::string (flats ? f[c.root] : s[c.root]) + typeName (c.type);
}

// ------------------------------------------------------------------ listening
Tempo findTempo (const rip::Analysis& A)
{
    Tempo r; const int n = (int) A.flux.size(); if (n < 800) return r;
    std::vector<double> x ((size_t) n); double mean = 0;
    for (int i = 0; i < n; ++i) { int a = std::max (0, i - 40), b = std::min (n, i + 41); double m = 0; for (int k = a; k < b; k += 4) m += A.flux[(size_t) k]; x[(size_t) i] = std::max (0.0, A.flux[(size_t) i] - m / ((b - a + 3) / 4)); mean += x[(size_t) i] / n; }
    double e0 = 0; for (auto& v : x) { v -= mean; e0 += v * v; } if (e0 < 1e-9) return r; e0 /= n;
    const int maxLag = std::min (n / 2, (int) (32 * 60.0 / 70 / A.fluxHop)); std::vector<double> ac ((size_t) maxLag + 2, 0);
    for (int l = 1; l <= maxLag; ++l) { double s = 0; for (int i = 0; i + l < n; ++i) s += x[(size_t) i] * x[(size_t) (i + l)]; ac[(size_t) l] = s / (n - l) / e0; }
    auto at = [&] (double lag) { int k = (int) lag; if (k < 1 || k + 1 > maxLag) return 0.0; double f = lag - k; return ac[(size_t) k] * (1 - f) + ac[(size_t) k + 1] * f; };
    auto comb = [&] (double bpm, std::initializer_list<int> ks) { double s = 0, w = 0; const double lag = 60 / bpm / A.fluxHop; for (int k : ks) if (k * lag < maxLag) { double best = -1; for (double d = -1; d <= 1; d += .5) best = std::max (best, at (k * lag + d)); s += best; w += 1; } return w > 0 ? s / w : 0; };
    double best = -1, bpm = 0; for (double b = 72; b < 180; b += .25) { double pr = std::exp (-.5 * std::pow (std::log2 (b / 126.0) / .55, 2)); double s = comb (b, { 1, 2, 4, 8 }) * (.35 + .65 * pr); if (s > best) { best = s; bpm = b; } }
    r.confidence = (float) std::max (0.0, std::min (1.0, comb (bpm, { 1, 2, 4, 8 })));
    // refine on long gaps, where a tiny tempo error adds up to something visible
    double fine = bpm, fb = -9; for (double b = bpm - .6; b <= bpm + .6; b += .01) { double s = 0, w = 0; const double lag = 60 / b / A.fluxHop; for (int k : { 4, 8, 16, 24, 32 }) if (k * lag < maxLag) { s += at (k * lag); w += 1; } if (w > 0 && s / w > fb) { fb = s / w; fine = b; } }
    if (std::abs (fine - std::round (fine)) < .12) fine = std::round (fine); r.bpm = fine;
    const double spb = 60 / r.bpm; double bp = -1e9; for (int k = 0; k < 96; ++k) { double ph = spb * k / 96, s = 0; int c = 0; for (double t = ph; t < A.seconds - .02; t += spb, ++c) { int i = (int) std::lround (t / A.fluxHop); double m = -1; for (int d = -1; d <= 1; ++d) if (i + d >= 0 && i + d < n) m = std::max (m, x[(size_t) (i + d)]); s += m; } if (c && s / c > bp) { bp = s / c; r.phase = ph; } }
    if (r.phase < .045 || r.phase > spb - .045) r.phase = 0;
    return r;
}

// Adds every sounding pitch to f(time, pitch, weight)
template <typename F> static void eachPitch (const rip::Analysis& A, Source src, F f)
{
    if ((src == Source::Vocal || src == Source::Bass) && ! A.f0.empty())
        for (size_t i = 0; i < A.f0.size(); ++i) if (A.conf[i] > .55f && A.f0[i] > 20) f ((double) i * A.f0Hop, (int) std::lround (69 + 12 * std::log2 (A.f0[i] / 440.0)), A.conf[i], A.f0Hop);
    const float scale = src == Source::Vocal ? .15f : src == Source::Bass ? .3f : 1.f;
    for (int t = 0; t < A.poly.frames; ++t) for (int p = 0; p < 88; ++p) { float v = A.poly.n (t, p); if (v > .22f) f (t * A.poly.hop, p + 21, scale * v * (p + 21 > 84 ? .5f : 1.f), A.poly.hop); }
}

Harmony::Harmony (const rip::Analysis& A, Source src, double bpm, double origin)
{
    const double q = 60 / bpm / 4; const int n = std::max (0, (int) std::ceil ((A.seconds - origin) / q - .25)); cells.assign ((size_t) n, Chroma {}); lows = cells;
    eachPitch (A, src, [&] (double t, int p, float w, double dt) { int i = (int) std::floor ((t + dt * .5 - origin) / q); if (i < 0 || i >= n) return; const float beat = i % 4 == 0 ? 1.25f : i % 4 == 2 ? 1.f : .85f; cells[(size_t) i][(size_t) mod12 (p)] += (float) (w * dt * beat); if (p < 52) lows[(size_t) i][(size_t) mod12 (p)] += (float) (w * dt); });
}
Chroma Harmony::at (double s, double len, double loop, Chroma* low) const
{
    Chroma c {}; if (low) low->fill (0); const int n = (int) cells.size(), a = (int) std::lround (s * 4), l = std::max (1, (int) std::lround (len * 4)), step = loop > 0 ? (int) std::lround (loop * 4) : n + l + a + 1;
    for (int b = a; b < n; b += step) for (int i = std::max (0, b); i < std::min (n, b + l); ++i) for (size_t k = 0; k < 12; ++k) { c[k] += cells[(size_t) i][k]; if (low) (*low)[k] += lows[(size_t) i][k]; }
    return c;
}

// ------------------------------------------------------------------ choosing chords
struct Fit { float score, share, weight; };
static Fit measure (const Chroma& c, const Chroma& low, int root, int type)
{   // chord tones help, scale colours cost a little, a note a semitone above a chord tone grates
    const float sum = std::accumulate (c.begin(), c.end(), 0.f); if (sum < 1e-4f) return { 0, .5f, 0 };
    unsigned m = 0; auto tones = chordTones (root, type); for (int t : tones) m |= 1u << t; float s = 0, good = 0;
    for (int p = 0; p < 12; ++p) { const float v = c[(size_t) p] / sum; if (m >> p & 1) { s += v * (p == root ? 1.05f : 1.f); good += v; } else if (m >> mod12 (p - 1) & 1) s -= v * .9f; else { s -= v * .12f; good += v * .45f; } }
    s -= .045f * (float) ((int) tones.size() - 3);                                       // a bigger chord always covers more, so it must earn its extra notes
    const float ls = std::accumulate (low.begin(), low.end(), 0.f); if (ls > .02f * sum) s += .45f * low[(size_t) root] / ls;
    return { s, good, std::min (1.f, sum * 6) };
}
Key findKey (const rip::Analysis& A, Source src, const Harmony& H)
{
    double h[12] = {}; eachPitch (A, src, [&] (double, int p, float w, double dt) { h[mod12 (p)] += w * dt * (p < 52 ? 1.35 : 1.0); });
    // key profiles from Albrecht and Shanahan (2013)
    static const double P[2][12] = { { .238,.006,.111,.006,.137,.094,.016,.214,.009,.080,.008,.081 }, { .220,.006,.104,.123,.019,.103,.012,.214,.062,.022,.061,.052 } };
    double tot = 0; for (double& v : h) { v = std::sqrt (v); tot += v; } Key k; if (tot <= 0) return k;
    // Step 1: which seven notes? Step 2: a key and its relative share all seven, so where the loop starts and rests decides which is home.
    double corr[2][12], fits[2][12], home[2][12]; Chroma bar[4], low[4]; for (int i = 0; i < 4; ++i) bar[i] = H.at (i * 4, 4, 16, &low[i]);
    for (int m = 0; m < 2; ++m) for (int r = 0; r < 12; ++r) {
        double a = 0, b = 0, c = 0, in = 0; const unsigned mask = rip::scaleMask (m + 1); for (int i = 0; i < 12; ++i) { double v = h[(i + r) % 12], x = v - tot / 12, y = std::sqrt (P[m][i]) - .26; a += x * y; b += x * x; c += y * y; if (mask >> i & 1) in += v / tot; }
        corr[m][r] = a / std::sqrt (b * c + 1e-12); fits[m][r] = in; static const double w[] = { .5, .1, .28, .12 }; double t = 0; for (int i = 0; i < 4; ++i) t += w[i] * measure (bar[i], low[i], r, m).score; home[m][r] = t; }
    const bool sparse = src == Source::Bass; double best = -9, second = -9;      // a bassline rarely uses all seven notes, so its home note counts sooner
    auto pick = [&] (double v, int r, int m) { if (v > best) { second = best; best = v; k.root = r; k.scale = m + 1; } else second = std::max (second, v); };
    if (sparse) { for (int m = 0; m < 2; ++m) for (int r = 0; r < 12; ++r) pick (3 * fits[m][r] + .5 * corr[m][r] + .6 * home[m][r] + (m ? .03 : 0), r, m); }
    else { int set = 0; double sb = -9; for (int r = 0; r < 12; ++r) { double v = 3 * fits[0][r] + std::max (corr[0][r], corr[1][(r + 9) % 12]); if (v > sb) { sb = v; set = r; } }
           for (int m = 0; m < 2; ++m) { const int r = m ? (set + 9) % 12 : set; pick (.6 * corr[m][r] + .6 * home[m][r] + (m ? .06 : 0), r, m); } }      // dance music leans minor
    k.confidence = (float) std::max (0.0, std::min (1.0, (best - second) * 6)); return k;
}

struct Option { int root, type; float prior; };
static std::vector<Option> pool (const Key& k, bool rich)
{
    std::vector<Option> o; const int sc = k.scale <= 0 ? 1 : k.scale == 7 ? 2 : k.scale == 8 ? 1 : k.scale; const unsigned mask = rip::scaleMask (sc); std::vector<int> d; for (int i = 0; i < 12; ++i) if (mask >> i & 1) d.push_back (i);
    const bool minor = ! (mask >> 4 & 1); static const float pm[] = { 0, -.9f, -.08f, -.08f, -.16f, -.02f, -.04f }, pM[] = { 0, -.12f, -.18f, -.02f, -.03f, -.02f, -.9f };
    auto in = [&] (int i) { return (mask >> mod12 (i)) & 1; };
    for (size_t i = 0; i < d.size(); ++i) {
        const int r = d[i]; const bool M = in (r + 4), m = in (r + 3), five = in (r + 7), flat5 = in (r + 6); const float pr = (minor ? pm : pM)[std::min<size_t> (i, 6)]; const int root = mod12 (k.root + r); const bool nine = in (r + 2);
        if (! five) { if (m && flat5) o.push_back ({ root, Dim, -.55f }); continue; }
        const bool major = M; o.push_back ({ root, major ? Maj : Min, pr }); if (in (r + 5)) o.push_back ({ root, Sus4, pr - (rich ? .16f : .3f) }); if (nine) o.push_back ({ root, Sus2, pr - (rich ? .12f : .26f) });
        if (rich) { const float x = pr + .05f; if (major && in (r + 11)) { o.push_back ({ root, Maj7, x }); if (nine) o.push_back ({ root, Maj9, x - .02f }); } if (major && in (r + 10)) o.push_back ({ root, Dom7, x - .06f }); if (! major && in (r + 10)) { o.push_back ({ root, Min7, x }); if (nine) o.push_back ({ root, Min9, x - .02f }); } if (nine) o.push_back ({ root, major ? Add9 : MinAdd9, x - .01f }); }
    }
    // borrowed chords: used when the audio really asks for them
    auto extra = [&] (int r, int t, float p) { const int root = mod12 (k.root + r); for (auto& q : o) if (q.root == root && q.type == t) return; o.push_back ({ root, t, p }); };
    if (minor) { extra (7, Maj, -.34f); extra (5, Maj, -.4f); extra (1, Maj, -.6f); } else { extra (10, Maj, -.32f); extra (5, Min, -.42f); extra (8, Maj, -.45f); }
    return o;
}
static float move (const Option& a, const Option& b)
{
    if (a.root == b.root) return a.type == b.type ? -.36f : -.46f; const int d = mod12 (b.root - a.root);
    switch (d) { case 5: return .09f; case 7: return .06f; case 3: case 4: case 8: case 9: return .07f; case 2: case 10: return .06f; case 6: return -.35f; default: return -.02f; }
}
void refreshFit (const Harmony& H, Idea& I)
{
    double s = 0, w = 0; for (auto& c : I.chords) { Chroma low, x = H.at (c.start, c.len, I.beats, &low); auto f = measure (x, low, c.root, c.type); double k = std::accumulate (x.begin(), x.end(), 0.0); s += f.share * k; w += k; } I.fit = w > 0 ? (float) (s / w) : 0;
}
float chordFit (const Harmony& H, const Chord& c, double loop) { Chroma low, x = H.at (c.start, c.len, loop, &low); return measure (x, low, c.root, c.type).share; }

std::vector<Idea> suggest (const Harmony& H, const Key& key, const Shape& sh, int count)
{
    std::vector<Idea> out; if (H.empty()) return out; const double slot = sh.slotBeats; const bool loop = sh.loopBars > 0;
    const double beats = loop ? sh.loopBars * 4.0 : std::max (slot, std::ceil (H.beats() / 16 - 1e-6) * 16); const int n = std::max (1, (int) std::lround (beats / slot));
    auto opts = pool (key, styles[std::max (0, std::min (numStyles() - 1, sh.style))].rich); std::mt19937 rng ((unsigned) sh.seed * 7919u + 17u); std::uniform_real_distribution<float> u (-1, 1); if (sh.seed) for (auto& o : opts) o.prior += u (rng) * .16f;
    // for each slot keep only the best-fitting flavour of each root, so the search spends its effort on different progressions
    std::vector<int> roots; for (auto& o : opts) if (std::find (roots.begin(), roots.end(), o.root) == roots.end()) roots.push_back (o.root);
    const size_t K = roots.size(); std::vector<float> em ((size_t) n * K, -99.f); std::vector<int> pick ((size_t) n * K, 0);
    for (int i = 0; i < n; ++i) { Chroma low, c = H.at (i * slot, slot, loop ? beats : 0, &low); for (size_t k = 0; k < opts.size(); ++k) { auto f = measure (c, low, opts[k].root, opts[k].type); const float v = 1.9f * f.score * f.weight + opts[k].prior; const size_t q = (size_t) i * K + (size_t) (std::find (roots.begin(), roots.end(), opts[k].root) - roots.begin()); if (v > em[q]) { em[q] = v; pick[q] = (int) k; } } }
    auto opt = [&] (int i, size_t k) -> const Option& { return opts[(size_t) pick[(size_t) i * K + k]]; };
    struct Path { float s; std::vector<unsigned char> v; }; const size_t W = 900; std::vector<Path> beam; std::vector<float> score;
    for (size_t k = 0; k < K; ++k) { const int d = mod12 (roots[k] - key.root); beam.push_back ({ em[k] + (d == 0 ? .14f : d == 9 || d == 8 || d == 5 ? .05f : 0.f), { (unsigned char) k } }); }
    for (int i = 1; i < n; ++i) {
        score.clear(); for (auto& b : beam) for (size_t k = 0; k < K; ++k) { float s = b.s + em[(size_t) i * K + k] + move (opt (i - 1, b.v.back()), opt (i, k)); if (loop && b.v.size() > 1 && b.v[b.v.size() - 2] == k) s -= .1f; score.push_back (s); }
        std::vector<size_t> ix (score.size()); std::iota (ix.begin(), ix.end(), (size_t) 0); const size_t w = std::min (W, ix.size()); std::partial_sort (ix.begin(), ix.begin() + (long) w, ix.end(), [&] (size_t a, size_t b) { return score[a] > score[b]; });
        std::vector<Path> nb; nb.reserve (w); for (size_t j = 0; j < w; ++j) { Path q { score[ix[j]], beam[ix[j] / K].v }; q.v.push_back ((unsigned char) (ix[j] % K)); nb.push_back (std::move (q)); } beam.swap (nb); }
    if (loop && n > 1) for (auto& b : beam) b.s += move (opt (n - 1, b.v.back()), opt (0, b.v[0]));
    std::stable_sort (beam.begin(), beam.end(), [] (const Path& a, const Path& b) { return a.s > b.s; });
    // keep ideas that are different to the ear: at least a quarter of the roots must change (two for a four-chord loop)
    std::vector<const Path*> kept; for (int need = std::max (n > 2 ? 2 : 1, n / 4); need >= 1 && (int) kept.size() < count; --need) for (auto& b : beam) { bool ok = true; for (auto* p : kept) { int d = 0; for (int i = 0; i < n; ++i) d += p->v[(size_t) i] != b.v[(size_t) i]; if (d < need) { ok = false; break; } } if (ok) { kept.push_back (&b); if ((int) kept.size() >= count) break; } }
    for (auto* p : kept) { Idea I; I.beats = beats; for (int i = 0; i < n; ++i) { auto& o = opt (i, p->v[(size_t) i]); if (! I.chords.empty() && I.chords.back().root == o.root && I.chords.back().type == o.type) I.chords.back().len += slot; else I.chords.push_back ({ i * slot, slot, o.root, o.type }); } refreshFit (H, I); out.push_back (std::move (I)); }
    return out;
}

std::vector<Chord> alternatives (const Harmony& H, const Key& key, const Idea& I, int ix, int count)
{
    std::vector<Chord> out; if (ix < 0 || ix >= (int) I.chords.size()) return out; const auto& c = I.chords[(size_t) ix]; Chroma low, x = H.at (c.start, c.len, I.beats, &low); std::vector<std::pair<float, Chord>> v;
    const size_t n = I.chords.size(); const Option a { I.chords[(ix + n - 1) % n].root, I.chords[(ix + n - 1) % n].type, 0 }, b { I.chords[(ix + 1) % n].root, I.chords[(ix + 1) % n].type, 0 };
    for (auto& o : pool (key, true)) { if (o.root == c.root && o.type == c.type) continue; auto f = measure (x, low, o.root, o.type); float s = 1.9f * f.score * f.weight + o.prior; if (n > 1) s += move (a, o) + move (o, b); v.push_back ({ s, { c.start, c.len, o.root, o.type } }); }
    std::stable_sort (v.begin(), v.end(), [] (auto& p, auto& q) { return p.first > q.first; }); int per[12] = {}; for (auto& p : v) if (per[p.second.root]++ < 2 && (int) out.size() < count) out.push_back (p.second); return out;
}
bool passingChord (const Harmony& H, const Key& key, Idea& I, int ix)
{
    if (ix < 0 || ix >= (int) I.chords.size() || I.chords[(size_t) ix].len < 2) return false; auto& c = I.chords[(size_t) ix]; const auto to = I.chords[(size_t) (ix + 1) % I.chords.size()]; const double len = c.len >= 4 ? 1 : c.len / 2; const double st = c.start + c.len - len; Chroma low, x = H.at (st, len, I.beats, &low);
    float best = -99; Chord pick; for (auto& o : pool (key, false)) { if (o.root == c.root || o.root == to.root || o.type == Sus2 || o.type == Sus4) continue; const int d = mod12 (to.root - o.root); float lead = d == 5 ? .5f : d == 1 || d == 11 ? .4f : d == 2 || d == 10 ? .3f : 0; auto f = measure (x, low, o.root, o.type); float s = lead + 1.4f * f.score * f.weight + o.prior * .5f; if (s > best) { best = s; pick = { st, len, o.root, o.type }; } }
    if (best < -90) return false; c.len -= len; I.chords.insert (I.chords.begin() + ix + 1, pick); refreshFit (H, I); return true;
}

// ------------------------------------------------------------------ writing parts
const Style styles[] = { { "Balearic prog", 5, 1, 2, 0, true, 0 }, { "Cyberfunk", 4, 0, 5, 1, true, 3 }, { "90s piano rave", 3, 2, 1, 2, false, 2 }, { "Deep house", 2, 0, 6, 6, true, 1 }, { "Uplifting trance", 6, 2, 2, 7, false, 4 }, { "Techno", 2, 0, 3, 3, false, 1 }, { "Chilled pads", 0, 1, 0, 4, true, 5 } };
int numStyles() { return 7; }
const char* const chordPatterns[] = { "Held", "Held, every bar", "Offbeat stabs", "House piano", "Funk stabs", "Rolling syncopation", "Trance gate", "Pulse 1/8", "Arp up", "Arp up and down" }; int numChordPatterns() { return 10; }
const char* const pedals[] = { "No pedal", "Hold key note", "Hold chord roots" }; int numPedals() { return 3; }
const char* const voicings[] = { "Close", "Open", "Big" }; int numVoicings() { return 3; }
const char* const bassPatterns[] = { "Held root", "Offbeat", "Rolling 1/16", "Driving 1/8", "Octave bounce", "Funk line", "Deep pocket" }; int numBassPatterns() { return 7; }

double partBeats (const Idea& I) { return I.beats < 32 ? I.beats * std::max (1.0, std::floor (32 / I.beats)) : I.beats; }     // always at least 8 bars, so fills land properly
static const Chord* chordAt (const Idea& I, double b) { b = std::fmod (b, I.beats); for (auto& c : I.chords) if (b >= c.start - 1e-6 && b < c.start + c.len - 1e-6) return &c; return I.chords.empty() ? nullptr : &I.chords.back(); }

static std::vector<std::vector<int>> voice (const Idea& I, const Groove& g)
{   // each chord takes the inversion closest to the one before it
    std::vector<std::vector<int>> out; std::vector<int> prev; const double centre = g.voicing ? 59 : 62;      // spread voicings reach higher, so start lower and leave the top for the melody
    for (auto& c : I.chords) { auto t = chordTones (c.root, c.type); std::vector<int> best; double bc = 1e9; const int n = (int) t.size();
        for (int inv = 0; inv < n; ++inv) for (int base = 48; base < 72; ++base) { if (mod12 (base) != t[(size_t) inv]) continue; std::vector<int> pcs (t); std::sort (pcs.begin(), pcs.end(), [&] (int a, int b) { return mod12 (a - base) < mod12 (b - base); }); std::vector<int> v; for (int p : pcs) v.push_back (base + mod12 (p - base)); double mean = 0; for (int p : v) mean += p / (double) n; double cost = std::abs (mean - centre) * .45; for (size_t i = 1; i < v.size(); ++i) if (v[i] - v[i - 1] == 1) cost += i == 1 ? 1.5 : .6;
            if (! prev.empty()) { double m = 0; for (int p : v) { int d = 99; for (int q : prev) d = std::min (d, std::abs (p - q)); m += d; } for (int q : prev) { int d = 99; for (int p : v) d = std::min (d, std::abs (p - q)); m += d; } cost += m * .5; } if (cost < bc) { bc = cost; best = v; } }
        prev = best; auto v = best; if (g.voicing >= 1 && v.size() > 2) v[1] += 12; if (g.voicing == 2) { v.push_back (best[0] + 12); int r = 36 + c.root; while (r > *std::min_element (v.begin(), v.end()) - 3) r -= 12; while (r + 12 <= *std::min_element (v.begin(), v.end()) - 3) r += 12; if (r >= 36) v.push_back (r); }
        std::sort (v.begin(), v.end()); v.erase (std::unique (v.begin(), v.end()), v.end()); for (int& p : v) p += 12 * g.octave; out.push_back (v); }
    return out;
}
static std::vector<BeatNote> tidy (std::vector<BeatNote> n)
{
    std::stable_sort (n.begin(), n.end(), [] (auto& a, auto& b) { return a.start < b.start; }); int last[128]; std::fill (last, last + 128, -1);
    for (int i = 0; i < (int) n.size(); ++i) { int& l = last[std::max (0, std::min (127, n[(size_t) i].pitch))]; if (l >= 0) { auto& p = n[(size_t) l]; p.len = std::min (p.len, n[(size_t) i].start - p.start - .01); } l = i; } return n;
}
struct Step { double at, len; float vel; int what = 0; };      // sixteenths within a bar

// A long low note under the chords. It always sits below everything else in the part, so it never cuts a chord note short.
static void addPedal (std::vector<BeatNote>& n, const Idea& I, const Groove& g)
{
    int low = 127; for (auto& x : n) low = std::min (low, x.pitch); auto pitch = [&] (int pc) { int p = 36 + pc; while (p >= low) p -= 12; return p; }; const double total = partBeats (I);
    if (g.pedal == 1) n.push_back ({ 0, total * .995, pitch (g.tonic), .7f });
    else for (double r = 0; r < total - 1e-6; r += I.beats) for (size_t i = 0; i < I.chords.size();) { size_t j = i + 1; double len = I.chords[i].len; while (j < I.chords.size() && I.chords[j].root == I.chords[i].root) len += I.chords[j++].len; n.push_back ({ r + I.chords[i].start, len * .98, pitch (I.chords[i].root), .7f }); i = j; }
    std::stable_sort (n.begin(), n.end(), [] (auto& a, auto& b) { return a.start < b.start; });
}

std::vector<BeatNote> writeChords (const Idea& I, const Groove& g)
{
    if (g.pedal > 0 && ! I.chords.empty()) { Groove h = g; h.pedal = 0; auto n = writeChords (I, h); addPedal (n, I, g); return n; }
    std::vector<BeatNote> out; if (I.chords.empty()) return out; const auto V = voice (I, g); const double total = partBeats (I); const int bars = (int) std::lround (total / 4); static const std::vector<Step> none;
    auto put = [&] (double b, double len, const std::vector<int>& v, float vel) { for (size_t i = 0; i < v.size(); ++i) out.push_back ({ b, len, v[i], std::min (1.f, vel * (i + 1 == v.size() ? 1.06f : i == 0 ? 1.f : .92f)) }); };
    auto held = [&] (bool everyBar) { for (double r = 0; r < total - 1e-6; r += I.beats) for (size_t i = 0; i < I.chords.size(); ++i) { auto& c = I.chords[i]; double b = c.start, e = c.start + c.len; while (b < e - 1e-6) { double n = everyBar ? std::min (e, (std::floor (b / 4 + 1e-6) + 1) * 4) : e; put (r + b, (n - b) * .97, V[i], .72f); b = n; } } };
    if (g.chordPattern <= 1) { held (g.chordPattern == 1); return out; }
    static const std::vector<Step> pats[] = {
        { { 2,1.4,.85f }, { 6,1.4,.8f }, { 10,1.4,.86f }, { 14,1.4,.8f } },
        { { 0,2.4,.95f }, { 3,2.2,.84f }, { 6,1.6,.9f }, { 8,1.5,.72f }, { 10,2.4,.92f }, { 13,1.8,.82f } },
        { { 0,1.1,.95f }, { 3,.9,.78f }, { 6,1.3,.9f }, { 7,.7,.6f }, { 10,1.1,.86f }, { 13,.9,.74f }, { 14,1.2,.88f } },
        { { 0,2.6,.88f }, { 3,2.6,.78f }, { 6,2.6,.84f }, { 9,2.6,.76f }, { 12,1.7,.82f }, { 14,1.7,.74f } },
        { { 0,.6,.95f }, { 2,.6,.74f }, { 3,.6,.66f }, { 4,.6,.9f }, { 6,.6,.74f }, { 7,.6,.66f }, { 8,.6,.92f }, { 10,.6,.74f }, { 11,.6,.66f }, { 12,.6,.9f }, { 14,.6,.76f }, { 15,.6,.7f } },
        { { 0,1.5,.9f }, { 2,1.5,.7f }, { 4,1.5,.82f }, { 6,1.5,.7f }, { 8,1.5,.86f }, { 10,1.5,.7f }, { 12,1.5,.82f }, { 14,1.5,.72f } } };
    auto index = [&] (double b) { const Chord* c = chordAt (I, b); return (size_t) (c - I.chords.data()); }; auto left = [&] (double b, size_t i) { return I.chords[i].start + I.chords[i].len - std::fmod (b, I.beats); };
    if (g.chordPattern >= 8) { for (int s = 0; s < bars * 16; ++s) { double b = s / 4.0; size_t i = index (b); auto v = V[i]; if (v.size() < 4) v.push_back (v[0] + 12); if (g.chordPattern == 9) v.push_back (v[1] + 12); int k = (int) std::lround ((std::fmod (b, I.beats) - I.chords[i].start) * 4), n = (int) v.size(); int j = g.chordPattern == 8 ? k % n : [&] { int m = k % (2 * n - 2); return m < n ? m : 2 * n - 2 - m; }(); out.push_back ({ b, .21, v[(size_t) j], k % 4 == 0 ? .88f : .68f }); } return out; }
    for (int bar = 0; bar < bars; ++bar) for (auto& s : pats[g.chordPattern - 2]) { double b = bar * 4 + s.at / 4; size_t i = index (b); put (b, std::min (s.len / 4, left (b, i) * .97), V[i], s.vel); }
    return tidy (std::move (out));
}

std::vector<BeatNote> writeBass (const Idea& I, const Key& key, const Groove& g)
{
    std::vector<BeatNote> out; if (I.chords.empty()) return out; const double total = partBeats (I); const int bars = (int) std::lround (total / 4); const unsigned mask = rip::scaleMask (key.scale <= 0 ? 1 : key.scale);
    auto rootOf = [&] (const Chord& c) { int p = 24 + c.root; if (p < 29) p += 12; return p + 12 * g.bassOctave; };       // F1 to E2
    if (g.bassPattern == 0) { for (double r = 0; r < total - 1e-6; r += I.beats) for (auto& c : I.chords) out.push_back ({ r + c.start, c.len * .97, rootOf (c), .8f }); return out; }
    // what: 0 root, 1 octave, 2 fifth, 3 step into the next chord
    static const std::vector<Step> pats[] = {
        { { 2,1.6,.9f }, { 6,1.6,.86f }, { 10,1.6,.9f }, { 14,1.6,.86f } },
        { { 1,.8,.7f }, { 2,.8,.92f }, { 3,.8,.78f }, { 5,.8,.7f }, { 6,.8,.92f }, { 7,.8,.78f }, { 9,.8,.7f }, { 10,.8,.92f }, { 11,.8,.78f }, { 13,.8,.7f }, { 14,.8,.92f }, { 15,.8,.78f } },
        { { 0,1.6,.92f }, { 2,1.6,.8f }, { 4,1.6,.88f }, { 6,1.6,.8f }, { 8,1.6,.9f }, { 10,1.6,.8f }, { 12,1.6,.88f }, { 14,1.6,.82f } },
        { { 0,1.4,.92f }, { 2,1.4,.8f,1 }, { 4,1.4,.9f }, { 6,1.4,.8f,1 }, { 8,1.4,.92f }, { 10,1.4,.8f,1 }, { 12,1.4,.9f }, { 14,1.4,.8f,1 } },
        { { 0,2.2,.95f }, { 3,.8,.74f }, { 4,.7,.86f,1 }, { 6,1.3,.9f }, { 7.5,.4,.6f }, { 8,1,.84f,2 }, { 10,1.4,.9f }, { 11.5,.4,.6f,1 }, { 12,.8,.84f,1 }, { 14,1.6,.88f,3 } },
        { { 0,2.6,.9f }, { 3,2.4,.78f }, { 7,1.4,.74f }, { 10,3.2,.88f }, { 14,1.4,.76f,3 } } };
    for (int bar = 0; bar < bars; ++bar) for (auto& s : pats[g.bassPattern - 1]) { double b = bar * 4 + s.at / 4; const Chord* c = chordAt (I, b); int p = rootOf (*c); const double left = c->start + c->len - std::fmod (b, I.beats); auto tones = chordTones (c->root, c->type);
        if (s.what == 1) p += 12; else if (s.what == 2) p += mod12 (tones[2] - c->root); else if (s.what == 3) { const Chord* nx = chordAt (I, b - std::fmod (b, 4.0) + 4); if (nx != c && left <= .51) { int t = rootOf (*nx), dir = t >= p ? -1 : 1; for (int d = 1; d < 3; ++d) if (mask >> mod12 (t + dir * d - key.root) & 1) { p = t + dir * d; break; } } else p += mod12 (tones[2] - c->root); }
        out.push_back ({ b, std::min (s.len / 4, left * .97), p, s.vel }); }
    return tidy (std::move (out));
}

// The six fixed patterns from before 0.4, kept so older projects sound the way they were left
std::vector<BeatNote> writeFirstDrums (const Idea& I, const Groove& g)
{   // General MIDI: 36 kick, 38 snare, 39 clap, 37 rim, 42 closed hat, 46 open hat, 70 shaker, 49 crash, 41/45/48 toms
    std::vector<BeatNote> out; const int bars = (int) std::lround (partBeats (I) / 4), st = g.drumStyle == 6 ? 1 : g.drumStyle == 7 ? 0 : g.drumStyle; auto hit = [&] (int bar, double s, int p, float v) { out.push_back ({ bar * 4 + s / 4, p == 46 ? .4 : p == 49 ? 2 : .2, p, v }); };
    for (int b = 0; b < bars; ++b) { const bool end = b % 8 == 7, half = b % 4 == 3; const bool four = st == 0 || st == 1 || st == 3; if (b % 8 == 0 && st != 4) hit (b, 0, 49, .7f);
        if (g.kick) { if (four) { for (int k = 0; k < 4; ++k) if (! (end && k == 3)) hit (b, k * 4, 36, .98f); } else if (st == 2) { hit (b, 0, 36, .98f); hit (b, 2, 36, .8f); hit (b, 10, 36, .95f); if (b % 2) hit (b, 7, 36, .7f); } else if (st == 4) { hit (b, 0, 36, .9f); hit (b, 7, 36, .6f); hit (b, 10, 36, .84f); } else { hit (b, 0, 36, .98f); hit (b, 10, 36, .92f); if (b % 2) hit (b, 7, 36, .66f); } }
        const int back = st == 2 ? 38 : st == 4 ? 37 : 39; if (st != 3) { hit (b, 4, back, .9f); hit (b, 12, back, .92f); } else if (b % 2) hit (b, 12, 39, .7f); if (st == 1) hit (b, 12, 38, .55f);
        if (st == 0) { for (int k = 0; k < 4; ++k) hit (b, k * 4 + 2, 46, .78f); for (int k = 0; k < 16; ++k) if (k % 4 != 2) hit (b, k, 70, k % 4 == 0 ? .34f : k % 2 ? .46f : .4f); if (half) hit (b, 15, 42, .5f); }
        if (st == 1) { for (int k = 0; k < 4; ++k) { hit (b, k * 4 + 2, 46, .74f); hit (b, k * 4, 42, .5f); hit (b, k * 4 + 1.16, 42, .38f); hit (b, k * 4 + 3.16, 42, .56f); } }
        if (st == 2) { for (int k = 0; k < 16; k += 2) hit (b, k, k == 14 && half ? 46 : 42, k % 4 == 0 ? .66f : .5f); hit (b, 7, 38, .3f); hit (b, 9, 38, .34f); if (half) hit (b, 15, 38, .5f); }
        if (st == 3) { for (int k = 0; k < 4; ++k) hit (b, k * 4 + 2, 46, .72f); for (int k = 0; k < 16; ++k) hit (b, k, 42, k % 4 == 2 ? .2f : k % 2 ? .34f : .44f); hit (b, 3, 37, .5f); hit (b, 11, 37, .54f); if (b % 2) hit (b, 14, 37, .42f); }
        if (st == 4) for (int k = 0; k < 8; ++k) hit (b, k * 2 + (k % 2 ? .3 : 0), 42, k % 2 ? .36f : .5f);
        if (st == 5) { for (int k = 0; k < 4; ++k) { hit (b, k * 4 + 2, 46, .6f); hit (b, k * 4, 42, .5f); hit (b, k * 4 + 3.4, 42, .46f); } hit (b, 7.4, 37, .4f); hit (b, 14.4, 38, .3f); }
        if (end) { const int s = st == 4 ? 37 : 38; hit (b, 13, s, .5f); hit (b, 14, s, .66f); hit (b, 15, s, .82f); if (four) { hit (b, 12, 48, .7f); hit (b, 14, 45, .74f); hit (b, 15, 41, .8f); } } }
    if (g.busy < 2) out.erase (std::remove_if (out.begin(), out.end(), [&] (auto& n) { return n.vel < (g.busy ? .42f : .6f); }), out.end()); if (g.busy > 2) for (int b = 0; b < bars; ++b) for (int s = 0; s < 16; ++s) if (st || g.busy > 3) out.push_back ({ b * 4 + s / 4.0, .2, st ? 70 : 42, s % 4 == 2 ? .5f : .3f });
    std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.start < b.start; }); return out;
}

// ------------------------------------------------------------------ melody
const char* const melodyStyles[] = { "Anthem lead", "Pluck hook", "Vocal-style line", "Funk riff", "Trance lead", "Slow and spacious", "Call and answer" }; int numMelodyStyles() { return 7; }

// Two bars of sixteenths. X = accented note, x = note, - = hold, . = rest
static const char* const rhythms[7][4] = {
    { "X-----x-X---x---X-----x-x-------", "X---x-X-----x---X---x-x-----x-x-", "X-------x---x---X-----x-----x---", "x---X-----x-x---X-----x---------" },
    { "X..x..x...x..x..X..x..x...x.x...", "X.x...x..x..x...X.x...x..x.x.x..", "x..x.x..X..x..x.x..x.x..X.......", "X...x..x..x.x...X...x..x..x....." },
    { "x-x-X---x-x---..x-x-X---x-----..", "..x-x-x-X-----x-x---x-----......", "X---x-x---x-x---X-----x-x---....", "x-X---x-x-X---..x-X---x-x-----.." },
    { "X.xx..x.X..x.x..X.xx..x.x.x.....", "X..x.xx...x.x...X..x.xx.x...x.x.", "x.x.X..xx.x...x.x.x.X..x........", "X.x..xx.x..x..x.X.x..xx.x......." },
    { "X-xx-xx-X-xx-xx-X-xx-xx-X-x-x-x-", "X--x--x-X--x--x-X--x--x-x-x-x-x-", "X-x-x-xx-xx-x-x-X-x-x-xx-xx-x---", "X--x--x--x--x-x-X--x--x--x--x---" },
    { "X-----------x---X---------------", "X-------x-------X-----------x---", "....X-------x-------X-----------", "X---------x-----x-----------...." },
    { "X-x-x-X---......x-x-X-----......", "X--x--X-..............x-x-X---..", "x-x-X---x---....................", "X-x---x-X---............x-x-x---" } };

std::vector<BeatNote> writeMelody (const Idea& I, const Key& key, const Harmony& H, const Groove& g, int seed, float* costOut)
{
    std::vector<BeatNote> out; if (I.chords.empty()) return out;
    const double total = partBeats (I); const int style = std::max (0, std::min (6, g.melodyStyle)); const bool riff = style == 1 || style == 3 || style == 4; const unsigned mask = rip::scaleMask (key.scale <= 0 ? 1 : key.scale);
    std::mt19937 rng ((unsigned) seed * 2654435761u + 99u); auto rnd = [&] { return (float) (rng() % 10000) / 10000.f; };
    // the hook's rhythm, plus a different one for the lift; small changes keep the four shapes from sounding stock
    const int ra = (int) (rng() % 4), rb = (ra + 1 + (int) (rng() % 3)) % 4; std::string A = rhythms[style][ra], B = rhythms[style][rb];
    auto vary = [&] (std::string& r) { for (int t = 0; t < 2; ++t) { const size_t i = 2 + rng() % 28; if (rnd() < .5f && r[i] == 'x' && r[i - 1] == '-') r[i] = '-'; else if (r[i] == '-' && r[i + 1] == '-' && i % 2 == 0 && rnd() < .5f && ! (style == 5)) r[i] = 'x'; } };
    vary (A); vary (B); const int arch = (int) (rng() % 3); const int lo = 65, span = 17; const float mid = 72.f + rnd() * 3;
    struct Slot { double at, len; bool accent; }; std::vector<int> hook; int last = -1; double cost = 0, weight = 0;
    for (int ph = 0; ph * 8 < total - 1e-6; ++ph) {
        const int form = ph % 4; const bool lift = form == 2, close = form == 3; const std::string& r = lift ? B : A; std::vector<Slot> n;       // hook, hook with a twist, lift, hook resolved
        for (size_t i = 0; i < 32; ++i) if (r[i] == 'x' || r[i] == 'X') { size_t e = i + 1; while (e < 32 && r[e] == '-') ++e; n.push_back ({ ph * 8 + i / 4.0, (double) (e - i) / 4, r[i] == 'X' }); }
        if (close) while (n.size() > 2 && n.back().at > ph * 8 + 6) n.pop_back(); if (n.empty()) continue;
        while (! n.empty() && n.back().at >= total) n.pop_back(); if (close) n.back().len = std::max (n.back().len, std::min (2.0, ph * 8 + 8 - n.back().at));
        const size_t N = n.size(); std::vector<float> best (N * (size_t) span, 1e9f), own (N * (size_t) span, 1e9f); std::vector<int> from (N * (size_t) span, -1);
        for (size_t i = 0; i < N; ++i) {
            const Chord& c = *chordAt (I, n[i].at); const auto tones = chordTones (c.root, c.type); unsigned cm = 0; for (int t : tones) cm |= 1u << t; const Chroma s = H.at (std::fmod (n[i].at, I.beats), std::max (.5, n[i].len), I.beats); const float sum = std::accumulate (s.begin(), s.end(), 1e-6f);
            const double q = std::fmod (n[i].at, 1.0); const float strong = (q == 0 ? 1.f : q == .5 ? .55f : .3f) * .6f + std::min (1.f, (float) n[i].len) * .7f; const float x = N > 1 ? (float) i / (float) (N - 1) : 0;
            const float curve = arch == 0 ? std::sin (x * 3.14159f) * 4 : arch == 1 ? 3 - 5 * x : -2 + 5 * x; const float target = mid + curve + (lift ? 3.5f : 0) - (close ? 2 * x : 0);
            for (int k = 0; k < span; ++k) {
                const int p = lo + k, pc = p % 12; const bool chord = cm >> pc & 1, scale = mask >> mod12 (pc - key.root) & 1; if (! chord && ! scale) continue; float v = 0;
                if (! chord) { v += .95f * strong; if (n[i].len >= 1) v += .6f; if (cm >> mod12 (pc - 1) & 1) v += 1.1f * strong + .2f; if (cm >> mod12 (pc + 1) & 1 && ! scale) v += 1; } else if (pc == tones[1]) v -= .12f; else if (pc == c.root) v += .06f;
                v += 1.6f * (s[(size_t) mod12 (pc + 1)] + s[(size_t) mod12 (pc - 1)]) / sum * std::min (1.f, .4f + (float) n[i].len);       // keep a semitone away from what the sample is playing
                if (i + 1 == N) { if (close) v += pc == key.root ? -.7f : chord ? 0 : 1.2f; else if (form == 1 && pc == key.root) v += .5f; }
                v += .022f * (p - target) * (p - target); if (! lift && ph > 0 && i < hook.size()) v += .42f * std::min (4, std::abs (p - hook[i]));       // the hook has to be recognisable when it returns
                own[i * (size_t) span + (size_t) k] = v; const float noisy = v + (rnd() - .5f) * .75f;
                for (int j = 0; j < span; ++j) { float b; int prev; if (i == 0) { if (j) break; prev = last; b = 0; } else { b = best[(i - 1) * (size_t) span + (size_t) j]; prev = lo + j; if (b > 1e8f) continue; }
                    float m = 0; if (prev >= 0) { const int d = std::abs (p - prev); static const float leap[] = { .34f, 0, 0, .12f, .14f, .3f, 1.3f, .4f, .8f, .9f, 1.2f, 2, .7f }; m = d > 12 ? 2.5f : d == 0 && riff ? .06f : leap[d]; if (i == 0) m *= .5f; } if (b + m + noisy < best[i * (size_t) span + (size_t) k]) { best[i * (size_t) span + (size_t) k] = b + m + noisy; from[i * (size_t) span + (size_t) k] = j; } } } }
        size_t k = (size_t) (std::min_element (best.end() - span, best.end()) - (best.end() - span)); std::vector<int> pitch (N); for (size_t i = N; i-- > 0;) { pitch[i] = lo + (int) k; cost += own[i * (size_t) span + k]; weight += 1; k = (size_t) std::max (0, from[i * (size_t) span + k]); }
        if (ph == 0) hook = pitch; last = pitch.back(); for (size_t i = 0; i < N; ++i) out.push_back ({ n[i].at, std::min (n[i].len * (riff ? .8 : .95), total - n[i].at), pitch[i] + 12 * g.melodyOctave, n[i].accent ? .92f : i % 2 ? .74f : .8f });
    }
    if (costOut) { int seen = 0, hi = 0, low = 127; unsigned long long bits[2] = {}; for (auto& q : out) { bits[q.pitch >> 6] |= 1ull << (q.pitch & 63); hi = std::max (hi, q.pitch); low = std::min (low, q.pitch); } for (auto b : bits) while (b) { b &= b - 1; ++seen; } int same = 0; for (size_t i = 1; i < out.size(); ++i) same += out[i].pitch == out[i - 1].pitch;
        *costOut = (float) (cost / std::max (1.0, weight)) + .25f * (float) std::max (0, 5 - seen) + .1f * (float) std::max (0, 7 - (hi - low)) + .8f * std::max (0.f, (float) same / (float) std::max<size_t> (1, out.size()) - (riff ? .4f : .22f)); }
    return tidy (std::move (out));
}

std::vector<int> suggestMelodies (const Idea& I, const Key& key, const Harmony& H, const Groove& g, int batch, int count)
{
    struct C { float cost; int seed; std::vector<BeatNote> n; }; std::vector<C> all; for (int i = 0; i < 40; ++i) { C c; c.seed = batch * 40 + i + 1; c.n = writeMelody (I, key, H, g, c.seed, &c.cost); all.push_back (std::move (c)); }
    std::stable_sort (all.begin(), all.end(), [] (const C& a, const C& b) { return a.cost < b.cost; }); std::vector<const C*> kept;
    auto alike = [] (const C& a, const C& b) { int same = 0, na = 0, nb = 0; for (auto& x : a.n) { if (x.start >= 8) break; ++na; for (auto& y : b.n) if (std::abs (x.start - y.start) < .01 && x.pitch == y.pitch) { ++same; break; } } for (auto& y : b.n) nb += y.start < 8; return (float) same / (float) std::max (1, std::max (na, nb)); };      // only the hook matters to the ear
    for (float limit : { .35f, .55f, .8f, 1.1f }) for (auto& c : all) { if ((int) kept.size() >= count) break; bool ok = true; for (auto* k : kept) if (k == &c || alike (*k, c) >= limit) { ok = false; break; } if (ok) kept.push_back (&c); }
    std::vector<int> out; for (auto* k : kept) out.push_back (k->seed); return out;
}
}
