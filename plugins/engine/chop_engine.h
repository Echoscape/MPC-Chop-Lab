// chop_engine.h - ECHOSCAPE Chop Lab sample chopper engine (shared by the MPC and CLAP builds).
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
//
// Signal flow
//   WAV file (or the built-in demo loop)
//     -> analysis on a background thread: spectral-flux onsets, BPM (autocorrelation, snapped to
//        whole bars), key (chroma + Krumhansl profiles)
//     -> slicing (equal 8/16/32, transients, beat grid) published to the audio thread as an
//        immutable Snapshot through an atomic pointer (old ones are freed later by the loader)
//     -> 16 sample voices: MIDI note -> pad -> slice; one-shot / gate / loop, reverse, choke,
//        pitch + key lock, attack / release, velocity
//     -> Flip: a 16-step tempo-synced rearranger that plays the chops in a new order while its
//        trigger note is held (Straight, Reverse, Shuffle, Stutter, Half-time, Skip, Random)
//     -> FX: state-variable filter (LP/HP/BP), drive, bit crush, lo-fi sample rate, volume.
//
// The engine knows nothing about the plugin format. A wrapper declares the parameters from
// kParams[], forwards values with setParam(), and calls process() with MIDI and transport.
// Realtime rules: process() never allocates, locks or does I/O. All file work, analysis and
// allocation happen on the loader thread.

#ifndef CHOP_ENGINE_H
#define CHOP_ENGINE_H

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#else
  #include <dirent.h>
  #include <sys/stat.h>
#endif

namespace chop {

// ---------------------------------------------------------------------------------------------
// Parameters (ORDER AND IDS ARE PERMANENT once people have projects; append only)
// ---------------------------------------------------------------------------------------------
enum ParamId {
    pVolume = 0, pSample, pChopMode, pSens, pBank, pBaseNote, pPitch, pKeyLock, pPlayMode, pChoke,
    pReverse, pAttack, pRelease, pVelSens, pFiltType, pCutoff, pReso, pDrive, pCrush, pLofi,
    pFlip, pFlipSeed, pFlipNote, pSwing, pBpm, kNumParams
};

enum class Kind { Float, Int, Bool, Choice };

struct ParamDef {
    const char* id; const char* name; Kind kind; float min, max, def; const char* unit;
    std::vector<const char*> choices; bool log = false; int decimals = 1;
};

static const char* const kNoteNames[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

inline const std::vector<ParamDef>& params()
{
    static const std::vector<ParamDef> p = {
        {"volume",   "Volume",     Kind::Float, -36.f, 6.f, 0.f, "dB", {}, false, 1},
        {"sample",   "Sample",     Kind::Int,     0.f, 127.f, 0.f, "", {}},
        {"chopmode", "Chop Mode",  Kind::Choice,  0.f, 6.f, 0.f, "", {"16 Equal","32 Equal","8 Equal","Transient","1/4 Beat","1/8 Beat","Bars"}},
        {"sens",     "Sensitivity",Kind::Float,   0.f, 100.f, 50.f, "%", {}, false, 0},
        {"bank",     "Bank",       Kind::Choice,  0.f, 7.f, 0.f, "", {"A","B","C","D","E","F","G","H"}},
        {"basenote", "Base Note",  Kind::Int,     0.f, 127.f, 36.f, "", {}},
        {"pitch",    "Pitch",      Kind::Float, -24.f, 24.f, 0.f, "st", {}, false, 1},
        {"keylock",  "Key Lock",   Kind::Choice,  0.f, 12.f, 0.f, "", {"Off","C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}},
        {"playmode", "Play Mode",  Kind::Choice,  0.f, 2.f, 0.f, "", {"One-shot","Gate","Loop"}},
        {"choke",    "Choke",      Kind::Choice,  0.f, 1.f, 1.f, "", {"Poly","Mono"}},
        {"reverse",  "Reverse",    Kind::Bool,    0.f, 1.f, 0.f, "", {}},
        {"attack",   "Attack",     Kind::Float,   0.f, 500.f, 0.f, "ms", {}, false, 0},
        {"release",  "Release",    Kind::Float,   5.f, 3000.f, 60.f, "ms", {}, true, 0},
        {"velsens",  "Vel Sens",   Kind::Float,   0.f, 100.f, 60.f, "%", {}, false, 0},
        {"filttype", "Filter",     Kind::Choice,  0.f, 3.f, 0.f, "", {"Off","Low-pass","High-pass","Band-pass"}},
        {"cutoff",   "Cutoff",     Kind::Float,  40.f, 18000.f, 18000.f, "Hz", {}, true, 0},
        {"reso",     "Resonance",  Kind::Float,   0.f, 100.f, 10.f, "%", {}, false, 0},
        {"drive",    "Drive",      Kind::Float,   0.f, 100.f, 0.f, "%", {}, false, 0},
        {"crush",    "Bit Crush",  Kind::Choice,  0.f, 5.f, 0.f, "", {"Off","12 bit","10 bit","8 bit","6 bit","4 bit"}},
        {"lofi",     "Lo-Fi Rate", Kind::Choice,  0.f, 5.f, 0.f, "", {"Off","26 kHz","22 kHz","16 kHz","11 kHz","8 kHz"}},
        {"flip",     "Flip",       Kind::Choice,  0.f, 7.f, 0.f, "", {"Off","Straight","Reverse","Shuffle","Stutter","Half-time","Skip","Random"}},
        {"flipseed", "Flip Seed",  Kind::Int,     1.f, 99.f, 7.f, "", {}},
        {"flipnote", "Flip Note",  Kind::Int,     0.f, 127.f, 24.f, "", {}},
        {"swing",    "Swing",      Kind::Float,  50.f, 75.f, 50.f, "%", {}, false, 0},
        {"bpm",      "BPM",        Kind::Float,   0.f, 200.f, 0.f, "", {}, false, 1},
    };
    return p;
}

inline std::string noteName(int n)
{
    n = std::max(0, std::min(127, n));
    char b[16]; std::snprintf(b, sizeof b, "%s%d", kNoteNames[n % 12], n / 12 - 2);   // MPC convention: 36 = C1
    return b;
}

// ---------------------------------------------------------------------------------------------
// Small utilities
// ---------------------------------------------------------------------------------------------
inline float dbToGain(float db) { return std::pow(10.f, db / 20.f); }
inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

inline void fft(std::vector<std::complex<float>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.f * 3.14159265358979f / (float)len;
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.f, 0.f);
            for (size_t k = 0; k < len / 2; ++k) {
                std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Sample data + analysis
// ---------------------------------------------------------------------------------------------
struct Sample {
    std::string name;            // display name (file name without extension)
    std::string path;            // empty for the built-in demo
    double sr = 44100.0;
    std::vector<float> L, R;     // R == L for mono files
    std::vector<uint32_t> onsets;        // transient positions (frames), strongest-first order is not kept
    std::vector<float> onsetStrength;
    float bpm = 0.f;             // detected
    int keyRoot = -1;            // 0..11, -1 unknown
    bool keyMinor = false;
    size_t frames() const { return L.size(); }
};

static const double kMaxSeconds = 32.0;

inline bool parseWav(const std::vector<uint8_t>& d, Sample& s)
{
    auto u16 = [&](size_t o) { return (uint32_t)d[o] | ((uint32_t)d[o + 1] << 8); };
    auto u32 = [&](size_t o) { return u16(o) | (u16(o + 2) << 16); };
    if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) return false;
    size_t pos = 12; int fmt = 0, ch = 0, bits = 0; uint32_t sr = 0; size_t dataPos = 0, dataLen = 0;
    while (pos + 8 <= d.size()) {
        uint32_t len = u32(pos + 4);
        if (!std::memcmp(d.data() + pos, "fmt ", 4) && pos + 24 <= d.size()) {
            fmt = (int)u16(pos + 8); ch = (int)u16(pos + 10); sr = u32(pos + 12); bits = (int)u16(pos + 22);
            if (fmt == 0xFFFE && len >= 40 && pos + 34 <= d.size()) fmt = (int)u16(pos + 32);
        } else if (!std::memcmp(d.data() + pos, "data", 4)) {
            dataPos = pos + 8; dataLen = std::min<size_t>(len, d.size() - dataPos);
        }
        pos += 8 + len + (len & 1);
    }
    if (!dataPos || ch < 1 || sr < 4000 || sr > 384000) return false;
    if (!((fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && (bits == 32 || bits == 64)))) return false;
    const size_t bps = (size_t)bits / 8, frameBytes = bps * (size_t)ch;
    size_t n = dataLen / frameBytes;
    n = std::min(n, (size_t)(kMaxSeconds * sr));
    if (n < 16) return false;
    s.sr = sr; s.L.assign(n, 0.f); s.R.assign(n, 0.f);
    for (size_t i = 0; i < n; ++i) {
        for (int c = 0; c < std::min(ch, 2); ++c) {
            const uint8_t* p = d.data() + dataPos + i * frameBytes + (size_t)c * bps; float v = 0.f;
            if (fmt == 3 && bits == 32) { float f; std::memcpy(&f, p, 4); v = f; }
            else if (fmt == 3) { double f; std::memcpy(&f, p, 8); v = (float)f; }
            else if (bits == 8) v = ((float)p[0] - 128.f) / 128.f;
            else if (bits == 16) v = (float)(int16_t)(p[0] | (p[1] << 8)) / 32768.f;
            else if (bits == 24) { int32_t x = (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8; v = (float)x / 8388608.f; }
            else { int32_t x; std::memcpy(&x, p, 4); v = (float)x / 2147483648.f; }
            if (!std::isfinite(v)) v = 0.f;
            (c == 0 ? s.L : s.R)[i] = v;
        }
        if (ch == 1) s.R[i] = s.L[i];
    }
    return true;
}

inline bool loadWavFile(const std::string& path, Sample& s)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<uint8_t> d; uint8_t buf[65536]; size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) { d.insert(d.end(), buf, buf + n); if (d.size() > (size_t)400e6) break; }
    std::fclose(f);
    return parseWav(d, s);
}

// A 2-bar, 92 BPM loop (A minor 7 -> E7 Rhodes-style chords over a boom-bap beat), so the
// plugin makes sound with no files installed.
inline void makeDemo(Sample& s)
{
    const double sr = 44100.0, bpm = 92.0, spb = 60.0 / bpm; const int bars = 2;
    const size_t n = (size_t)(sr * spb * 4 * bars);
    s.name = "Demo Loop 92"; s.path.clear(); s.sr = sr; s.L.assign(n, 0.f); s.R.assign(n, 0.f);
    uint32_t rng = 12345; auto noise = [&]() { rng = rng * 1664525u + 1013904223u; return ((rng >> 8) / 8388608.f) - 1.f; };
    auto add = [&](size_t at, float l, float r) { if (at < n) { s.L[at] += l; s.R[at] += r; } };
    const double tau = 6.283185307179586;
    // chords
    const int chords[2][4] = {{57, 60, 64, 67}, {52, 56, 59, 62}};
    for (int b = 0; b < bars; ++b)
        for (double hit : {0.0, 2.5}) {
            const size_t t0 = (size_t)((b * 4 + hit) * spb * sr), len = (size_t)((hit > 0 ? 1.3 : 2.4) * sr);
            for (int k = 0; k < 4; ++k) {
                const double f = 440.0 * std::pow(2.0, (chords[b][k] - 69) / 12.0); const float pan = 0.35f + 0.1f * k;
                for (size_t i = 0; i < len && t0 + i < n; ++i) {
                    const double t = i / sr, env = std::exp(-t * 2.2) * std::min(1.0, t * 200.0);
                    const double mod = std::sin(tau * f * 2 * t) * 1.2 * std::exp(-t * 5.0);
                    const float v = (float)(0.07 * env * std::sin(tau * f * t + mod));
                    add(t0 + i, v * (1.f - pan), v * pan);
                }
            }
        }
    // drums
    const char* kick = "x.........x.x...x.......x...x...";
    const char* snr  = "....x.......x.......x.......x...";
    for (int step = 0; step < 16 * bars; ++step) {
        const size_t t0 = (size_t)(step * spb / 4 * sr);
        double ph = 0;
        if (kick[step % 32] == 'x') for (size_t i = 0; i < (size_t)(0.45 * sr); ++i) {
            const double t = i / sr, f = 48 + 110 * std::exp(-t * 28); ph += tau * f / sr;
            const float v = (float)(0.75 * std::sin(ph) * std::exp(-t * 7.5)); add(t0 + i, v, v);
        }
        if (snr[step % 32] == 'x') for (size_t i = 0; i < (size_t)(0.3 * sr); ++i) {
            const double t = i / sr; const float v = (float)((0.4 * noise() * std::exp(-t * 16) + 0.25 * std::sin(tau * 185 * t) * std::exp(-t * 22)));
            add(t0 + i, v, v);
        }
        { float hp = 0.f, prev = 0.f; const double amp = (step % 2) ? 0.10 : 0.16;
          for (size_t i = 0; i < (size_t)(0.06 * sr); ++i) { const float x = noise(); hp = 0.86f * (hp + x - prev); prev = x;
            const float v = (float)(amp * hp * std::exp(-(i / sr) * 70)); add(t0 + i, v * 0.8f, v); } }
    }
    float pk = 0.f; for (size_t i = 0; i < n; ++i) pk = std::max(pk, std::max(std::fabs(s.L[i]), std::fabs(s.R[i])));
    if (pk > 0.f) { const float g = 0.89f / pk; for (size_t i = 0; i < n; ++i) { s.L[i] *= g; s.R[i] *= g; } }
}

// Onsets, BPM and key. Runs on the loader thread.
inline void analyse(Sample& s)
{
    const size_t N = 1024, H = 512, n = s.frames();
    s.onsets.clear(); s.onsetStrength.clear(); s.bpm = 0.f; s.keyRoot = -1;
    if (n < N * 2) { s.onsets.push_back(0); s.onsetStrength.push_back(1.f); return; }
    const size_t frames = (n - N) / H + 1;
    std::vector<float> win(N), prev(N / 2 + 1, 0.f), flux(frames, 0.f);
    for (size_t i = 0; i < N; ++i) win[i] = 0.5f - 0.5f * std::cos(6.2831853f * i / (N - 1));
    double chroma[12] = {0};
    std::vector<std::complex<float>> buf(N);
    for (size_t fr = 0; fr < frames; ++fr) {
        const size_t o = fr * H;
        for (size_t i = 0; i < N; ++i) buf[i] = std::complex<float>(0.5f * (s.L[o + i] + s.R[o + i]) * win[i], 0.f);
        fft(buf);
        float fl = 0.f;
        for (size_t k = 1; k <= N / 2; ++k) {
            const float mag = std::abs(buf[k]), lm = std::log1p(10.f * mag);
            const float d = lm - prev[k]; if (d > 0) fl += d; prev[k] = lm;
        }
        flux[fr] = fl;
    }
    // --- chroma from a long FFT (5 Hz bins) so low chord tones land in the right pitch class
    {
        const size_t NC = 8192, HC = 4096; std::vector<std::complex<float>> cb(NC); std::vector<float> wc(NC);
        for (size_t i = 0; i < NC; ++i) wc[i] = 0.5f - 0.5f * std::cos(6.2831853f * i / (NC - 1));
        for (size_t o = 0; o + NC <= n; o += HC) {
            for (size_t i = 0; i < NC; ++i) cb[i] = std::complex<float>(0.5f * (s.L[o + i] + s.R[o + i]) * wc[i], 0.f);
            fft(cb);
            for (size_t k = 1; k <= NC / 2; ++k) {
                const double hz = k * s.sr / NC; if (hz < 120 || hz > 2000) continue;
                const double midi = 69 + 12 * std::log2(hz / 440.0);
                chroma[((int)std::lround(midi) % 12 + 12) % 12] += std::abs(cb[k]);
            }
        }
    }
    // --- onset peaks (strength = flux above the local mean), kept all; slicing thresholds them later
    const size_t W = 8; const double frameSec = (double)H / s.sr;
    std::vector<float> local(frames);
    for (size_t i = 0; i < frames; ++i) {
        double sum = 0; size_t c = 0;
        for (size_t j = (i > W ? i - W : 0); j <= std::min(frames - 1, i + W); ++j) { sum += flux[j]; ++c; }
        local[i] = (float)(sum / c);
    }
    float maxF = 1e-9f; for (float f : flux) maxF = std::max(maxF, f);
    const size_t minGap = (size_t)std::max(1.0, 0.07 / frameSec);
    size_t last = 0; bool any = false;
    for (size_t i = 1; i + 1 < frames; ++i) {
        if (flux[i] < flux[i - 1] || flux[i] < flux[i + 1]) continue;
        const float st = (flux[i] - local[i]) / maxF;
        if (st <= 0.02f) continue;
        if (any && i - last < minGap) {   // keep the stronger of two close peaks
            if (st > s.onsetStrength.back()) { s.onsets.back() = (uint32_t)(i * H); s.onsetStrength.back() = st; last = i; }
            continue;
        }
        s.onsets.push_back((uint32_t)(i * H)); s.onsetStrength.push_back(st); last = i; any = true;
    }
    // pull each onset slightly earlier so the attack is kept, and start at 0
    const uint32_t back = (uint32_t)(0.006 * s.sr);
    for (auto& o : s.onsets) o = o > back ? o - back : 0;
    // --- BPM: autocorrelation of the flux between 60 and 200 BPM, then snap to a whole number of bars
    {
        std::vector<float> f2(frames); float mean = 0; for (size_t i = 0; i < frames; ++i) mean += flux[i]; mean /= frames;
        for (size_t i = 0; i < frames; ++i) f2[i] = std::max(0.f, flux[i] - mean);
        auto acAt = [&](double lag) -> double {
            const size_t L0 = (size_t)lag; const double fr = lag - L0;
            if (L0 + 1 >= frames) return 0.0;
            double ac = 0;
            for (size_t i = 0; i + L0 + 1 < frames; ++i) ac += f2[i] * (f2[i + L0] * (1 - fr) + f2[i + L0 + 1] * fr);
            return ac / (double)(frames - L0);
        };
        // comb score: beat, half-bar and bar periodicity together favour the real tempo over 3/4 or 4/3 aliases
        auto score = [&](double bpm) { const double lag = 60.0 / bpm / frameSec; return acAt(lag) + 0.5 * acAt(2 * lag) + 0.5 * acAt(4 * lag); };
        double best = -1, bestBpm = 0;
        for (double bpm = 60; bpm <= 200; bpm += 0.5) {
            const double w = std::exp(-0.5 * std::pow(std::log2(bpm / 110.0) / 0.9, 2));   // mild prior around 110
            const double sc = score(bpm) * w;
            if (sc > best) { best = sc; bestBpm = bpm; }
        }
        // a loop is usually a whole number of bars: prefer those tempos unless the free estimate is far stronger
        const double dur = n / s.sr; double out = bestBpm, bestLoop = -1;
        if (dur >= 1.2)
            for (int bars : {1, 2, 4, 8, 16}) {
                const double c = bars * 4 * 60.0 / dur;
                if (c < 65 || c > 190) continue;
                const double w = std::exp(-0.5 * std::pow(std::log2(c / 110.0) / 0.9, 2));
                const double sc = score(c) * w;
                if (sc > bestLoop) { bestLoop = sc; if (sc * 1.35 >= best) out = c; }
            }
        s.bpm = (float)out;
    }
    // --- key (Krumhansl-Schmuckler)
    {
        static const double maj[12] = {6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88};
        static const double mnr[12] = {6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17};
        double tot = 0; for (double c : chroma) tot += c;
        if (tot > 0) {
            double best = -2; int br = 0; bool bm = false;
            for (int r = 0; r < 12; ++r) for (int m = 0; m < 2; ++m) {
                const double* pr = m ? mnr : maj; double mx = 0, my = 0;
                for (int i = 0; i < 12; ++i) { mx += chroma[(i + r) % 12]; my += pr[i]; }
                mx /= 12; my /= 12; double sxy = 0, sxx = 0, syy = 0;
                for (int i = 0; i < 12; ++i) { const double x = chroma[(i + r) % 12] - mx, y = pr[i] - my; sxy += x * y; sxx += x * x; syy += y * y; }
                const double c = sxy / std::sqrt(sxx * syy + 1e-12);
                if (c > best) { best = c; br = r; bm = m; }
            }
            s.keyRoot = br; s.keyMinor = bm;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Snapshot: one sample + one set of slices, immutable once published
// ---------------------------------------------------------------------------------------------
struct Snapshot {
    std::shared_ptr<const Sample> sample;
    std::vector<uint32_t> start, end;    // slice i = [start[i], end[i])
    float bpm = 120.f;                   // detected or overridden
};

inline void makeSlices(const Sample& s, int mode, float sens, float bpm, Snapshot& out)
{
    const uint32_t n = (uint32_t)s.frames();
    std::vector<uint32_t> st;
    auto equal = [&](int k) { for (int i = 0; i < k; ++i) st.push_back((uint32_t)((uint64_t)n * i / k)); };
    switch (mode) {
        case 0: equal(16); break;
        case 1: equal(32); break;
        case 2: equal(8); break;
        case 3: {   // transients: sensitivity 0..100 -> strength threshold 0.5 .. 0.02
            const float thr = 0.5f * std::pow(0.04f, sens / 100.f);
            st.push_back(0);
            for (size_t i = 0; i < s.onsets.size(); ++i)
                if (s.onsetStrength[i] >= thr && s.onsets[i] > (uint32_t)(0.03 * s.sr)) st.push_back(s.onsets[i]);
            if (st.size() > 64) {   // keep the 64 strongest
                std::vector<std::pair<float, uint32_t>> v;
                for (size_t i = 0; i < s.onsets.size(); ++i) if (s.onsetStrength[i] >= thr && s.onsets[i] > (uint32_t)(0.03 * s.sr)) v.push_back({s.onsetStrength[i], s.onsets[i]});
                std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
                st.assign(1, 0); for (size_t i = 0; i < 63; ++i) st.push_back(v[i].second);
            }
            break;
        }
        default: {  // beat grids
            const double beats = mode == 4 ? 1.0 : mode == 5 ? 0.5 : 4.0;
            const double len = beats * 60.0 / std::max(40.f, bpm) * s.sr;
            for (double p = 0; p < n - 0.25 * len && st.size() < 128; p += len) st.push_back((uint32_t)p);
            break;
        }
    }
    std::sort(st.begin(), st.end()); st.erase(std::unique(st.begin(), st.end()), st.end());
    if (st.empty()) st.push_back(0);
    out.start = st; out.end.resize(st.size());
    for (size_t i = 0; i < st.size(); ++i) out.end[i] = i + 1 < st.size() ? st[i + 1] : n;
}

// ---------------------------------------------------------------------------------------------
// The engine
// ---------------------------------------------------------------------------------------------
struct MidiIn { int offset; uint8_t status, d1, d2; };
struct TransportIn { bool playing = false, tempoValid = false, ppqValid = false; double bpm = 120, ppq = 0; };

class Engine {
public:
    static constexpr int kVoices = 16;

    Engine()
    {
        const auto& ps = params();
        for (int i = 0; i < kNumParams; ++i) p_[i].store(ps[i].def);
    }
    ~Engine() { stop(); for (Snapshot* s : retired_) delete s; delete cur_.load(); }

    // Folders scanned for .wav files (in order). Call before start().
    void setSampleFolders(std::vector<std::string> dirs) { folders_ = std::move(dirs); }

    void start()
    {
        rescan();
        // Publish the demo straight away so the first notes always play.
        auto demo = std::make_shared<Sample>(); makeDemo(*demo); analyse(*demo);
        demo_ = demo; loaded_ = demo; loadedIndex_ = 0;
        publish(makeSnap(demo));
        run_.store(true);
        thread_ = std::thread([this] { loaderLoop(); });
    }
    void stop() { if (run_.exchange(false) && thread_.joinable()) thread_.join(); }

    void setParam(int i, float plain) { if (i >= 0 && i < kNumParams) p_[i].store(plain, std::memory_order_relaxed); }
    float param(int i) const { return p_[i].load(std::memory_order_relaxed); }

    void prepare(double sr) { sr_ = sr > 1000 ? sr : 44100.0; reset(); }
    void reset()
    {
        for (auto& v : voices_) v.active = false;
        ic1L_ = ic2L_ = ic1R_ = ic2R_ = 0; holdL_ = holdR_ = 0; holdPhase_ = 1; flipHeld_ = false; volSm_ = -1;
    }

    // --- names shown for parameter values (UI thread) ---
    std::string sampleName(int index) const
    {
        std::lock_guard<std::mutex> lk(listMu_);
        if (index <= 0 || files_.empty()) return "Demo Loop 92";
        const size_t i = std::min<size_t>((size_t)index - 1, files_.size() - 1);
        return baseName(files_[i]);
    }
    std::string loadedName() const { std::lock_guard<std::mutex> lk(listMu_); return loadedName_; }
    float detectedBpm() const { return detBpm_.load(); }
    int detectedKey() const { return detKey_.load(); }        // root + 12*minor, -1 unknown
    int numSlices() const { return numSlices_.load(); }
    int numFiles() const { std::lock_guard<std::mutex> lk(listMu_); return (int)files_.size(); }

    // State: remember the file by name so a project finds it even when the folder changes.
    std::string stateSampleName() const { std::lock_guard<std::mutex> lk(listMu_); return loadedName_; }
    void restoreSampleByName(const std::string& name) { std::lock_guard<std::mutex> lk(listMu_); pendingName_ = name; }
    // The wrapper polls this to move its Sample parameter to the restored file's index.
    int takeIndexToPublish() { return publishIndex_.exchange(-1); }

    // ---------------------------------------------------------------------------------------
    void process(float* outL, float* outR, int frames, const MidiIn* midi, int nMidi, const TransportIn& tr)
    {
        Snapshot* snap = cur_.load(std::memory_order_acquire);
        if (snap != lastSnap_) {
            if (lastSnap_ && snap && lastSnap_->sample != snap->sample) for (auto& v : voices_) v.active = false;
            lastSnap_ = snap;
        }
        inUse_.store(snap, std::memory_order_release);
        // block parameters
        const int mode = (int)std::lround(param(pPlayMode));
        const bool mono = param(pChoke) >= 0.5f, rev = param(pReverse) >= 0.5f;
        const int bank = (int)std::lround(param(pBank)), base = (int)std::lround(param(pBaseNote));
        const int flip = (int)std::lround(param(pFlip)), flipNote = (int)std::lround(param(pFlipNote));
        float semis = param(pPitch);
        const int kl = (int)std::lround(param(pKeyLock));
        if (kl > 0 && snap && snap->sample->keyRoot >= 0) { int d = ((kl - 1) - snap->sample->keyRoot + 12) % 12; if (d > 6) d -= 12; semis += (float)d; }
        const double rate = std::pow(2.0, semis / 12.0) * (snap ? snap->sample->sr : sr_) / sr_;
        const float atk = std::max(0.0005f, param(pAttack) / 1000.f), rel = std::max(0.005f, param(pRelease) / 1000.f);
        const float velSens = param(pVelSens) / 100.f;
        const double bpm = tr.tempoValid && tr.bpm > 20 ? tr.bpm : (snap ? snap->bpm : 120.0);

        int ev = 0, pos = 0;
        while (pos < frames) {
            // events at this position
            while (ev < nMidi && midi[ev].offset <= pos) { handleMidi(midi[ev], snap, mode, mono, rev, bank, base, flipNote, rate, atk, velSens); ++ev; }
            int next = frames; if (ev < nMidi) next = std::max(pos + 1, std::min(frames, midi[ev].offset));
            // flip step boundaries inside [pos, next)
            int seg = next;
            if (flip > 0 && flipHeld_ && snap) {
                const int off = nextFlipStep(pos, seg, tr, bpm);
                if (off >= 0) { if (off > pos) seg = off; else { fireFlip(snap, flip, mono, rev, rate, atk); advanceFlip(tr, bpm); continue; } }
            }
            renderVoices(outL, outR, pos, seg, snap, rel, mode);
            if (flip > 0 && flipHeld_ && !(tr.playing && tr.ppqValid)) freeClock_ += (double)(seg - pos) * bpm / 60.0 / sr_ * 4.0;   // in 16ths
            pos = seg;
        }
        while (ev < nMidi) { handleMidi(midi[ev], snap, mode, mono, rev, bank, base, flipNote, rate, atk, velSens); ++ev; }
        applyFx(outL, outR, frames);
        blockCount_.fetch_add(1, std::memory_order_release);
    }

private:
    struct Voice {
        bool active = false; int note = -1; bool flip = false;
        const float* L = nullptr; const float* R = nullptr;
        double pos = 0, inc = 1; double a = 0, b = 0;      // region [a, b)
        bool loop = false, reverse = false, gate = false, released = false;
        float env = 0, atkStep = 1, relMul = 0.999f, vel = 1; float fadeOut = 1; uint64_t age = 0;
    };

    static std::string baseName(const std::string& p)
    {
        size_t s = p.find_last_of("/\\"); std::string b = s == std::string::npos ? p : p.substr(s + 1);
        size_t d = b.find_last_of('.'); if (d != std::string::npos) b = b.substr(0, d);
        return b;
    }

    void handleMidi(const MidiIn& m, Snapshot* snap, int mode, bool mono, bool rev, int bank, int base, int flipNote,
                    double rate, float atk, float velSens)
    {
        const uint8_t st = m.status & 0xF0;
        if (st == 0xB0 && (m.d1 == 123 || m.d1 == 120)) { for (auto& v : voices_) if (v.active) { v.released = true; if (m.d1 == 120) v.active = false; } flipHeld_ = false; return; }
        const bool on = st == 0x90 && m.d2 > 0, off = st == 0x80 || (st == 0x90 && m.d2 == 0);
        if (!on && !off) return;
        if (m.d1 == flipNote && (int)std::lround(param(pFlip)) > 0) {
            if (on) { flipHeld_ = true; flipStepPending_ = true; freeClock_ = 0; flipStep_ = 0; flipBar_ = 0; pendingK_ = 0; freeStepK_ = -1; }
            else { flipHeld_ = false; for (auto& v : voices_) if (v.active && v.flip) v.released = true; }
            return;
        }
        if (off) { if (mode != 0) for (auto& v : voices_) if (v.active && !v.flip && v.note == m.d1) v.released = true; return; }
        if (!snap) return;
        const int idx = bank * 16 + (m.d1 - base);
        const int ns = (int)snap->start.size();
        if (idx < 0 || ns == 0) return;
        const float vel = (1.f - velSens) + velSens * (m.d2 / 127.f);
        trigger(snap, idx % ns, m.d1, false, mode, mono, rev, rate, atk, vel);
    }

    void trigger(Snapshot* snap, int slice, int note, bool flip, int mode, bool mono, bool rev, double rate, float atk, float vel)
    {
        if (mono) for (auto& v : voices_) if (v.active && v.flip == flip) { v.released = true; v.relMul = std::min(v.relMul, choke_); }
        Voice* best = nullptr;
        for (auto& v : voices_) if (!v.active) { best = &v; break; }
        if (!best) { best = &voices_[0]; for (auto& v : voices_) if (v.age < best->age) best = &v; }
        Voice& v = *best;
        const Sample& s = *snap->sample;
        v.active = true; v.note = note; v.flip = flip; v.L = s.L.data(); v.R = s.R.data();
        v.a = snap->start[(size_t)slice]; v.b = snap->end[(size_t)slice];
        if (v.b - v.a < 8) { v.active = false; return; }
        v.reverse = rev; v.pos = rev ? v.b - 1 : v.a; v.inc = rate;
        v.loop = mode == 2 && !flip; v.gate = mode != 0 || flip; v.released = false;
        v.env = 0; v.atkStep = (float)(1.0 / std::max(1.0, atk * sr_)); v.vel = vel; v.fadeOut = 1; v.age = ++ageCounter_;
        v.relMul = 0;   // set per block from the release time
    }

    int nextFlipStep(int pos, int end, const TransportIn& tr, double bpm)
    {
        // returns the frame offset (pos..end-1) of the next flip step, or -1
        const bool host = tr.playing && tr.ppqValid;
        if (flipStepPending_ && !host) { flipStepPending_ = false; pendingK_ = 0; flipStep_ = 0; flipBar_ = 0; return pos; }
        flipStepPending_ = false;
        const double sw = (param(pSwing) - 50.f) / 100.f;   // 0 .. 0.25
        auto stepPos = [&](long k) { return (double)k + ((k & 1) ? sw * 2.0 : 0.0); };   // in 16ths
        if (host) {
            const double perFrame = bpm / 60.0 / sr_ * 4.0;
            const double s0 = tr.ppq * 4.0 + pos * perFrame, s1 = tr.ppq * 4.0 + end * perFrame;
            long k = (long)std::floor(s0) - 1;
            for (; k <= (long)std::ceil(s1) + 1; ++k) {
                const double p = stepPos(k);
                if (p >= s0 - 1e-9 && p < s1) {
                    if (k == lastFiredStep_) continue;
                    flipStep_ = (int)(((k % 16) + 16) % 16); flipBar_ = k / 16;
                    pendingK_ = k;
                    return pos + (int)std::max(0.0, std::floor((p - s0) / perFrame));
                }
            }
            return -1;
        }
        // free-running clock (16ths since the trigger note)
        const double perFrame = bpm / 60.0 / sr_ * 4.0;
        const long k = freeStepK_ + 1; const double p = stepPos(k);
        const double s0 = freeClock_, s1 = freeClock_ + (end - pos) * perFrame;
        if (p >= s0 && p < s1) { pendingK_ = k; flipStep_ = (int)(k % 16); flipBar_ = k / 16; return pos + (int)std::floor((p - s0) / perFrame); }
        return -1;
    }

    void advanceFlip(const TransportIn& tr, double)
    {
        if (tr.playing && tr.ppqValid) lastFiredStep_ = pendingK_;
        else freeStepK_ = pendingK_;
    }

    void fireFlip(Snapshot* snap, int flip, bool mono, bool rev, double rate, float atk)
    {
        (void)mono;
        const int ns = std::min<int>(16, (int)snap->start.size());
        if (ns <= 0) return;
        const uint32_t seed = (uint32_t)std::lround(param(pFlipSeed));
        const int i = flipStep_;
        int slice = i % ns; bool play = true;
        switch (flip) {
            case 1: slice = i % ns; break;
            case 2: slice = ns - 1 - (i % ns); break;
            case 3: { int perm[16]; for (int k = 0; k < 16; ++k) perm[k] = k;
                      for (int k = 15; k > 0; --k) { int j = (int)(hash32(seed * 977u + (uint32_t)k) % (uint32_t)(k + 1)); std::swap(perm[k], perm[j]); }
                      slice = perm[i] % ns; break; }
            case 4: slice = (i - (i % 2)) % ns; if (i >= 12) slice = 12 % ns; break;
            case 5: play = (i % 2) == 0; slice = (i / 2) % ns; break;
            case 6: play = i == 0 || (hash32(seed * 31u + (uint32_t)i) % 100u) > 30u; slice = i % ns; break;
            case 7: slice = (int)(hash32(seed * 7919u + (uint32_t)(flipBar_ * 16 + i)) % (uint32_t)ns); break;
            default: break;
        }
        if (play) trigger(snap, slice, -1, true, 1, true, rev, flip == 5 ? rate * 0.5 : rate, atk, 1.f);
    }

    void renderVoices(float* L, float* R, int from, int to, Snapshot* snap, float rel, int)
    {
        if (!snap || from >= to) return;
        const float relMul = (float)std::exp(-1.0 / (rel * sr_ * 0.25));   // ~-35 dB after "rel"
        const float fadeLen = (float)(0.003 * sr_);
        for (auto& v : voices_) {
            if (!v.active) continue;
            if (v.relMul == 0) v.relMul = relMul;
            for (int i = from; i < to; ++i) {
                // position and end handling
                if (!v.reverse) {
                    if (v.pos >= v.b - 1) { if (v.loop && !v.released) v.pos = v.a + (v.pos - (v.b - 1)); else { v.active = false; break; } }
                } else {
                    if (v.pos <= v.a) { if (v.loop && !v.released) v.pos = v.b - 1 - (v.a - v.pos); else { v.active = false; break; } }
                }
                const size_t i0 = (size_t)v.pos, i1 = std::min(i0 + 1, (size_t)v.b - 1); const float fr = (float)(v.pos - (double)i0);
                const float l = v.L[i0] + (v.L[i1] - v.L[i0]) * fr;
                const float r = v.R[i0] + (v.R[i1] - v.R[i0]) * fr;
                // envelope
                if (v.released) { v.env *= v.relMul; if (v.env < 0.0003f) { v.active = false; break; } }
                else if (v.env < 1.f) v.env = std::min(1.f, v.env + v.atkStep);
                // de-click at the slice end (not when looping)
                const double toEnd = v.reverse ? (v.pos - v.a) / v.inc : (v.b - 1 - v.pos) / v.inc;
                float g = v.env * v.vel; if (!(v.loop && !v.released) && toEnd < fadeLen) g *= (float)(toEnd / fadeLen);
                L[i] += l * g; R[i] += r * g;
                v.pos += v.reverse ? -v.inc : v.inc;
            }
        }
    }

    void applyFx(float* L, float* R, int n)
    {
        const int ft = (int)std::lround(param(pFiltType));
        const float drive = param(pDrive) / 100.f; const int crush = (int)std::lround(param(pCrush)); const int lofi = (int)std::lround(param(pLofi));
        const float vol = dbToGain(param(pVolume));
        if (volSm_ < 0) volSm_ = vol;
        // TPT state-variable filter coefficients (per block)
        const float fc = std::min((float)(sr_ * 0.45), std::max(20.f, param(pCutoff)));
        const float g = std::tan(3.14159265f * fc / (float)sr_), k = 2.f - 1.9f * (param(pReso) / 100.f);
        const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        static const float bitsTab[6] = {0, 12, 10, 8, 6, 4};
        const float q = crush > 0 ? std::pow(2.f, bitsTab[crush] - 1) : 0.f;
        static const float rates[6] = {0, 26000, 22050, 16000, 11025, 8000};
        const double holdInc = lofi > 0 ? rates[lofi] / sr_ : 2.0;
        const float pre = 1.f + drive * 8.f, post = 1.f / (0.6f + 0.4f * pre);
        for (int i = 0; i < n; ++i) {
            float l = L[i], r = R[i];
            if (ft > 0) {
                float v3 = l - ic2L_, v1 = a1 * ic1L_ + a2 * v3, v2 = ic2L_ + a2 * ic1L_ + a3 * v3; ic1L_ = 2 * v1 - ic1L_; ic2L_ = 2 * v2 - ic2L_;
                l = ft == 1 ? v2 : ft == 2 ? l - k * v1 - v2 : v1;
                v3 = r - ic2R_; v1 = a1 * ic1R_ + a2 * v3; v2 = ic2R_ + a2 * ic1R_ + a3 * v3; ic1R_ = 2 * v1 - ic1R_; ic2R_ = 2 * v2 - ic2R_;
                r = ft == 1 ? v2 : ft == 2 ? r - k * v1 - v2 : v1;
            }
            if (drive > 0.001f) {
                auto sat = [](float x) { x = std::max(-3.f, std::min(3.f, x)); return x * (27.f + x * x) / (27.f + 9.f * x * x); };
                l = sat(l * pre) * post; r = sat(r * pre) * post;
            }
            if (q > 0) { l = std::round(l * q) / q; r = std::round(r * q) / q; }
            if (lofi > 0) { holdPhase_ += holdInc; if (holdPhase_ >= 1.0) { holdPhase_ -= std::floor(holdPhase_); holdL_ = l; holdR_ = r; } l = holdL_; r = holdR_; }
            volSm_ += (vol - volSm_) * 0.002f;
            L[i] = l * volSm_; R[i] = r * volSm_;
        }
    }

    // ---- loader thread -------------------------------------------------------------------
    void rescan()
    {
        std::vector<std::string> list;
        for (const auto& dir : folders_) listWavs(dir, list);
        std::sort(list.begin(), list.end(), [](const std::string& a, const std::string& b) { return lower(baseName(a)) < lower(baseName(b)); });
        list.erase(std::unique(list.begin(), list.end()), list.end());
        if (list.size() > 127) list.resize(127);
        std::lock_guard<std::mutex> lk(listMu_); files_ = list;
    }
    static std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }

    static void listWavs(const std::string& dir, std::vector<std::string>& out)
    {
#if defined(_WIN32)
        int wn = MultiByteToWideChar(CP_UTF8, 0, (dir + "\\*").c_str(), -1, nullptr, 0);
        std::wstring w((size_t)wn, 0); MultiByteToWideChar(CP_UTF8, 0, (dir + "\\*").c_str(), -1, &w[0], wn);
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(w.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            int n = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, nullptr, 0, nullptr, nullptr);
            std::string name((size_t)std::max(0, n - 1), 0); WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, &name[0], n, nullptr, nullptr);
            std::string lo = lower(name); if (lo.size() > 4 && lo.compare(lo.size() - 4, 4, ".wav") == 0 && name[0] != '.') out.push_back(dir + "\\" + name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
#else
        DIR* d = opendir(dir.c_str()); if (!d) return;
        while (dirent* e = readdir(d)) {
            std::string name = e->d_name; if (name.empty() || name[0] == '.') continue;
            std::string lo = lower(name); if (lo.size() <= 4 || lo.compare(lo.size() - 4, 4, ".wav") != 0) continue;
            struct stat st; std::string full = dir + "/" + name;
            if (stat(full.c_str(), &st) == 0 && S_ISREG(st.st_mode)) out.push_back(full);
        }
        closedir(d);
#endif
    }

    Snapshot* makeSnap(const std::shared_ptr<const Sample>& s)
    {
        auto* sn = new Snapshot(); sn->sample = s;
        const float ov = param(pBpm);
        sn->bpm = ov >= 40.f ? ov : (s->bpm > 0 ? s->bpm : 120.f);
        makeSlices(*s, (int)std::lround(param(pChopMode)), param(pSens), sn->bpm, *sn);
        numSlices_.store((int)sn->start.size());
        detBpm_.store(s->bpm); detKey_.store(s->keyRoot < 0 ? -1 : s->keyRoot + (s->keyMinor ? 12 : 0));
        return sn;
    }

    void publish(Snapshot* s)
    {
        Snapshot* old = cur_.exchange(s, std::memory_order_acq_rel);
        if (old) { retired_.push_back(old); retireStamp_.push_back(blockCount_.load()); }
    }

    void collect()
    {
        const uint64_t now = blockCount_.load(std::memory_order_acquire);
        Snapshot* used = inUse_.load(std::memory_order_acquire);
        for (size_t i = 0; i < retired_.size();) {
            if (retired_[i] != used && now >= retireStamp_[i] + 2) { delete retired_[i]; retired_.erase(retired_.begin() + (long)i); retireStamp_.erase(retireStamp_.begin() + (long)i); }
            else ++i;
        }
    }

    void loaderLoop()
    {
        int lastIdx = 0, lastMode = -1; float lastSens = -1, lastBpm = -1;
        while (run_.load()) {
            // a state restore names a file: find it and tell the wrapper which index it is
            std::string want; { std::lock_guard<std::mutex> lk(listMu_); want.swap(pendingName_); }
            if (!want.empty()) {
                rescan(); int found = -1;
                if (want == "Demo Loop 92") found = 0;
                else { std::lock_guard<std::mutex> lk(listMu_); for (size_t i = 0; i < files_.size(); ++i) if (baseName(files_[i]) == want) found = (int)i + 1; }
                if (found >= 0) { p_[pSample].store((float)found); publishIndex_.store(found); lastIdx = -1; }
            }
            const int idx = (int)std::lround(param(pSample));
            const int mode = (int)std::lround(param(pChopMode)); const float sens = param(pSens), bpm = param(pBpm);
            bool rebuild = false;
            if (idx != lastIdx) {
                rescan();
                std::shared_ptr<const Sample> next = demo_; std::string path;
                { std::lock_guard<std::mutex> lk(listMu_); if (idx > 0 && !files_.empty()) path = files_[std::min<size_t>((size_t)idx - 1, files_.size() - 1)]; }
                if (!path.empty()) {
                    auto s = std::make_shared<Sample>();
                    if (loadWavFile(path, *s)) { s->path = path; s->name = baseName(path); analyse(*s); next = s; }
                }
                loaded_ = next; lastIdx = idx; rebuild = true;
                std::lock_guard<std::mutex> lk(listMu_); loadedName_ = loaded_->name;
            }
            if (mode != lastMode || std::fabs(sens - lastSens) > 0.01f || std::fabs(bpm - lastBpm) > 0.01f) { lastMode = mode; lastSens = sens; lastBpm = bpm; rebuild = true; }
            if (rebuild) publish(makeSnap(loaded_));
            collect();
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }

    // ---- state ----
    std::atomic<float> p_[kNumParams];
    double sr_ = 44100.0;
    Voice voices_[kVoices]; uint64_t ageCounter_ = 0; const float choke_ = 0.995f;
    float ic1L_ = 0, ic2L_ = 0, ic1R_ = 0, ic2R_ = 0, holdL_ = 0, holdR_ = 0; double holdPhase_ = 1; float volSm_ = -1;
    // flip
    bool flipHeld_ = false, flipStepPending_ = false; int flipStep_ = 0; long flipBar_ = 0; long pendingK_ = -1, lastFiredStep_ = -1000, freeStepK_ = -1;
    double freeClock_ = 0;
    // snapshots
    std::atomic<Snapshot*> cur_{nullptr}; std::atomic<Snapshot*> inUse_{nullptr}; Snapshot* lastSnap_ = nullptr;
    std::atomic<uint64_t> blockCount_{0};
    std::vector<Snapshot*> retired_; std::vector<uint64_t> retireStamp_;
    // loader
    std::vector<std::string> folders_;
    mutable std::mutex listMu_; std::vector<std::string> files_; std::string loadedName_ = "Demo Loop 92", pendingName_;
    std::shared_ptr<const Sample> demo_, loaded_; int loadedIndex_ = 0;
    std::atomic<int> publishIndex_{-1}, numSlices_{16}, detKey_{-1}; std::atomic<float> detBpm_{0};
    std::atomic<bool> run_{false}; std::thread thread_;
};

} // namespace chop
#endif
