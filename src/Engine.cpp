#include "Engine.h"
#include <cmath>
#include <algorithm>
#include <complex>
#include <fstream>
#include <stdexcept>
#include <cstring>
#include <thread>
#include <map>
#ifdef _WIN32
 #define NOMINMAX
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>

namespace rip {
static const double PI = 3.14159265358979323846;
const char* modeName (Mode m) { static const char* n[] = { "Synth","Chords","Keys","Piano","Guitar","Strings","Bass","Lead","Vocal","Drums" }; return n[(int) m]; }

// ---------------------------------------------------------------- DSP helpers
std::vector<float> resample (const std::vector<float>& x, double ratio)
{
    if (x.empty() || std::abs (ratio - 1.0) < 1e-9) return x;
    const int zc = 24, res = 512; const double cut = std::min (1.0, ratio) * 0.94, beta = 8.6;
    auto i0 = [] (double v) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (v / (2 * k)) * (v / (2 * k)); s += t; if (t < 1e-12 * s) break; } return s; };
    const double half = zc / cut; const int n = (int) (half * res) + 2;
    std::vector<float> tab ((size_t) n + 1);
    for (int i = 0; i <= n; ++i) { double t = (double) i / res, u = t / half, w = u >= 1 ? 0 : i0 (beta * std::sqrt (1 - u * u)) / i0 (beta);
        double a = PI * t * cut; tab[(size_t) i] = (float) (w * cut * (i == 0 ? 1.0 : std::sin (a) / a)); }
    const long N = (long) x.size(), M = (long) std::floor ((double) N * ratio);
    std::vector<float> y ((size_t) std::max (0L, M));
    auto work = [&] (long a, long b) {
        for (long i = a; i < b; ++i) {
            double p = (double) i / ratio; long c0 = std::max (0L, (long) std::ceil (p - half)), c1 = std::min (N - 1, (long) std::floor (p + half)); double s = 0;
            for (long j = c0; j <= c1; ++j) { double q = std::abs (p - (double) j) * res; int k = (int) q; float f = (float) (q - k); s += x[(size_t) j] * (tab[(size_t) k] + f * (tab[(size_t) k + 1] - tab[(size_t) k])); }
            y[(size_t) i] = (float) s; } };
    int nt = std::max (1u, std::min (8u, std::thread::hardware_concurrency())); std::vector<std::thread> th;
    for (int t = 0; t < nt; ++t) th.emplace_back (work, M * t / nt, M * (t + 1) / nt);
    for (auto& t : th) t.join();
    return y;
}
static std::vector<float> mono (const Audio& a)
{
    std::vector<float> m (a.ch.empty() ? 0 : a.ch[0].size(), 0.f);
    for (auto& c : a.ch) for (size_t i = 0; i < m.size(); ++i) m[i] += c[i] / (float) a.ch.size();
    // A very wide synth can cancel when summed; if so, use the louder channel instead.
    if (a.ch.size() > 1) { auto e = [] (const std::vector<float>& v) { double s = 0; for (float f : v) s += (double) f * f; return s; };
        double em = e (m), e0 = e (a.ch[0]), e1 = e (a.ch[1]); if (em < 0.12 * std::max (e0, e1)) m = e0 > e1 ? a.ch[0] : a.ch[1]; }
    return m;
}
static void normalise (std::vector<float>& x) { float p = 0; for (float f : x) p = std::max (p, std::abs (f)); if (p > 1e-5f) for (float& f : x) f *= 0.9f / p; }

struct FFT { int n; std::vector<std::complex<float>> tw; std::vector<int> rev;
    explicit FFT (int N) : n (N), tw ((size_t) N / 2), rev ((size_t) N) { for (int i = 0; i < N / 2; ++i) tw[(size_t) i] = std::polar (1.f, (float) (-2 * PI * i / N));
        int lg = 0; while ((1 << lg) < N) ++lg; for (int i = 0; i < N; ++i) { int r = 0; for (int b = 0; b < lg; ++b) if (i >> b & 1) r |= 1 << (lg - 1 - b); rev[(size_t) i] = r; } }
    void run (std::complex<float>* a) const { for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (a[i], a[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1) { int h = len / 2, st = n / len; for (int i = 0; i < n; i += len) for (int k = 0; k < h; ++k) { auto w = tw[(size_t) (k * st)]; auto b = a[i + k + h];
            std::complex<float> v (b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real()); auto u = a[i + k]; a[i + k] = u + v; a[i + k + h] = u - v; } } } };

static void attackCurve (const std::vector<float>& x22, Analysis& A)
{   // log-spectral flux at 5 ms hop + frame level
    const int N = 512, H = 110; A.fluxHop = H / 22050.0; FFT f (N); int T = (int) (x22.size() / H) + 1; A.flux.assign ((size_t) T, 0); A.level.assign ((size_t) T, -100);
    std::vector<float> w ((size_t) N), prev (N / 2 + 1, 0.f), cur (N / 2 + 1); for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2 * PI * i / N);
    std::vector<std::complex<float>> b ((size_t) N); std::vector<std::vector<float>> hist;
    for (int t = 0; t < T; ++t) { double e = 0; for (int i = 0; i < N; ++i) { long j = (long) t * H + i - N / 2; float v = j >= 0 && j < (long) x22.size() ? x22[(size_t) j] : 0; e += v * v; b[(size_t) i] = v * w[(size_t) i]; }
        f.run (b.data()); double s = 0; for (int k = 1; k <= N / 2; ++k) cur[(size_t) k] = std::log1p (100.f * std::abs (b[(size_t) k]));
        hist.push_back (cur); const auto& old = hist.size() > 2 ? hist[hist.size() - 3] : prev;
        for (int k = 1; k <= N / 2; ++k) s += std::max (0.f, cur[(size_t) k] - old[(size_t) k]);
        if (hist.size() > 4) hist.erase (hist.begin());
        A.flux[(size_t) t] = (float) (s / (N / 2)); A.level[(size_t) t] = (float) (10 * std::log10 (e / N + 1e-10)); }
}

static void spectrum (const std::vector<float>& x22, Analysis& A)
{
    const int N = 2048, H = 256, B = 513; FFT f (N); const int T = (int) (x22.size() / H) + 1; A.specFrames = T; A.spec.assign ((size_t) T * B, -100.f); std::vector<float> w ((size_t) N); for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2 * PI * i / N);
    std::vector<std::complex<float>> b ((size_t) N); for (int t = 0; t < T; ++t) { for (int i = 0; i < N; ++i) { long j = (long) t * H + i - N / 2; b[(size_t) i] = (j >= 0 && j < (long) x22.size() ? x22[(size_t) j] : 0.f) * w[(size_t) i]; } f.run (b.data()); for (int k = 0; k < B; ++k) A.spec[(size_t) t * B + (size_t) k] = 10.f * std::log10 (std::norm (b[(size_t) k]) + 1e-5f); }
}

// ---------------------------------------------------------------- models
struct Engine::Impl {
    std::string dir; void* lib = nullptr; std::unique_ptr<Ort::Env> env; std::map<std::string, std::unique_ptr<Ort::Session>> s;
    std::vector<float> front; std::vector<float> net;
    Ort::MemoryInfo mem { nullptr };
    static std::basic_string<ORTCHAR_T> wide (const std::string& p) {
       #ifdef _WIN32
        int n = MultiByteToWideChar (CP_UTF8, 0, p.c_str(), -1, nullptr, 0); std::wstring w ((size_t) n, 0); MultiByteToWideChar (CP_UTF8, 0, p.c_str(), -1, &w[0], n); w.resize ((size_t) n - 1); return w;
       #else
        return p;
       #endif
    }
    Impl (const std::string& d, const std::string& l) : dir (d) {
       #ifdef _WIN32
        lib = (void*) LoadLibraryExW (wide (l).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        auto fn = lib ? (const OrtApiBase* (ORT_API_CALL*)()) (void*) GetProcAddress ((HMODULE) lib, "OrtGetApiBase") : nullptr;
       #else
        lib = dlopen (l.c_str(), RTLD_NOW | RTLD_LOCAL); auto fn = lib ? (const OrtApiBase* (*)()) dlsym (lib, "OrtGetApiBase") : nullptr;
       #endif
        if (! fn) throw std::runtime_error ("The AI runtime could not be loaded: " + l);
        auto api = fn()->GetApi (ORT_API_VERSION); if (! api) throw std::runtime_error ("The AI runtime is the wrong version"); Ort::InitApi (api);
        env = std::make_unique<Ort::Env> (ORT_LOGGING_LEVEL_ERROR, "midirip"); env->DisableTelemetryEvents(); mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
    }
    std::vector<float> drumNet;
    void floats (const std::string& n, std::vector<float>& w) { FILE* f = nullptr;
       #ifdef _WIN32
        f = _wfopen (wide (dir + "/" + n).c_str(), L"rb");
       #else
        f = fopen ((dir + "/" + n).c_str(), "rb");
       #endif
        if (! f) return; fseek (f, 0, SEEK_END); w.resize ((size_t) ftell (f) / 4); fseek (f, 0, SEEK_SET); if (fread (w.data(), 4, w.size(), f) != w.size()) w.clear(); fclose (f); }
    Ort::Session& get (const std::string& n) {
        auto& p = s[n]; if (! p) { Ort::SessionOptions o; int c = (int) std::thread::hardware_concurrency(); o.SetIntraOpNumThreads (std::max (1, std::min (8, c > 4 ? c / 2 : c)));
            o.AddConfigEntry ("session.intra_op.allow_spinning", "0"); o.SetGraphOptimizationLevel (ORT_ENABLE_ALL); p = std::make_unique<Ort::Session> (*env, wide (dir + "/" + n).c_str(), o); }
        return *p; }

    // ---- polyphonic model (Basic Pitch), several passes at different playback speeds
    void polyPass (const std::vector<float>& x, int semis, Grid& g, std::vector<float>& weight, const Progress& pr, float p0, float p1)
    {
        const int WIN = 43844, F = 172, HOP = 256, EDGE = 15; const double speed = std::pow (2.0, semis / 12.0);    // >1 = faster = higher
        auto y = semis == 0 ? x : resample (x, 1.0 / speed); auto& ses = get ("poly.onnx");
        const int hop = WIN - 2 * EDGE * HOP; const int nw = std::max (1, (int) std::ceil ((double) y.size() / hop)); const int B = 4;
        const char* in[] = { "serving_default_input_2:0" }; const char* out[] = { "StatefulPartitionedCall:1", "StatefulPartitionedCall:2" };
        for (int w0 = 0; w0 < nw; w0 += B) {
            int b = std::min (B, nw - w0); std::vector<float> buf ((size_t) (b * WIN), 0.f);
            for (int k = 0; k < b; ++k) for (int i = 0; i < WIN; ++i) { long j = (long) (w0 + k) * hop - EDGE * HOP + i; if (j >= 0 && j < (long) y.size()) buf[(size_t) (k * WIN + i)] = y[(size_t) j]; }
            int64_t sh[] = { b, WIN, 1 }; auto t = Ort::Value::CreateTensor<float> (mem, buf.data(), buf.size(), sh, 3);
            auto r = ses.Run (Ort::RunOptions { nullptr }, in, &t, 1, out, 2); const float* N = r[0].GetTensorData<float>(); const float* O = r[1].GetTensorData<float>();
            for (int k = 0; k < b; ++k) {
                double t0 = ((double) (w0 + k) * hop - EDGE * HOP) / 22050.0 * speed;           // real seconds of window frame 0
                double lo = ((double) (w0 + k) * hop) / 22050.0 * speed, hi = ((double) (w0 + k + 1) * hop) / 22050.0 * speed;
                int g0 = (int) std::ceil (lo / g.hop - 1e-9), g1 = (int) std::ceil (hi / g.hop - 1e-9);
                for (int gi = std::max (0, g0); gi < std::min (g.frames, g1); ++gi) {
                    double q = (gi * g.hop - t0) / speed * 22050.0 / HOP; int j = (int) q; float f = (float) (q - j); if (j < 0 || j + 1 >= F) continue; weight[(size_t) gi] += 1;
                    for (int p = 0; p < 88; ++p) { int s0 = p + semis; if (s0 < 0 || s0 > 87) continue; const float* n0 = N + ((size_t) k * F + (size_t) j) * 88 + s0; const float* o0 = O + ((size_t) k * F + (size_t) j) * 88 + s0;
                        g.note[(size_t) gi * 88 + (size_t) p] += n0[0] + f * (n0[88] - n0[0]); g.onset[(size_t) gi * 88 + (size_t) p] += speed < 0.75 ? std::max (o0[0], o0[88]) : o0[0] + f * (o0[88] - o0[0]); } } }
            if (pr && ! pr (p0 + (p1 - p0) * (float) (w0 + b) / (float) nw, "Listening for notes")) throw std::runtime_error ("cancelled");
        }
    }
    void poly (const std::vector<float>& x22, const std::vector<int>& passes, Grid& g, const Progress& pr, float p0, float p1)
    {
        g.frames = (int) ((double) x22.size() / 256.0) + 1; g.note.assign ((size_t) g.frames * 88, 0); g.onset = g.note; std::vector<float> w ((size_t) g.frames, 0);
        int k = 0; for (int s0 : passes) { float a = p0 + (p1 - p0) * (float) k / (float) passes.size(), b = p0 + (p1 - p0) * (float) (k + 1) / (float) passes.size(); polyPass (x22, s0, g, w, pr, a, b); ++k; }
        for (int p = 0; p < 88; ++p) { int c = 0; for (int s0 : passes) if (p + s0 >= 0 && p + s0 < 88) ++c; float m = 1.f / (float) std::max (1, c); for (int t = 0; t < g.frames; ++t) { g.note[(size_t) t * 88 + (size_t) p] *= m; g.onset[(size_t) t * 88 + (size_t) p] *= m; } }
    }

    // ---- pitch tracker (SwiftF0). slow=true reads the audio at double speed, reaching down to 23 Hz for bass
    void track (const std::vector<float>& x, double rate, bool bass, Analysis& A)
    {
        auto y = resample (x, (bass ? 8000.0 : 16000.0) / rate); A.f0Hop = 256.0 / (bass ? 8000.0 : 16000.0); auto& ses = get ("f0.onnx"); const int H = 256, W = 1875, L = 11, R = 10;
        int n = std::max (1, (int) (y.size() / H)); A.f0.assign ((size_t) n, 0); A.conf.assign ((size_t) n, 0); float fmin = 46.875f, fmax = bass ? 900.f : 2093.75f; const char* in[] = { "audio", "fmin", "fmax" }; const char* out[] = { "pitch", "confidence" };
        for (int a = 0; a < n; a += W) { int e = std::min (a + W, n), l = std::max (0, a - L); long s0 = (long) l * H, s1 = e < n ? std::min ((long) y.size(), (long) (e + R) * H) : (long) y.size(); std::vector<float> b (y.begin() + s0, y.begin() + s1); if ((int) b.size() < H) b.resize ((size_t) H, 0);
            int64_t sh[] = { 1, (int64_t) b.size() }; Ort::Value v[] = { Ort::Value::CreateTensor<float> (mem, b.data(), b.size(), sh, 2), Ort::Value::CreateTensor<float> (mem, &fmin, 1, nullptr, 0), Ort::Value::CreateTensor<float> (mem, &fmax, 1, nullptr, 0) };
            auto r = ses.Run (Ort::RunOptions { nullptr }, in, v, 3, out, 2); const bool dbl = r[0].GetTensorTypeAndShapeInfo().GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_DOUBLE; auto p = [&] (int k) { return dbl ? (float) r[0].GetTensorData<double>()[k] : r[0].GetTensorData<float>()[k]; }; const float* c = r[1].GetTensorData<float>(); int m = (int) r[1].GetTensorTypeAndShapeInfo().GetShape()[1];
            for (int i = a; i < e && i - l < m; ++i) { float pk = 0; for (int q = 0; q < H; ++q) { size_t j = (size_t) i * H + (size_t) q; if (j < y.size()) pk = std::max (pk, std::abs (y[j])); } A.f0[(size_t) i] = p (i - l) * (bass ? 0.5f : 1.f); A.conf[(size_t) i] = pk < 1e-3f ? 0 : c[i - l]; } }
    }

    // ---- piano model (Transkun): transformer + semi-CRF interval decoding
    std::vector<Note> piano (const Audio& a, const Progress& pr)
    {
        const int T = 691, HOP = 1024, WN = 4096, NW = 6, MEL = 229, BINS = 2049, SEG = 705600, STEP = 353280, SYM = 90, PAD = 352800;
        if (front.empty()) floats ("piano_front.bin", front);
        if (front.size() != (size_t) (NW * WN + BINS * MEL)) { front.clear(); throw std::runtime_error ("piano_front.bin is missing"); }
        const float* win = front.data(); const float* mel = front.data() + NW * WN; std::vector<std::pair<int,int>> span ((size_t) MEL); for (int m = 0; m < MEL; ++m) { int lo = BINS, hi = 0; for (int b = 0; b < BINS; ++b) if (mel[b * MEL + m] > 0) { lo = std::min (lo, b); hi = b + 1; } span[(size_t) m] = { lo, hi }; }
        std::vector<std::vector<float>> x; for (size_t c = 0; c < std::min<size_t> (2, a.ch.size()); ++c) { auto y = resample (a.ch[c], 44100.0 / a.rate); std::vector<float> z ((size_t) PAD, 0.f); z.insert (z.end(), y.begin(), y.end()); z.resize (z.size() + (size_t) PAD, 0.f); x.push_back (std::move (z)); }
        const long N = (long) x[0].size(); FFT fft (WN); auto& net = get ("piano_net.onnx"); auto& heads = get ("piano_heads.onnx");
        struct Ev { double s, e; int p, v; bool on, off; }; std::map<int, std::vector<Ev>> by; std::vector<int> startPos ((size_t) SYM, PAD / HOP); auto pitchOf = [] (int i) { return i == 0 ? -64 : i == 1 ? -67 : 21 + i - 2; }; const int nseg = (int) ((N + STEP - 1) / STEP);
        for (int sg = 0; sg < nseg; ++sg) {
            const long i0 = (long) sg * STEP; const double begin = (double) i0 / 44100.0 - 8.0; std::vector<float> feat ((size_t) T * MEL * NW, 0.f);
            // statistics over all framed samples, matching the reference normalisation
            double sum = 0, sq = 0; const double cnt = (double) x.size() * T * WN; auto at = [&] (size_t c, long j) { return j >= i0 && j < i0 + SEG && j < N ? x[c][(size_t) j] : 0.f; };
            for (size_t c = 0; c < x.size(); ++c) for (int t = 0; t < T; ++t) for (int i = 0; i < WN; ++i) { double v = at (c, i0 + (long) t * HOP - WN / 2 + i); sum += v; sq += v * v; }
            const double mean = sum / cnt, sd = std::sqrt (std::max (0.0, (sq - cnt * mean * mean) / (cnt - 1))) + 1e-8;
            auto work = [&] (int ta, int tb) { std::vector<std::complex<float>> b ((size_t) WN); std::vector<float> fr ((size_t) WN), pw ((size_t) BINS * NW);
                for (int t = ta; t < tb; ++t) { std::fill (pw.begin(), pw.end(), 0.f);
                    for (size_t c = 0; c < x.size(); ++c) { for (int i = 0; i < WN; ++i) fr[(size_t) i] = (float) ((at (c, i0 + (long) t * HOP - WN / 2 + i) - mean) / sd);
                        for (int w = 0; w < NW; w += 2) { for (int i = 0; i < WN; ++i) b[(size_t) i] = { fr[(size_t) i] * win[w * WN + i], fr[(size_t) i] * win[(w + 1) * WN + i] }; fft.run (b.data());   // two real FFTs at once
                            for (int k = 0; k < BINS; ++k) { auto p = b[(size_t) k], q = std::conj (b[(size_t) ((WN - k) % WN)]); pw[(size_t) (w * BINS + k)] += 0.25f * std::norm (p + q); pw[(size_t) ((w + 1) * BINS + k)] += 0.25f * std::norm (p - q); } } }
                    const float g = 1.f / (float) (WN * x.size()), le = std::log (1e-5f);
                    for (int m = 0; m < MEL; ++m) for (int w = 0; w < NW; ++w) { float s0 = 0; for (int k = span[(size_t) m].first; k < span[(size_t) m].second; ++k) s0 += pw[(size_t) (w * BINS + k)] * mel[k * MEL + m]; feat[((size_t) t * MEL + (size_t) m) * NW + (size_t) w] = (std::log (s0 * g + 1e-5f) - le) / -le; } } };
            int nt = std::max (1u, std::min (8u, std::thread::hardware_concurrency())); std::vector<std::thread> th; for (int t = 0; t < nt; ++t) th.emplace_back (work, T * t / nt, T * (t + 1) / nt); for (auto& t : th) t.join();

            int64_t sh[] = { 1, T, MEL, NW }; auto in = Ort::Value::CreateTensor<float> (mem, feat.data(), feat.size(), sh, 4); const char* inN[] = { "x" }; const char* outN[] = { "S", "diag", "ctx" };
            auto r = net.Run (Ort::RunOptions { nullptr }, inN, &in, 1, outN, 3); const float* S = r[0].GetTensorData<float>(); const float* D = r[1].GetTensorData<float>(); const float* C = r[2].GetTensorData<float>();
            struct Iv { int sym, a, b; }; std::vector<Iv> iv; std::vector<float> q ((size_t) T); std::vector<int> ptr ((size_t) T); 
            for (int y = 0; y < SYM; ++y) { const float* M = S + (size_t) y * T * T; const float* dg = D + (size_t) y * T; q[T - 1] = std::max (0.f, dg[T - 1]);
                for (int t = T - 2; t >= 0; --t) { float best = q[(size_t) t + 1]; int bi = -1; for (int e = t + 1; e < T; ++e) { float v = q[(size_t) e] + M[(size_t) e * T + (size_t) t]; if (v > best) { best = v; bi = e; } } ptr[(size_t) t] = bi; q[(size_t) t] = best + std::max (0.f, dg[t]); }
                int j = startPos[(size_t) y]; while (j < T - 1) { if (dg[j] > 0) iv.push_back ({ y, j, j }); if (ptr[(size_t) j] < 0) ++j; else { iv.push_back ({ y, j, ptr[(size_t) j] }); j = ptr[(size_t) j]; } } if (dg[T - 1] > 0) iv.push_back ({ y, T - 1, T - 1 }); }
            std::vector<int> lastP ((size_t) SYM, 0);
            if (! iv.empty()) { std::vector<float> h (iv.size() * 768); for (size_t i = 0; i < iv.size(); ++i) { const float* ca = C + ((size_t) iv[i].sym * T + (size_t) iv[i].a) * 256; const float* cb = C + ((size_t) iv[i].sym * T + (size_t) iv[i].b) * 256; for (int k = 0; k < 256; ++k) { h[i * 768 + (size_t) k] = ca[k]; h[i * 768 + 256 + (size_t) k] = cb[k]; h[i * 768 + 512 + (size_t) k] = ca[k] * cb[k]; } }
                int64_t hs[] = { (int64_t) iv.size(), 768 }; auto hi = Ort::Value::CreateTensor<float> (mem, h.data(), h.size(), hs, 2); const char* ho[] = { "vel", "of" }; auto hr = heads.Run (Ort::RunOptions { nullptr }, inN, &hi, 1, ho, 2); const float* V = hr[0].GetTensorData<float>(); const float* O = hr[1].GetTensorData<float>(); const int last = (int) std::lround ((double) SEG / HOP);
                auto cb = [] (float l) { double lam = 1.0 / (1.0 + std::exp (-(double) l)); double m = std::abs (lam - 0.5) < 1e-3 ? 0.5 : lam / (2 * lam - 1) + 1.0 / (2 * std::atanh (1 - 2 * lam)); return std::max (-0.5, std::min (0.5, (m - 0.5) / 0.99)); };
                double lastEnd = 0; int prevSym = -1; for (size_t i = 0; i < iv.size(); ++i) { auto& I = iv[i]; if (I.sym != prevSym) { lastEnd = 0; prevSym = I.sym; } const float* of = O + i * 4; int v = (int) (std::max_element (V + i * 128, V + i * 128 + 128) - (V + i * 128)); double fd = (double) HOP / 44100.0; double st = std::max ((I.a + cb (of[0])) * fd, lastEnd), en = std::max ((I.b + cb (of[1])) * fd, st + 1e-8); lastEnd = en; bool on = I.a > 0 || of[2] > 0, off = I.b < last || of[3] > 0; if (off) lastP[(size_t) I.sym] = I.b;
                    Ev e { std::max (0.0, st + begin), 0, pitchOf (I.sym), v, on, off }; e.e = std::max (en + begin, e.s); auto& L = by[e.p]; if (! L.empty() && e.s < L.back().e) { if (e.on) L.back() = e; else { L.back().off = e.off; L.back().e = std::max (e.e, L.back().e); } continue; } if (e.on) L.push_back (e); } }
            for (int y = 0; y < SYM; ++y) startPos[(size_t) y] = std::max (0, lastP[(size_t) y] - STEP / HOP);
            if (pr && ! pr ((float) (sg + 1) / (float) nseg, "Transcribing piano")) throw std::runtime_error ("cancelled");
        }
        std::vector<Note> out; for (auto& k : by) { if (k.first < 0 || k.second.empty()) continue; k.second.back().off = true; for (auto& e : k.second) if (e.off && e.e > e.s) out.push_back ({ e.s, e.e, e.p, (float) e.v / 127.f }); }
        return out;
    }
};
Engine::Engine (const std::string& m, const std::string& l) : d (new Impl (m, l)) {}
Engine::~Engine() = default;

// ---------------------------------------------------------------- drums: band attacks, no neural model
static void drums (const std::vector<float>& x, double sr, Analysis& A)
{   // 16 log-spaced bands at 5 ms; every attack in any band becomes a hit to classify
    auto y = resample (x, 44100.0 / sr); normalise (y); const int N = 1024, H = 220, Q = 16; FFT f (N); const int T = (int) (y.size() / H) + 1; const double hop = H / 44100.0; std::vector<float> E ((size_t) T * Q, -50.f), w ((size_t) N); std::vector<std::complex<float>> b ((size_t) N); for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2 * PI * i / N); int ed[Q + 1]; for (int q = 0; q <= Q; ++q) ed[q] = std::max (q + 1, (int) std::lround (40 * std::pow (16000.0 / 40, (double) q / Q) * N / 44100));
    std::vector<float> top ((size_t) Q, -50.f); for (int t = 0; t < T; ++t) { for (int i = 0; i < N; ++i) { long j = (long) t * H + i - N / 4; b[(size_t) i] = (j >= 0 && j < (long) y.size() ? y[(size_t) j] : 0.f) * w[(size_t) i]; } f.run (b.data()); for (int q = 0; q < Q; ++q) { double s = 0; for (int k = ed[q]; k < std::max (ed[q] + 1, ed[q + 1]); ++k) s += std::norm (b[(size_t) k]); E[(size_t) t * Q + (size_t) q] = (float) (10 * std::log10 (s + 1e-3)); top[(size_t) q] = std::max (top[(size_t) q], E[(size_t) t * Q + (size_t) q]); } }
    std::vector<float> d ((size_t) T, 0.f); for (int t = 3; t < T; ++t) for (int q = 0; q < Q; ++q) { float e = E[(size_t) t * Q + (size_t) q]; if (e > top[(size_t) q] - 45) d[(size_t) t] += std::max (0.f, std::min (30.f, e - std::min (E[(size_t) (t - 3) * Q + (size_t) q], E[(size_t) (t - 2) * Q + (size_t) q]))) / Q; }
    A.hits.clear(); int last = -99; for (int t = 3; t < T - 1; ++t) { bool m = d[(size_t) t] > 1.6f; for (int k = -5; k <= 5 && m; ++k) if (t + k >= 0 && t + k < T && (d[(size_t) (t + k)] > d[(size_t) t] || (k < 0 && d[(size_t) (t + k)] == d[(size_t) t]))) m = false; if (! m || t - last < 7) continue; last = t; Analysis::Hit h; h.t = std::max (0.0, (t - 1) * hop + 0.0075); int k = 0; for (int o : { -4, 1, 5, 12, 22 }) for (int q = 0; q < Q; ++q) { int u = std::max (0, std::min (T - 1, t + o)); h.f[k++] = std::max (-2.f, (E[(size_t) u * Q + (size_t) q] - top[(size_t) q]) / 20); } h.lv = -60; for (int q = 0; q < Q; ++q) h.lv = std::max (h.lv, E[(size_t) std::min (T - 1, t + 2) * Q + (size_t) q] - top[(size_t) q]); A.hits.push_back (h); }
}

// ---------------------------------------------------------------- tuned per-mode settings
struct Tune { float on, fr; float shiftMs; std::vector<int> passes; int tol; };
static Tune tuneFor (Mode m) {
    switch (m) { case Mode::Bass: return { .50f, .30f, 0, { 0, 5, 12 }, 11 }; default: return { .50f, .30f, 0, { 0, -5, 4 }, 11 }; } }

std::shared_ptr<Analysis> Engine::analyse (const Audio& a, Mode m, Progress pr, const Params& P)
{
    auto A = std::make_shared<Analysis>(); A->mode = m; A->seconds = a.seconds(); if (a.ch.empty() || a.ch[0].size() < 2048) return A;
    if (pr && ! pr (0.02f, "Preparing audio")) throw std::runtime_error ("cancelled");
    if (m == Mode::Piano) { A->fixed = d->piano (a, pr); return A; }
    auto x = mono (a); if (m == Mode::Drums) { drums (x, a.rate, *A); scoreDrums (*A); if (pr) pr (1.f, "Done"); return A; }
    normalise (x); auto x22 = resample (x, 22050.0 / a.rate); attackCurve (x22, *A); spectrum (x22, *A);
    auto passes = tuneFor (m).passes; if (P.passes == 1) passes = { 0 }; else if (P.passes == 3) passes = { 0, -5, 4 }; else if (P.passes == 2) passes = { 0, -12 }; else if (P.passes == 4) passes = { 0, -7, -12 }; else if (P.passes == 5) passes = { 0, -3, 3, -7, 7 }; else if (P.passes == 6) passes = { -12 };
    if (m == Mode::Bass) for (int& s : passes) s = std::max (0, s);
    d->track (x, a.rate, m == Mode::Bass, *A); if (pr && ! pr (.15f, "Tracking pitch")) throw std::runtime_error ("cancelled");
    d->poly (x22, passes, A->poly, pr, .15f, .97f); if (! P.raw) score (*A); if (pr) pr (1.f, "Done");
    return A;
}

static std::vector<Note> decodePoly (const Analysis& A, const Params& P, float on, float fr, int tol)
{
    const Grid& g = A.poly; const int T = g.frames; std::vector<Note> out; if (T < 4) return out; const int minLen = std::max (1, (int) std::lround (P.minNoteMs / 1000.0 / g.hop)); std::vector<float> O (g.onset), E (g.note);
    int lo = std::max (0, P.lowNote - 21), hi = std::min (87, P.highNote - 21); for (int t = 0; t < T; ++t) for (int p = 0; p < 88; ++p) if (p < lo || p > hi) O[(size_t) t * 88 + (size_t) p] = E[(size_t) t * 88 + (size_t) p] = 0; const std::vector<float> F (E);
    float mo = 0, md = 0; std::vector<float> df (F.size(), 0.f); for (float v : O) mo = std::max (mo, v); for (int t = 2; t < T; ++t) for (int p = 0; p < 88; ++p) { size_t i = (size_t) t * 88 + (size_t) p; float v = std::max (0.f, std::min (F[i] - F[i - 88], F[i] - F[i - 176])); df[i] = v; md = std::max (md, v); }
    if (md > 0) for (size_t i = 0; i < O.size(); ++i) O[i] = std::max (O[i], mo * df[i] / md);
    auto z = [&] (int t, int p) { E[(size_t) t * 88 + (size_t) p] = 0; if (p < 87) E[(size_t) t * 88 + (size_t) p + 1] = 0; if (p > 0) E[(size_t) t * 88 + (size_t) p - 1] = 0; }; auto mean = [&] (int a, int b, int p) { double s = 0; for (int t = a; t < b; ++t) s += F[(size_t) t * 88 + (size_t) p]; return (float) (s / std::max (1, b - a)); };
    for (int t = T - 2; t >= 1; --t) for (int p = 87; p >= 0; --p) { size_t i0 = (size_t) t * 88 + (size_t) p; float v = O[i0]; if (v < on || v <= O[i0 - 88] || v <= O[i0 + 88]) continue; int i = t + 1, k = 0; while (i < T - 1 && k < tol) { if (E[(size_t) i * 88 + (size_t) p] < fr) ++k; else k = 0; ++i; } i -= k; if (i - t <= minLen) continue; for (int q = t; q < i; ++q) z (q, p);
        double st = t; float a = O[i0 - 88], c = O[i0 + 88], den = a - 2 * v + c; if (den < -1e-6f) st += 0.5 * (a - c) / den; out.push_back ({ st * g.hop, i * g.hop, p + 21, mean (t, i, p) }); }
    std::vector<int> idx; for (size_t i = 0; i < E.size(); ++i) if (E[i] > fr) idx.push_back ((int) i); std::sort (idx.begin(), idx.end(), [&] (int a, int b) { return F[(size_t) a] > F[(size_t) b]; });
    for (int ix : idx) { if (E[(size_t) ix] <= fr) continue; int m = ix / 88, p = ix % 88; E[(size_t) ix] = 0; int i = m + 1, k = 0; while (i < T - 1 && k < tol) { if (E[(size_t) i * 88 + (size_t) p] < fr) ++k; else k = 0; z (i, p); ++i; } int e = i - 1 - k; i = m - 1; k = 0; while (i > 0 && k < tol) { if (E[(size_t) i * 88 + (size_t) p] < fr) ++k; else k = 0; z (i, p); --i; } int s = i + 1 + k; if (e - s <= minLen) continue; out.push_back ({ s * g.hop, e * g.hop, p + 21, mean (s, e, p) }); }
    // overtone filter: a quieter note on a harmonic of a note that starts with it is probably not a played note
    if (P.overtone > 0) { std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start < b.start; }); std::vector<char> kill (out.size(), 0); const float r = 0.45f + 0.5f * P.overtone; for (size_t i = 0; i < out.size(); ++i) for (size_t j = i; j-- > 0 && out[i].start - out[j].start < 6.0;) { (void) r; if (out[i].start - out[j].start > 0.04 && out[j].end < out[i].start + 0.02) continue; int dp = out[i].pitch - out[j].pitch; (void) dp; }
        for (size_t i = 0; i < out.size(); ++i) for (size_t j = 0; j < out.size(); ++j) { if (i == j) continue; if (out[j].start > out[i].start + 0.04) break; int dp = out[i].pitch - out[j].pitch; if (dp != 12 && dp != 19 && dp != 24 && dp != 28 && dp != 31) continue; if (out[j].end < out[i].start + 0.6 * std::min (0.15, out[i].end - out[i].start)) continue; bool together = std::abs (out[i].start - out[j].start) < 0.04; float lim = (together ? 1.0f : 0.8f) * (0.4f + 0.55f * P.overtone) * (dp == 12 ? 0.9f : 1.f); if (out[i].vel < lim * out[j].vel) { kill[i] = 1; break; } }
        std::vector<Note> k; for (size_t i = 0; i < out.size(); ++i) if (! kill[i]) k.push_back (out[i]); out.swap (k); }
    return out;
}

static std::vector<Note> decodeMono (const Analysis& A, const Params& P, float on, float fr)
{   // Viterbi over pitch states on the f0 track + note posterior from the polyphonic model, then split on attacks
    const int NP = 88; const double hop = 0.008; const int T = (int) (A.seconds / hop); std::vector<Note> out; if (T < 4 || A.f0.empty()) return out; const bool vocal = A.mode == Mode::Vocal, bass = A.mode == Mode::Bass; const Grid& g = A.poly;
    const float voiced = 0.75f - 0.5f * P.sensitivity; const float wf = 1.0f, wp = vocal ? 0.5f : 1.0f, change = vocal ? 7.f : bass ? 4.f : 4.f; std::vector<float> D ((size_t) NP + 1, 0.f), Dn (D); std::vector<unsigned char> bt ((size_t) T * (NP + 1));
    std::vector<float> em ((size_t) NP + 1);
    for (int t = 0; t < T; ++t) { double tm = t * hop; double fi = tm / A.f0Hop; int i = std::min ((int) A.f0.size() - 1, (int) std::lround (fi)); float c = A.conf[(size_t) i], m = A.f0[(size_t) i] > 0 ? 69 + 12 * std::log2 (A.f0[(size_t) i] / 440.f) : 0; int gi = std::min (g.frames - 1, (int) std::lround (tm / g.hop)); 
        em[NP] = wf * voiced + wp * (fr + 0.5f * (voiced - 0.5f));
        for (int p = 0; p < NP; ++p) { float dm = m - (float) (p + 21); float e = 0; if (A.f0[(size_t) i] > 0) e += wf * c * std::exp (-0.5f * dm * dm / (vocal ? 0.45f : 0.3f)); if (gi >= 0) e += wp * g.n (gi, p); if (p + 21 < P.lowNote || p + 21 > P.highNote) e = -5; em[(size_t) p] = e; }
        float best = -1e9f; int bi = 0; for (int p = 0; p <= NP; ++p) if (D[(size_t) p] > best) { best = D[(size_t) p]; bi = p; }
        for (int p = 0; p <= NP; ++p) { float stay = D[(size_t) p], mv = best - (p == NP ? 0.5f : change) * 1.0f; if (stay >= mv) { Dn[(size_t) p] = stay + em[(size_t) p]; bt[(size_t) t * (NP + 1) + (size_t) p] = (unsigned char) p; } else { Dn[(size_t) p] = mv + em[(size_t) p]; bt[(size_t) t * (NP + 1) + (size_t) p] = (unsigned char) bi; } } D.swap (Dn); }
    int s = (int) (std::max_element (D.begin(), D.end()) - D.begin()); std::vector<int> path ((size_t) T); for (int t = T - 1; t >= 0; --t) { path[(size_t) t] = s; s = bt[(size_t) t * (NP + 1) + (size_t) s]; }
    // attacks
    std::vector<double> att; { std::vector<float> f (A.flux); std::vector<float> v (f); size_t k = (size_t) (v.size() * 0.98); std::nth_element (v.begin(), v.begin() + (long) k, v.end()); float ref = std::max (1e-4f, v[k]); int W = 8; for (int i = W; i < (int) f.size() - W; ++i) { bool m = true; for (int q = -6; q <= 6 && m; ++q) if (f[(size_t) (i + q)] > f[(size_t) i]) m = false; if (! m) continue; float fx = f[(size_t) i] / ref; double tm = i * A.fluxHop; int gi = (int) (tm / g.hop); float o = 0; for (int q = -3; q <= 3; ++q) if (gi + q >= 0 && gi + q < g.frames) for (int p = 0; p < NP; ++p) o = std::max (o, g.o (gi + q, p)); int pt = std::min (T - 1, (int) ((tm + 0.03) / hop)); float op = 0; int cp = path[(size_t) pt]; if (cp < NP) for (int q = -3; q <= 3; ++q) if (gi + q >= 0 && gi + q < g.frames) for (int oc = -12; oc <= 24; oc += 12) if (cp + oc >= 0 && cp + oc < NP) op = std::max (op, g.o (gi + q, cp + oc)); (void) o; float sc = 0.45f * std::min (1.5f, fx) + op; if (sc >= on + 0.25f && (fx > 0.25f || op > 0.6f)) att.push_back (tm); } }
    for (int t = 0; t < T;) { int p = path[(size_t) t]; int e = t; while (e < T && path[(size_t) e] == p) ++e; if (p < NP) { double a = t * hop, b = e * hop; std::vector<double> cut { a }; for (double x : att) { if (x > a - 0.05 && x < a + 0.045 && cut.size() == 1) { cut[0] = std::max (out.empty() ? 0.0 : out.back().end - 0.03, x); continue; } if (x >= a + 0.045 && x < b - 0.03 && x - cut.back() > std::max (0.045, P.minNoteMs / 1000.0)) cut.push_back (x); } cut.push_back (b);
            for (size_t i = 0; i + 1 < cut.size(); ++i) { double x = cut[i], y = cut[i + 1]; if (y - x < P.minNoteMs / 1000.0) continue; float lv = -90; for (int q = (int) (x / A.fluxHop); q < (int) (std::min (y, x + 0.12) / A.fluxHop) && q < (int) A.level.size(); ++q) lv = std::max (lv, A.level[(size_t) q]); if (! out.empty() && out.back().end > x) out.back().end = x; out.push_back ({ x, y, p + 21, std::max (0.1f, std::min (1.f, 1.f + (lv + 8.f) / 45.f)) }); } } t = e; }
    return out;
}

static void candidates (Analysis& A)
{
    Params q; q.minNoteMs = 24; q.overtone = 0; const bool m1 = A.mode == Mode::Bass || A.mode == Mode::Lead || A.mode == Mode::Vocal; auto a = decodePoly (A, q, .22f, .18f, 6); auto b = decodePoly (A, q, .5f, .3f, 11); a.insert (a.end(), b.begin(), b.end());
    if (m1) { q.sensitivity = .7f; auto c = decodeMono (A, q, .1f, .3f); a.insert (a.end(), c.begin(), c.end()); q.sensitivity = .4f; c = decodeMono (A, q, .6f, .3f); a.insert (a.end(), c.begin(), c.end()); }
    std::stable_sort (a.begin(), a.end(), [] (const Note& x, const Note& y) { return x.start < y.start; }); double last[128]; std::fill (last, last + 128, -9.0); std::vector<Note> u; for (auto& n : a) { if (n.start - last[n.pitch] < 0.022) continue; last[n.pitch] = n.start; u.push_back (n); }
    const Grid& g = A.poly; const int T = g.frames; auto N = [&] (int t, int p) { return t >= 0 && t < T && p >= 21 && p < 109 ? g.n (t, p - 21) : 0.f; }; auto O = [&] (int t, int p) { return t >= 0 && t < T && p >= 21 && p < 109 ? g.o (t, p - 21) : 0.f; };
    auto mx = [&] (auto&& fn, int x, int y, int p) { float m = 0; for (int t = x; t <= y; ++t) m = std::max (m, fn (t, p)); return m; }; auto av = [&] (int x, int y, int p) { float m = 0; for (int t = x; t <= y; ++t) m += N (t, p); return m / (float) std::max (1, y - x + 1); };
    float ref = 1e-4f; { auto v = A.flux; if (! v.empty()) { size_t k = (size_t) ((double) v.size() * .98); std::nth_element (v.begin(), v.begin() + (long) k, v.end()); ref = std::max (ref, v[k]); } } float lv0 = -90; for (float v : A.level) lv0 = std::max (lv0, v);
    std::vector<float> fm ((size_t) A.specFrames, -100.f), cnt ((size_t) T, 0), omax ((size_t) T, 0); for (int t = 0; t < A.specFrames; ++t) for (int k = 2; k < 513; ++k) fm[(size_t) t] = std::max (fm[(size_t) t], A.spec[(size_t) t * 513 + (size_t) k]); float fmx = -100; for (float v : fm) fmx = std::max (fmx, v); for (int t = 0; t < T; ++t) for (int p = 21; p < 109; ++p) { float o = O (t, p); omax[(size_t) t] = std::max (omax[(size_t) t], o); if (o > .3f && o >= O (t - 1, p) && o > O (t + 1, p)) cnt[(size_t) t] += 1; }
    auto SP = [&] (int t, double hz) { double k = hz * 2048 / 22050; int i = (int) std::lround (k); if (i < 1 || i > 511 || t < 0 || t >= A.specFrames) return -100.f; const float* s = &A.spec[(size_t) t * 513]; return std::max (s[i], std::max (s[i - 1], s[i + 1])); }; auto LV = [&] (double t) { int i = (int) std::lround (t / A.fluxHop); return i >= 0 && i < (int) A.level.size() ? A.level[(size_t) i] : -100.f; };
    double pe[128], ps[128]; std::fill (pe, pe + 128, -9.0); std::fill (ps, ps + 128, -9.0); A.cands.clear();
    for (auto& n : u) { Analysis::Cand c; c.n = n; std::fill (c.f, c.f + 64, 0.f); int k = 0; auto put = [&] (float v) { c.f[k++] = v; }; const int p = n.pitch, t = (int) std::lround (n.start / g.hop), e = std::max (t + 2, (int) std::lround (n.end / g.hop)), h = std::min (e, t + 8); const double hz = 440 * std::pow (2.0, (p - 69) / 12.0);
        put (mx (O, t - 3, t + 3, p)); put (mx (O, t - 3, t + 3, p + 12)); put (mx (O, t - 3, t + 3, p - 12)); put (av (t, h, p)); float mxn = mx (N, t, e, p); put (mxn); put (av (t - 6, t - 2, p)); float dip = 1; for (int q2 = t - 6; q2 <= t + 1; ++q2) dip = std::min (dip, N (q2, p)); put (dip); put ((float) std::log (std::max (.02, n.end - n.start))); put (N (t + 2, p) - N (t - 2, p));
        for (int d : { -12, -19, -24, -28, 12, 19, 7, -7, 1, -1 }) put (av (t, h, p + d));                                                                                  // 9-18
        auto FX = [&] (double a0, double b0) { float m = 0; for (int i = std::max (0, (int) (a0 / A.fluxHop)); i <= (int) (b0 / A.fluxHop) && i < (int) A.flux.size(); ++i) m = std::max (m, A.flux[(size_t) i]); return m / ref; }; put (std::min (2.f, FX (n.start - .03, n.start + .035))); put (std::min (2.f, FX (n.start - .11, n.start - .04))); put (std::min (2.f, FX (n.start + .045, n.start + .11)));
        float cn = 0, om = 0; for (int q2 = t - 2; q2 <= t + 2; ++q2) if (q2 >= 0 && q2 < T) { cn += cnt[(size_t) q2]; om = std::max (om, omax[(size_t) q2]); } put (std::min (8.f, cn) / 4); put (om);
        put ((LV (n.start + .03) - LV (n.start - .03)) / 20); put ((LV (n.start + .08) - lv0) / 40); put ((LV (n.start + .06) - LV (n.start - .012)) / 20);                                                                                               // 24-26
        const int ts = std::min (A.specFrames - 1, t + 4); float ff = ts >= 0 ? fm[(size_t) ts] : 0; for (int q2 = 1; q2 <= 5; ++q2) put (std::max (-2.f, (SP (ts, hz * q2) - ff) / 40)); for (int q2 = 1; q2 <= 3; ++q2) put (std::max (-1.5f, std::min (1.5f, (SP (t + 3, hz * q2) - SP (t - 4, hz * q2)) / 20))); put (std::max (-2.f, (SP (ts, hz * .5) - ff) / 40)); put (std::max (-2.f, (SP (ts, hz * 1.5) - ff) / 40)); put (std::max (-2.f, (ff - fmx) / 40));   // 27-37
        auto F0 = [&] (double a0, double b0, float d) { float s = 0; int c2 = 0; for (int i = std::max (0, (int) std::ceil (a0 / A.f0Hop)); i <= (int) (b0 / A.f0Hop) && i < (int) A.f0.size(); ++i) { ++c2; if (A.f0[(size_t) i] > 0 && std::abs (69 + 12 * std::log2 (A.f0[(size_t) i] / 440.f) - (float) p - d) < .6f) s += A.conf[(size_t) i]; } return c2 ? s / (float) c2 : 0.f; };
        double ie = std::max (n.end, n.start + A.f0Hop * 1.5); put (F0 (n.start + .01, std::min (ie, n.start + .13), 0)); put (F0 (n.start, ie, 0)); put (F0 (n.start, ie, 12)); put (F0 (n.start, ie, -12)); put (F0 (n.start - .1, n.start - .02, 0)); float cd = 1; for (int i = std::max (0, (int) ((n.start - .05) / A.f0Hop)); i <= (int) ((n.start + .03) / A.f0Hop) && i < (int) A.conf.size(); ++i) cd = std::min (cd, A.conf[(size_t) i]); put (cd);                                     // 38-43
        put ((float) (p - 60) / 24); put ((float) std::min (.3, n.start - pe[p]) * 3); put ((float) std::min (1.0, n.start - ps[p]));                                                                                                                    // 44-46
        int t5 = e; for (int q2 = t; q2 < e; ++q2) if (N (q2, p) > .5f * mxn) t5 = q2; put ((float) ((e - t5) * g.hop) * 4); int l3 = e; for (int q2 = t; q2 < e + 10 && q2 < T; ++q2) if (N (q2, p) > .25f * mxn) l3 = q2; put ((float) ((l3 - e) * g.hop) * 4); put (N (e, p)); put ((LV (n.end) - LV (n.start + .05)) / 30); put ((LV (n.end + .05) - LV (n.end - .05)) / 20); put (std::min (2.f, FX (n.end - .04, n.end + .04)));       // 47-52
        for (int m : { 0, 1, 2, 4, 5, 6, 7, 8 }) put ((int) A.mode == m ? 1.f : 0.f); pe[p] = std::max (pe[p], n.end); ps[p] = n.start; A.cands.push_back (c); }                                                                                        // 53-60
}
static void dense (const float*& q, const float* in, int ni, float* out, int no, bool act) { const float* W = q; q += ni * no; const float* B = q; q += no; for (int r = 0; r < no; ++r) { float s = B[r]; for (int i = 0; i < ni; ++i) s += W[r * ni + i] * in[i]; out[r] = act ? (s > 0 ? s : 0.01f * s) : s; } }
void Engine::scoreDrums (Analysis& A)
{
    auto& w = d->drumNet; if (w.empty()) d->floats ("drums.bin", w); if (w.empty()) return; const int I = 80; const size_t per = 2 * 80 + 64 * 80 + 64 + 32 * 64 + 32 + 5 * 32 + 5; const int K = (int) w[0]; if (w.size() != 1 + per * (size_t) K) throw std::runtime_error ("drums.bin does not match this version");
    for (auto& h : A.hits) { std::fill (h.p, h.p + 5, 0.f); for (int k = 0; k < K; ++k) { const float* q = &w[1 + per * (size_t) k]; const float* mu = q; q += I; const float* sd = q; q += I; float x[80], a[64], b[32], z[5]; for (int i = 0; i < I; ++i) x[i] = std::max (-6.f, std::min (6.f, (h.f[i] - mu[i]) / sd[i])); dense (q, x, I, a, 64, true); dense (q, a, 64, b, 32, true); dense (q, b, 32, z, 5, false); for (int i = 0; i < 5; ++i) h.p[i] += z[i] / (float) K; } }
}
void Engine::score (Analysis& A)
{
    candidates (A); auto& w = d->net; if (w.empty()) d->floats ("checker.bin", w);
    // layout: ensemble count, then per net: mean[61], std[61], W1[96x61], b1, W2[48x96], b2, W3[3x48], b3
    const int I = 61, H1 = 96, H2 = 48; const size_t per = (size_t) (2 * I + H1 * I + H1 + H2 * H1 + H2 + 3 * H2 + 3); if (w.empty()) return; const int K = (int) w[0]; if (w.size() != 1 + per * (size_t) K) throw std::runtime_error ("checker.bin does not match this version");
    for (auto& c : A.cands) { float o[3] = {}; for (int k = 0; k < K; ++k) { const float* q = &w[1 + per * (size_t) k]; const float* mu = q; q += I; const float* sd = q; q += I; float x[61], a[96], b[48]; for (int i = 0; i < I; ++i) x[i] = std::max (-6.f, std::min (6.f, (c.f[i] - mu[i]) / sd[i]));
            auto lay = [&] (const float* in, int ni, float* out, int no, bool act) { const float* W = q; q += ni * no; const float* B = q; q += no; for (int r = 0; r < no; ++r) { float s = B[r]; for (int i = 0; i < ni; ++i) s += W[r * ni + i] * in[i]; out[r] = act ? (s > 0 ? s : 0.01f * s) : s; } }; float z[3]; lay (x, I, a, H1, true); lay (a, H1, b, H2, true); lay (b, H2, z, 3, false); for (int i = 0; i < 3; ++i) o[i] += z[i] / (float) K; }
        c.logit = o[0]; c.ds = std::max (-.1f, std::min (.1f, o[1] * .05f)); c.de = std::max (-.4f, std::min (.4f, o[2] * .1f)); }
}
static std::vector<Note> decodeChecked (const Analysis& A, const Params& P)
{
    const float thr = (0.45f - P.sensitivity) * 6.f; const bool m1 = A.mode == Mode::Bass || A.mode == Mode::Lead || A.mode == Mode::Vocal; struct R { Note n; float l, de; }; std::vector<R> v; int last[128]; std::fill (last, last + 128, -1);
    // every clearly audible attack should be explained by a note: where none passed, let the best candidates there through
    std::vector<float> lift (A.cands.size(), 0.f); if (P.everyHit && ! m1 && A.mode != Mode::Strings && ! A.flux.empty()) { const float RF = .3f, RL = A.mode == Mode::Synth ? 4.f : 3.f, RB = 1.f; auto s = A.flux; size_t k = (size_t) ((double) s.size() * .98); std::nth_element (s.begin(), s.begin() + (long) k, s.end()); const float ref = std::max (1e-4f, s[k]); size_t c0 = 0; const auto& F = A.flux;
        for (int i = 10; i + 10 < (int) F.size(); ++i) { if (F[(size_t) i] < RF * ref) continue; bool pk = true; float lo = F[(size_t) i]; for (int q = -7; q <= 7 && pk; ++q) { if (F[(size_t) (i + q)] > F[(size_t) i]) pk = false; } if (! pk) continue; for (int q = 3; q <= 10; ++q) lo = std::min (lo, F[(size_t) (i - q)]); if (lo > .5f * F[(size_t) i]) continue; const double t = i * A.fluxHop; while (c0 < A.cands.size() && A.cands[c0].n.start < t - .05) ++c0; float best = -99; for (size_t q = c0; q < A.cands.size() && A.cands[q].n.start < t + .05; ++q) best = std::max (best, A.cands[q].logit); if (best >= thr || best < thr - RL) continue; for (size_t q = c0; q < A.cands.size() && A.cands[q].n.start < t + .05; ++q) if (A.cands[q].logit > best - RB) lift[q] = 20.f; } }
    size_t ci = 0;
    for (const auto& c1 : A.cands) { Analysis::Cand c = c1; const float up = lift[ci++]; if (up > 0) c.logit = std::max (c.logit, thr + .01f); if (c.n.pitch < P.lowNote || c.n.pitch > P.highNote) continue; int& l = last[c.n.pitch]; if (c.logit < thr) { if (l >= 0 && c.n.start - v[(size_t) l].n.end < .035 && c.n.end > v[(size_t) l].n.end && c.logit < thr - .5f) { v[(size_t) l].n.end = c.n.end; v[(size_t) l].de = c.de; } continue; }
        R r { c.n, c.logit, c.de }; r.n.start = std::max (0.0, r.n.start + c.ds); if (l >= 0 && r.n.start - v[(size_t) l].n.start < .045) { if (r.l > v[(size_t) l].l) { double e = std::max (v[(size_t) l].n.end, r.n.end); v[(size_t) l] = r; v[(size_t) l].n.end = e; } continue; } if (l >= 0 && v[(size_t) l].n.end > r.n.start) { v[(size_t) l].n.end = r.n.start; v[(size_t) l].de = 0; } l = (int) v.size(); v.push_back (r); }
    std::vector<Note> n; for (auto& r : v) { r.n.end = std::max (r.n.start + .02, r.n.end + r.de); if ((r.n.end - r.n.start) * 1000 >= P.minNoteMs) n.push_back (r.n); else if ((r.n.end - r.n.start) * 1000 >= P.minNoteMs * .5) { r.n.end = r.n.start + P.minNoteMs / 1000.0; n.push_back (r.n); } }
    if (m1) { std::vector<R> w; for (auto& r : v) if ((r.n.end - r.n.start) * 1000 >= P.minNoteMs * .5) w.push_back (r); std::sort (w.begin(), w.end(), [] (const R& a, const R& b) { return a.n.start < b.n.start; }); std::vector<R> o; for (auto& r : w) { if (! o.empty()) { auto& q = o.back(); if (r.n.start - q.n.start < .045) { if (r.l > q.l) q = r; continue; } if (r.n.start < q.n.end) q.n.end = r.n.start; } o.push_back (r); } n.clear(); for (auto& r : o) n.push_back (r.n); }
    for (auto& k : n) { float lv = -90; for (int q = (int) (k.start / A.fluxHop); q < (int) (std::min (k.end, k.start + .12) / A.fluxHop) && q < (int) A.level.size(); ++q) lv = std::max (lv, A.level[(size_t) q]); if (m1) k.vel = std::max (.1f, std::min (1.f, 1.f + (lv + 8.f) / 45.f)); }
    if (! m1 && ! n.empty()) { std::vector<float> q; for (auto& k : n) q.push_back (k.vel); size_t i = (size_t) (.95 * (double) (q.size() - 1)); std::nth_element (q.begin(), q.begin() + (long) i, q.end()); float top = std::max (.2f, q[i]); for (auto& k : n) k.vel = std::max (.15f, std::min (1.f, .9f * k.vel / top)); }
    return n;
}

std::vector<Note> Engine::decode (const Analysis& A, const Params& P)
{
    std::vector<Note> n; Tune u = tuneFor (A.mode); float bias = 0.5f - P.sensitivity; float on = P.onsetThr >= 0 ? P.onsetThr : std::max (.05f, u.on + bias * (bias > 0 ? 0.8f : 0.7f)), fr = P.frameThr >= 0 ? P.frameThr : std::max (.04f, u.fr + bias * (bias > 0 ? 0.6f : 0.4f)); double sh = (P.shift > -900 ? P.shift : u.shiftMs) / 1000.0;
    if (A.mode == Mode::Piano || A.mode == Mode::Drums) { n = A.fixed; if (A.mode == Mode::Drums) { static const int gm[] = { 36, 38, 39, 42, 46 }; const float th = (0.5f - P.sensitivity) * 6.f; for (auto& h : A.hits) { bool on2[5]; for (int k = 0; k < 5; ++k) on2[k] = h.p[k] > th; if (on2[3] && on2[4]) on2[h.p[3] > h.p[4] ? 4 : 3] = false; if (on2[1] && on2[2]) on2[h.p[1] > h.p[2] ? 2 : 1] = false; for (int k = 0; k < 5; ++k) if (on2[k]) n.push_back ({ h.t, h.t + .08, gm[k], std::max (.15f, std::min (1.f, .95f + h.lv / 40.f)) }); } } float cut = (0.5f - P.sensitivity) * 1.2f; if (cut > 0 && A.mode == Mode::Piano) n.erase (std::remove_if (n.begin(), n.end(), [&] (const Note& k) { return k.vel < cut; }), n.end()); n.erase (std::remove_if (n.begin(), n.end(), [&] (const Note& k) { return k.pitch < P.lowNote || k.pitch > P.highNote || (A.mode == Mode::Piano && (k.end - k.start) * 1000 < P.minNoteMs * 0.5); }), n.end()); }
    else if (! P.raw && ! A.cands.empty()) n = decodeChecked (A, P);
    else if (A.mode == Mode::Bass || A.mode == Mode::Lead || A.mode == Mode::Vocal) n = decodeMono (A, P, on, fr);
    else { n = decodePoly (A, P, on, fr, P.energyTol >= 0 ? P.energyTol : u.tol); if (! n.empty()) { std::vector<float> v; for (auto& k : n) v.push_back (k.vel); size_t q = (size_t) (0.95 * (double) (v.size() - 1)); std::nth_element (v.begin(), v.begin() + (long) q, v.end()); float top = std::max (.2f, v[q]); for (auto& k : n) k.vel = std::max (0.15f, std::min (1.f, 0.9f * k.vel / top)); } }
    for (auto& k : n) { k.start = std::max (0.0, k.start + sh); k.end = std::min (A.seconds, std::max (k.start + 0.01, k.start + (k.end + sh - k.start) * P.lengthScale)); }
    std::sort (n.begin(), n.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    int last[128]; std::fill (last, last + 128, -1); for (int i = 0; i < (int) n.size(); ++i) { int& l = last[n[(size_t) i].pitch]; if (l >= 0 && n[(size_t) l].end > n[(size_t) i].start) n[(size_t) l].end = n[(size_t) i].start; l = i; }
    n.erase (std::remove_if (n.begin(), n.end(), [] (const Note& k) { return k.end - k.start < 0.008; }), n.end()); return n;
}

// ---------------------------------------------------------------- musical tools + MIDI
const char* const scaleNames[] = { "Off", "Major", "Minor", "Harmonic minor", "Dorian", "Phrygian", "Mixolydian", "Minor pentatonic", "Major pentatonic" };
int numScales() { return 9; }
unsigned scaleMask (int i) { static const int s[9][8] = { { -1 }, { 0,2,4,5,7,9,11,-1 }, { 0,2,3,5,7,8,10,-1 }, { 0,2,3,5,7,8,11,-1 }, { 0,2,3,5,7,9,10,-1 }, { 0,1,3,5,7,8,10,-1 }, { 0,2,4,5,7,9,10,-1 }, { 0,3,5,7,10,-1 }, { 0,2,4,7,9,-1 } }; if (i <= 0 || i >= 9) return 0xfff; unsigned m = 0; for (int k = 0; s[i][k] >= 0; ++k) m |= 1u << s[i][k]; return m; }
void detectKey (const std::vector<Note>& n, int& root, int& sc) { double h[12] = {}; for (auto& k : n) h[k.pitch % 12] += std::min (1.0, k.end - k.start) * k.vel; static const double P[2][12] = { { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 }, { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 } }; double best = -9; root = 0; sc = 1; double mh = 0; for (double v : h) mh += v / 12; for (int m = 0; m < 2; ++m) { double mp = 0; for (double v : P[m]) mp += v / 12; for (int r = 0; r < 12; ++r) { double a = 0, b = 0, c = 0; for (int i = 0; i < 12; ++i) { double x = h[(i + r) % 12] - mh, y = P[m][i] - mp; a += x * y; b += x * x; c += y * y; } double v = a / std::sqrt (b * c + 1e-12); if (v > best) { best = v; root = r; sc = m + 1; } } } }
std::vector<Note> applyMusical (std::vector<Note> n, const Clean& c)
{
    const double spb = 60.0 / c.bpm;
    for (auto& k : n) {
        if (c.scaleMask != 0xfff) for (int d = 0; d < 7; ++d) { auto in = [&] (int p) { return c.scaleMask >> ((p - c.root + 120) % 12) & 1; }; if (in (k.pitch - d)) { k.pitch -= d; break; } if (in (k.pitch + d)) { k.pitch += d; break; } }
        if (c.gridDiv > 0 && c.quantise > 0) { double st = k.start / spb * c.gridDiv, q = std::round (st); double tgt = q + (((long) q & 1) ? c.swing * 0.5 : 0.0); double ns = std::max (0.0, st + (tgt - st) * c.quantise) * spb / c.gridDiv, len = k.end - k.start; k.start = ns; k.end = ns + len; } }
    std::sort (n.begin(), n.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; }); std::vector<Note> o; int last[128]; std::fill (last, last + 128, -1);
    for (auto& k : n) { if (k.pitch < 0 || k.pitch > 127) continue; int& l = last[k.pitch]; if (l >= 0) { auto& p = o[(size_t) l]; if (std::abs (p.start - k.start) < 1e-4) { p.end = std::max (p.end, k.end); p.vel = std::max (p.vel, k.vel); continue; } if (p.end > k.start) p.end = k.start; } l = (int) o.size(); o.push_back (k); }
    return o;
}
std::vector<unsigned char> midiBytes (const std::vector<Note>& n, double bpm, bool dr, const std::string& name)
{
    struct E { long t; int on; int p, v; }; std::vector<E> ev; const int TPQ = 960; for (auto& k : n) { long a = std::lround (k.start * bpm / 60 * TPQ), b = std::max (a + 1, std::lround (k.end * bpm / 60 * TPQ)); int v = std::max (1, std::min (127, (int) std::lround (k.vel * 127))); ev.push_back ({ a, 1, k.pitch, v }); ev.push_back ({ b, 0, k.pitch, 0 }); }
    std::sort (ev.begin(), ev.end(), [] (const E& a, const E& b) { return a.t != b.t ? a.t < b.t : a.on < b.on; }); std::vector<unsigned char> t; auto var = [&] (unsigned long v) { unsigned char b[5]; int c = 0; do { b[c++] = (unsigned char) (v & 127); v >>= 7; } while (v); while (c--) t.push_back ((unsigned char) (b[c] | (c ? 128 : 0))); };
    var (0); t.insert (t.end(), { 0xff, 3, (unsigned char) std::min<size_t> (127, name.size()) }); t.insert (t.end(), name.begin(), name.begin() + (long) std::min<size_t> (127, name.size())); unsigned us = (unsigned) std::lround (6e7 / bpm); var (0); t.insert (t.end(), { 0xff, 0x51, 3, (unsigned char) (us >> 16), (unsigned char) (us >> 8), (unsigned char) us }); var (0); t.insert (t.end(), { 0xff, 0x58, 4, 4, 2, 24, 8 });
    long c = 0; int ch = dr ? 9 : 0; for (auto& e : ev) { var ((unsigned long) (e.t - c)); c = e.t; t.insert (t.end(), { (unsigned char) ((e.on ? 0x90 : 0x80) | ch), (unsigned char) e.p, (unsigned char) e.v }); } var (0); t.insert (t.end(), { 0xff, 0x2f, 0 });
    std::vector<unsigned char> o { 'M','T','h','d',0,0,0,6,0,0,0,1,(unsigned char) (TPQ >> 8),(unsigned char) (TPQ & 255),'M','T','r','k' }; size_t s = t.size(); o.insert (o.end(), { (unsigned char) (s >> 24), (unsigned char) (s >> 16), (unsigned char) (s >> 8), (unsigned char) s }); o.insert (o.end(), t.begin(), t.end()); return o;
}
bool writeMidi (const std::string& p, const std::vector<Note>& n, double bpm, bool dr, const std::string& name) { auto b = midiBytes (n, bpm, dr, name); std::ofstream f (p.c_str(), std::ios::binary); f.write ((const char*) b.data(), (std::streamsize) b.size()); return (bool) f; }
}
