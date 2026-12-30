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
//     -> Recipes: the app's 2,100 chop recipes. While one is chosen it sets the cut, speed and swing, and the
//        Flip note plays its 16-step pattern. Recipe = Off brings everything back: no other setting is touched.
//     -> Hand edits: any of the 16 steps can be changed by hand on top of the Flip or recipe (chop, pitch, repeats,
//        backwards), and the pattern can run without the note: Play Flip, or Play With MPC
//     -> Chop edits: each chop's start can be moved by hand; the chop before it ends where it now starts
//     -> FX: state-variable filter (LP/HP/BP), drive, bit crush, lo-fi sample rate, volume.
//
// The engine knows nothing about the plugin format. A wrapper declares the parameters from
// kParams[], forwards values with setParam(), and calls process() with MIDI and transport.
// Realtime rules: process() never allocates, locks or does I/O. All file work, analysis and
// allocation happen on the loader thread.

#ifndef CHOP_ENGINE_H
#define CHOP_ENGINE_H

#include "chop_recipes.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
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
    pFlip, pFlipSeed, pFlipNote, pSwing, pBpm,
    // 2.7
    pEditChop, pChopStart, pStartFine, pRecipePack, pRecipe, pSurprise, pSurpriseAll,
    // 2.8
    pPlayFlip, pWithMpc, kNumParams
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
        {"flip",     "Flip",       Kind::Choice,  0.f, 7.f, 1.f, "", {"Off","Straight","Reverse","Shuffle","Stutter","Half-time","Skip","Random"}},
        {"flipseed", "Flip Seed",  Kind::Int,     1.f, 99.f, 7.f, "", {}},
        {"flipnote", "Flip Note",  Kind::Int,     0.f, 127.f, 24.f, "", {}},
        {"swing",    "Swing",      Kind::Float,  50.f, 75.f, 50.f, "%", {}, false, 0},
        {"bpm",      "BPM",        Kind::Float,   0.f, 200.f, 0.f, "", {}, false, 1},
        {"editchop", "Edit Chop",  Kind::Int,     0.f, 128.f, 0.f, "", {}},                    // 0 = the last pad played
        {"chopstart","Chop Start", Kind::Float, -100.f, 100.f, 0.f, "", {}, false, 1},        // % of a chop; shown as a time
        {"startfine","Start Fine", Kind::Float,  -50.f,  50.f, 0.f, "ms", {}, false, 1},
        {"recipepack","Recipe Pack",Kind::Choice, 0.f, (float)(recipes::kNumPacks - 1), 0.f, "",
                     std::vector<const char*>(recipes::kPacks, recipes::kPacks + recipes::kNumPacks)},
        {"recipe",   "Recipe",     Kind::Int,     0.f, (float)recipes::kPerPack, 0.f, "", {}},  // 0 = Off
        {"surprise", "Surprise Me",Kind::Bool,    0.f, 1.f, 0.f, "", {}},                       // buttons: spring back to Off
        {"surpriseall","Surprise All",Kind::Bool, 0.f, 1.f, 0.f, "", {}},
        {"playflip", "Play Flip",  Kind::Bool,    0.f, 1.f, 0.f, "", {}},                       // plays now; goes out when the MPC stops
        {"withmpc",  "With MPC",   Kind::Bool,    0.f, 1.f, 0.f, "", {}},                       // plays whenever the MPC plays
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
    std::vector<uint8_t> peaks;  // kPeaks loudnesses along the sample, 0..255, for the picture
    static constexpr int kPeaks = 2048;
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

inline void measurePeaks(Sample& s)
{
    const size_t n = s.frames(), P = Sample::kPeaks; std::vector<float> v(P, 0.f); float top = 1e-6f;
    for (size_t k = 0; k < P; ++k) {
        for (size_t i = n * k / P, e = std::min(n, std::max(i + 1, n * (k + 1) / P)); i < e; ++i) v[k] = std::max(v[k], std::max(std::fabs(s.L[i]), std::fabs(s.R[i])));
        top = std::max(top, v[k]);
    }
    s.peaks.resize(P); for (size_t k = 0; k < P; ++k) s.peaks[k] = (uint8_t)std::lround(v[k] / top * 255.f);
}

// Onsets, BPM and key. Runs on the loader thread.
inline void analyse(Sample& s)
{
    measurePeaks(s);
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
struct Cooked {                          // a recipe worked out for one set of slices
    bool on = false;
    float speed = 0.f, swing = 0.f;      // semitones; 0 .. 0.25 of a 16th pair
    int step[16], pitch[16], ratchet[16];   // slice (-1 = rest), semitones, hits in the step
    std::vector<uint8_t> rev;            // slices it plays backwards
    std::vector<int8_t> lock;            // semitones that bring an out-of-key chop into the sample's key (empty = none)
};

struct Step { int slice = -1, pitch = 0, reps = 1; bool rev = false; };   // slice -1 = rest
struct HandStep { bool on = false; Step s; };                               // a step changed by hand

struct Snapshot {
    std::shared_ptr<const Sample> sample;
    std::vector<uint32_t> start, end;    // slice i = [start[i], end[i])
    std::vector<uint32_t> autoStart;     // where the cut put them, before chop edits
    float bpm = 120.f;                   // detected or overridden
    Cooked recipe;
    HandStep hand[16]; bool anyHand = false;
};

// How to cut: one of the Chop Mode choices, or what a recipe asks for.
struct CutSpec { int kind = 0; int count = 16; float sens = 50.f; double beats = 1.0; };   // kind 0 equal, 1 transients, 2 beat grid

inline CutSpec cutForMode(int mode, float sens)
{
    CutSpec c;
    switch (mode) {
        case 0: c.count = 16; break;
        case 1: c.count = 32; break;
        case 2: c.count = 8; break;
        case 3: c.kind = 1; c.sens = sens; break;
        default: c.kind = 2; c.beats = mode == 4 ? 1.0 : mode == 5 ? 0.5 : 4.0; break;
    }
    return c;
}
inline CutSpec cutForRecipe(const recipes::Recipe& r)
{
    CutSpec c;
    switch (r.cut) {
        case recipes::kCut_16: c.count = 16; break;
        case recipes::kCut_32: c.count = 32; break;
        case recipes::kCut_trans: c.kind = 1; c.sens = (float)r.sens; break;
        case recipes::kCut_time4: c.kind = 2; c.beats = 4.0; break;
        case recipes::kCut_time2: c.kind = 2; c.beats = 2.0; break;
        case recipes::kCut_time1: c.kind = 2; c.beats = 1.0; break;
        case recipes::kCut_time0_5: c.kind = 2; c.beats = 0.5; break;
        default: c.kind = 2; c.beats = 0.25; break;
    }
    return c;
}

inline void makeSlices(const Sample& s, const CutSpec& cut, float bpm, Snapshot& out)
{
    const uint32_t n = (uint32_t)s.frames();
    std::vector<uint32_t> st;
    if (cut.kind == 0) for (int i = 0; i < cut.count; ++i) st.push_back((uint32_t)((uint64_t)n * (uint32_t)i / (uint32_t)cut.count));
    else if (cut.kind == 1) {   // transients: sensitivity 0..100 -> strength threshold 0.5 .. 0.02
        const float thr = 0.5f * std::pow(0.04f, cut.sens / 100.f);
        st.push_back(0);
        for (size_t i = 0; i < s.onsets.size(); ++i)
            if (s.onsetStrength[i] >= thr && s.onsets[i] > (uint32_t)(0.03 * s.sr)) st.push_back(s.onsets[i]);
        if (st.size() > 64) {   // keep the 64 strongest
            std::vector<std::pair<float, uint32_t>> v;
            for (size_t i = 0; i < s.onsets.size(); ++i) if (s.onsetStrength[i] >= thr && s.onsets[i] > (uint32_t)(0.03 * s.sr)) v.push_back({s.onsetStrength[i], s.onsets[i]});
            std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
            st.assign(1, 0); for (size_t i = 0; i < 63; ++i) st.push_back(v[i].second);
        }
    } else {   // beat grids
        const double len = cut.beats * 60.0 / std::max(40.f, bpm) * s.sr;
        for (double p = 0; p < n - 0.25 * len && st.size() < 128; p += len) st.push_back((uint32_t)p);
    }
    std::sort(st.begin(), st.end()); st.erase(std::unique(st.begin(), st.end()), st.end());
    if (st.empty()) st.push_back(0);
    out.autoStart = out.start = st; out.end.resize(st.size());
    for (size_t i = 0; i < st.size(); ++i) out.end[i] = i + 1 < st.size() ? st[i + 1] : n;
}

// ---- chop edits -------------------------------------------------------------------------------
// "move" slides a chop's start: -100 % = where the chop before it starts, +100 % = where the next one starts
// (both as cut). "fine" adds milliseconds. A start never passes the chops either side.
struct ChopEdit { float move = 0.f, fine = 0.f; };
struct EditRange { double cut = 0, prev = 0, next = 0, lo = 0, sr = 44100; };   // frames

inline double editedStart(const EditRange& r, float move, float fine)
{
    const double gap = 0.005 * r.sr;
    double p = r.cut + (move >= 0 ? (r.next - r.cut) : (r.cut - r.prev)) * move / 100.0 + fine * 0.001 * r.sr;
    return std::max(r.lo, std::min(std::max(r.next - gap, r.cut), p));
}
// The move that puts the start at "frame" (used when a time is typed in).
inline float moveForStart(const EditRange& r, double frame, float fine)
{
    const double d = frame - fine * 0.001 * r.sr - r.cut, span = d >= 0 ? r.next - r.cut : r.cut - r.prev;
    return span > 0 ? (float)std::max(-100.0, std::min(100.0, d / span * 100.0)) : 0.f;
}
inline EditRange editRange(const Snapshot& s, int i)
{
    EditRange r; const size_t k = (size_t)i, n = s.autoStart.size();
    r.sr = s.sample->sr; r.cut = s.autoStart[k]; r.prev = k ? s.autoStart[k - 1] : 0;
    r.next = k + 1 < n ? s.autoStart[k + 1] : (double)s.sample->frames();
    r.lo = k ? std::min(r.cut, s.start[k - 1] + 0.005 * r.sr) : 0;
    return r;
}
inline void applyEdits(Snapshot& s, const std::map<int, ChopEdit>& edits)
{
    const size_t n = s.start.size();
    for (size_t i = 0; i < n; ++i) {   // left to right: a chop stops at the edited start of the one before it
        auto e = edits.find((int)i);
        const ChopEdit ed = e == edits.end() ? ChopEdit() : e->second;
        s.start[i] = (uint32_t)std::llround(editedStart(editRange(s, (int)i), ed.move, ed.fine));
        if (i) s.end[i - 1] = s.start[i];
    }
}

// ---- cooking a recipe (the same steps, random numbers and results as cook() in web/recipes.js) ----------------
struct RecipeRng {
    uint32_t a;
    double next()
    {
        a += 0x6D2B79F5u; uint32_t t = a;
        t = (t ^ (t >> 15)) * (t | 1u);
        t ^= t + (t ^ (t >> 7)) * (t | 61u);
        return (double)(t ^ (t >> 14)) / 4294967296.0;
    }
};

inline void cookRecipe(const recipes::Recipe& rc, int numSlices, bool minorKey, Cooked& out)
{
    using namespace recipes;
    const int n = std::min(16, numSlices);
    out.on = n > 0; out.speed = rc.speed; out.swing = (rc.swing - 50) / 100.f;
    out.rev.assign((size_t)numSlices, 0); out.lock.clear();
    for (int i = 0; i < 16; ++i) { out.step[i] = -1; out.pitch[i] = 0; out.ratchet[i] = 1; }
    if (n <= 0) return;
    RecipeRng r{rc.seed};
    if (rc.rev && n > 1) {
        if (rc.rev == 1) out.rev[(size_t)(r.next() * n)] = 1;
        else for (int i = 0; i < n; ++i) if (r.next() < 0.3) out.rev[(size_t)i] = 1;
    }
    int hits[16], nh = 0; const char* mask = kRhythms[rc.rhythm];
    for (int i = 0; i < 16; ++i) if (mask[i] == 'x') hits[nh++] = i;
    int sh[16]; for (int i = 0; i < n; ++i) sh[i] = i;
    for (int i = n - 1; i > 0; --i) std::swap(sh[i], sh[(int)(r.next() * (i + 1))]);
    int pt = rc.pitch;
    if (pt == kPit_arpMaj && minorKey) pt = kPit_arpMin; else if (pt == kPit_arpMin && !minorKey) pt = kPit_arpMaj;
    else if (pt == kPit_chipMaj && minorKey) pt = kPit_chip;
    for (int k = 0; k < nh; ++k) {
        const int s = hits[k]; int c = k % n;
        switch (rc.order) {
            case kOrd_time: c = std::min(n - 1, s * n / 16); break;
            case kOrd_call: c = k % 4 == 2 ? std::min(n - 1, 1 + k / 4) : 0; break;
            case kOrd_shuffle: c = sh[k % n]; break;
            case kOrd_skip: c = k * 3 % n; break;
            case kOrd_hold: c = k / 4 % n; break;
            case kOrd_pingpong: { const int per = std::max(1, 2 * n - 2), q = k % per; c = q < n ? q : per - q; break; }
            default: break;   // pairs: in order
        }
        out.step[s] = c; out.pitch[s] = kPitches[pt].v[k % kPitches[pt].n];
    }
    if (rc.ratchet == 1) { for (int i = 12; i < 16; ++i) if (out.step[i] >= 0) out.ratchet[i] = rc.ratN; }
    else if (rc.ratchet == 2) for (int k = 0; k < nh; ++k) if (r.next() < 0.2) out.ratchet[hits[k]] = rc.ratN;
}

// Strongest pitch class of a stretch of the sample, or -1.
inline int chopNote(const Sample& s, uint32_t a, uint32_t b)
{
    const size_t N = 4096; const uint32_t n = (uint32_t)s.frames(); b = std::min(b, n);
    if (b <= a + 256) return -1;
    double chroma[12] = {0}; std::vector<std::complex<float>> f(N);
    const size_t len = b - a, hops = len > N ? std::min<size_t>(3, len / N) : 1;
    for (size_t h = 0; h < hops; ++h) {
        const size_t o = a + (hops > 1 ? (len - N) * h / (hops - 1) : 0), m = std::min(N, b - o);
        for (size_t i = 0; i < N; ++i) f[i] = i < m ? std::complex<float>(0.5f * (s.L[o + i] + s.R[o + i]) * (0.5f - 0.5f * std::cos(6.2831853f * i / (m - 1))), 0.f) : std::complex<float>(0.f, 0.f);
        fft(f);
        for (size_t k = 1; k < N / 2; ++k) {
            const double hz = k * s.sr / N; if (hz < 120 || hz > 2000) continue;
            chroma[((int)std::lround(69 + 12 * std::log2(hz / 440.0)) % 12 + 12) % 12] += std::abs(f[k]);
        }
    }
    int best = 0; for (int i = 1; i < 12; ++i) if (chroma[i] > chroma[best]) best = i;
    return chroma[best] > 1e-3 ? best : -1;
}
// 0 when the note is in the key, else the semitone up or down that puts it there.
inline int intoKey(int note, int keyRoot, bool minor)
{
    if (note < 0 || keyRoot < 0) return 0;
    static const bool scale[12] = {true,false,true,false,true,true,false,true,false,true,false,true};
    const int d = ((note - (minor ? keyRoot + 3 : keyRoot)) % 12 + 12) % 12;
    return scale[d] ? 0 : scale[(d + 1) % 12] ? 1 : -1;
}

inline std::string recipeName(int pack, int recipe)   // recipe 1..100
{
    const int i = std::max(0, std::min(recipes::kPerPack - 1, recipe - 1));
    pack = std::max(0, std::min(recipes::kNumPacks - 1, pack));
    return std::string(recipes::kAdj[pack][i % 10]) + " " + recipes::kNouns[i / 10];
}
inline std::string padName(int chop)   // 0 -> A01
{
    char b[16]; std::snprintf(b, sizeof b, "%c%02d", 'A' + (chop / 16) % 8, chop % 16 + 1); return b;
}

// What one of the 16 steps plays: the recipe or the Flip, unless the step was changed by hand.
inline Step planStep(const Snapshot& sn, int flip, uint32_t seed, int i, long bar)
{
    Step st; const int all = (int)sn.start.size(), ns = std::min(16, all); i &= 15;
    if (ns <= 0) return st;
    if (sn.hand[i].on) { st = sn.hand[i].s; if (st.slice >= all) st.slice %= all; return st; }
    if (sn.recipe.on) {
        if (sn.recipe.step[i] < all) st.slice = sn.recipe.step[i];
        st.pitch = sn.recipe.pitch[i]; st.reps = std::max(1, sn.recipe.ratchet[i]); return st;
    }
    switch (flip) {
        case 1: st.slice = i % ns; break;
        case 2: st.slice = ns - 1 - (i % ns); break;
        case 3: { int perm[16]; for (int k = 0; k < 16; ++k) perm[k] = k;
                  for (int k = 15; k > 0; --k) { int j = (int)(hash32(seed * 977u + (uint32_t)k) % (uint32_t)(k + 1)); std::swap(perm[k], perm[j]); }
                  st.slice = perm[i] % ns; break; }
        case 4: st.slice = i >= 12 ? 12 % ns : (i - (i % 2)) % ns; break;
        case 5: if (i % 2 == 0) { st.slice = (i / 2) % ns; st.pitch = -12; } break;
        case 6: if (i == 0 || (hash32(seed * 31u + (uint32_t)i) % 100u) > 30u) st.slice = i % ns; break;
        case 7: st.slice = (int)(hash32(seed * 7919u + (uint32_t)(bar * 16 + i)) % (uint32_t)ns); break;
        default: break;
    }
    return st;
}

inline std::string recipeTags(const recipes::Recipe& r)   // at most 31 characters
{
    static const char* const cut[8] = {"16 chops", "32 chops", "Hits", "Bars", "1/2 bars", "Beats", "1/8 beats", "1/16 beats"};
    std::string t = cut[r.cut]; char b[24];
    if (r.speed) { std::snprintf(b, sizeof b, ", %+d st", r.speed); t += b; }
    if (r.swing > 52) { std::snprintf(b, sizeof b, ", swing %d%%", r.swing); t += b; }
    return t;
}

// ---------------------------------------------------------------------------------------------
// The picture: everything the MPC's pages show, as small whole numbers. Made by the loader thread, read by the wrapper.
// ---------------------------------------------------------------------------------------------
struct PictureNumbers {
    static constexpr int kCols = 64, kRows = 5, kFiles = 12, kCells = 8;
    // the loop: each column holds two bars (10 heights each), a colour frame and the number of the chop that starts there
    int bar[kCols] = {}, tint[kCols] = {}, num[kCols] = {};
    // the 16 steps: chop 1..128 (0 = rest), 4 x two bars (8 heights each), pitch + 24, marks = repeats-1 | backwards*4 | by hand*8
    int chop[16] = {}, stepBar[16][4] = {}, pitch[16] = {}, mark[16] = {};
    int pad[16] = {}, selPad = 0;            // the bank's pads: chop number (0 = none); the picked one 1..16
    int flipLit = 0, cutLit = 0;             // which Flip and which Chop Mode is in use, 1.. (0 = a recipe's)
    int packLit = 0, rowLit = 0, cell[kRows][kCells] = {};   // recipes: two steps per cell, 0 = rest, 1..6 = the chop's colour
    int fileLit = 0;
};
struct Picture : PictureNumbers {
    std::string title, tempo, key, flipName, chops, picked, rowName[kRows], rowTags[kRows], recipePage, file[kFiles], filePage;
    bool same(const Picture& o) const
    {
        return !std::memcmp(static_cast<const PictureNumbers*>(this), static_cast<const PictureNumbers*>(&o), sizeof(PictureNumbers))
            && title == o.title && tempo == o.tempo && key == o.key && flipName == o.flipName && chops == o.chops && picked == o.picked
            && std::equal(rowName, rowName + kRows, o.rowName) && std::equal(rowTags, rowTags + kRows, o.rowTags) && recipePage == o.recipePage
            && std::equal(file, file + kFiles, o.file) && filePage == o.filePage;
    }
};
enum Tap { tapStep, tapWave, tapPad, tapFlip, tapCut, tapPack, tapRow, tapFile, tapDo, kNumTaps };
enum Do { doNone, doNewFlip, doBack, doClear, doSurprise, doSurpriseAll, doRecipeOff, doRowsUp, doRowsDown, doFilesUp, doFilesDown, doRefresh,
          doHalfBpm, doDoubleBpm, doNudge /* x8 */, kNumDos = doNudge + 8 };
enum Tool { toolPlace, toolRepeat, toolPitch, toolReverse };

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
        publish(makeSnap(demo)); syncEdits(true);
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
        ic1L_ = ic2L_ = ic1R_ = ic2R_ = 0; holdL_ = holdR_ = 0; holdPhase_ = 1; flipHeld_ = flipNoteOn_ = latch_ = false; ratLeft_ = 0; volSm_ = -1;
    }

    // --- the MPC's pages ---
    // A finger on something: queued here, done by the loader thread. what = a Tap, k counts from 1.
    void tap(int what, int k) { std::lock_guard<std::mutex> lk(tapMu_); if (taps_.size() < 32) taps_.push_back({what, k}); }
    void dropTaps() { std::lock_guard<std::mutex> lk(tapMu_); taps_.clear(); }
    void setTool(int t) { tool_.store(t); }
    void enablePicture() { wantPicture_ = true; }        // before start()
    bool picture(Picture& out, uint32_t& version) const  // true when it changed since "version"
    {
        std::lock_guard<std::mutex> lk(picMu_); if (version == picVersion_) return false;
        version = picVersion_; out = pic_; return true;
    }
    int nowStep() const { return viewStep_.load(std::memory_order_relaxed); }   // 0 = not playing, 1..16
    int nowSpot() const { return viewSpot_.load(std::memory_order_relaxed); }   // where in the loop, 0 = silent, 1..64
    int nowChop() const { return viewChop_.load(std::memory_order_relaxed); }   // the chop sounding, 0 = none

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

    // Called on the loader thread when the engine itself moves a parameter (another chop was selected, a recipe was
    // picked). The wrapper stores the value and tells the host. When the value is the one it already has, only the
    // parameter's text changed and the host should read it again. Set before start().
    void setPublisher(std::function<void(int, float)> f) { publishParam_ = std::move(f); }

    // --- value text and typed values for the 2.7 parameters (UI thread) ---
    std::string editChopText(float v) const
    {
        const int k = (int)std::lround(v);
        return k <= 0 ? "Last " + padName(editSel_.load()) : padName(std::min(k, std::max(1, numSlices())) - 1);
    }
    std::string chopStartText(float move) const
    {
        const EditRange r = shownRange(); char b[32];
        std::snprintf(b, sizeof b, "%.3f s", editedStart(r, move, param(pStartFine)) / r.sr); return b;
    }
    float moveForSeconds(double sec) const { const EditRange r = shownRange(); return moveForStart(r, sec * r.sr, param(pStartFine)); }
    std::string recipeText(float v) const
    {
        const int k = (int)std::lround(v);
        return k <= 0 ? "Off" : recipeName((int)std::lround(param(pRecipePack)), k);
    }
    bool recipeOn() const { return param(pRecipe) >= 0.5f; }

    // --- chop edits in saved projects: a small blob after the wrapper's own data ---
    void saveEdits(std::vector<uint8_t>& out) const
    {
        std::lock_guard<std::mutex> lk(listMu_);
        auto u16 = [&](size_t v) { out.push_back((uint8_t)v); out.push_back((uint8_t)(v >> 8)); };
        auto f32 = [&](float f) { uint32_t v; std::memcpy(&v, &f, 4); for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(v >> (8 * i))); };
        u16(edits_.size());
        for (const auto& c : edits_) {
            u16(c.first.size()); out.insert(out.end(), c.first.begin(), c.first.end());
            out.push_back((uint8_t)c.second.size());
            for (const auto& e : c.second) { out.push_back((uint8_t)e.first); f32(e.second.move); f32(e.second.fine); }
        }
        // 2.8: the steps changed by hand. 2.7 stops reading before this.
        if (std::none_of(hand_, hand_ + 16, [](const HandStep& h) { return h.on; })) return;
        out.push_back('H'); out.push_back(1);
        for (const HandStep& h : hand_) {
            out.push_back((uint8_t)((h.on ? 1 : 0) | (h.s.rev ? 2 : 0) | (h.s.reps << 2)));
            out.push_back((uint8_t)(h.s.slice < 0 ? 255 : h.s.slice)); out.push_back((uint8_t)(int8_t)h.s.pitch);
        }
    }
    // Always call this on a state load, with n = 0 when the project has no edits (made before 2.7).
    void loadEdits(const uint8_t* d, size_t n)
    {
        EditMap m; size_t p = 0; bool ok = true;
        auto u16 = [&]() -> size_t { if (p + 2 > n) { ok = false; return 0; } const size_t v = d[p] | ((size_t)d[p + 1] << 8); p += 2; return v; };
        auto f32 = [&]() { uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= (uint32_t)d[p + (size_t)i] << (8 * i); p += 4; float f; std::memcpy(&f, &v, 4); return f; };
        const size_t contexts = n ? u16() : 0; size_t read = 0;
        for (size_t c = 0; c < contexts && ok; ++c) {
            const size_t kl = u16(); if (!ok || p + kl + 1 > n) break;
            const std::string key(reinterpret_cast<const char*>(d + p), kl); p += kl;
            const size_t count = d[p++]; if (p + count * 9 > n) break; ++read;
            for (size_t i = 0; i < count; ++i) {
                const int chop = d[p++]; ChopEdit e; e.move = f32(); e.fine = f32();
                if (chop < 128 && std::isfinite(e.move) && std::isfinite(e.fine))
                    m[key][chop] = {std::max(-100.f, std::min(100.f, e.move)), std::max(-50.f, std::min(50.f, e.fine))};
            }
        }
        HandStep hs[16];
        if (ok && read == contexts && p + 50 <= n && d[p] == 'H' && d[p + 1] == 1)
            for (int i = 0; i < 16; ++i) {
                const uint8_t* q = d + p + 2 + i * 3; HandStep& h = hs[i];
                h.on = q[0] & 1; h.s.rev = (q[0] & 2) != 0; h.s.reps = std::max(1, std::min(4, q[0] >> 2));
                h.s.slice = q[1] < 128 ? q[1] : -1; h.s.pitch = std::max(-24, std::min(24, (int)(int8_t)q[2]));
            }
        std::lock_guard<std::mutex> lk(listMu_); edits_ = std::move(m); editsLoaded_ = true;
        std::copy(hs, hs + 16, hand_); stateLoaded_ = true;
    }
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
        const Cooked* rc = snap && snap->recipe.on ? &snap->recipe : nullptr;
        const int flip = rc ? kFlipRecipe : (int)std::lround(param(pFlip)), flipNote = (int)std::lround(param(pFlipNote));
        const bool pattern = flip > 0 || (snap && snap->anyHand);
        flipOn_ = pattern;
        {   // Play Flip and With MPC hold the pattern without the note
            if (tr.playing && !hostPlaying_) lastFiredStep_ = -1000;
            if (param(pPlayFlip) < 0.5f) playEnded_ = false;
            else if (!tr.playing && hostPlaying_) { playEnded_ = true; stopPlay_.store(true, std::memory_order_release); }
            const bool latch = pattern && ((param(pPlayFlip) >= 0.5f && !playEnded_) || (tr.playing && param(pWithMpc) >= 0.5f));
            if (latch != latch_) {
                latch_ = latch;
                if (!flipNoteOn_) { if (latch) startFlip(); else endFlip(); }
            }
            flipHeld_ = flipNoteOn_ || latch_;
        }
        hostPlaying_ = tr.playing;
        float semis = param(pPitch) + (rc ? rc->speed : 0.f);
        const int kl = (int)std::lround(param(pKeyLock));
        if (kl > 0 && snap && snap->sample->keyRoot >= 0) { int d = ((kl - 1) - snap->sample->keyRoot + 12) % 12; if (d > 6) d -= 12; semis += (float)d; }
        const double rate = std::pow(2.0, semis / 12.0) * (snap ? snap->sample->sr : sr_) / sr_;
        const float atk = std::max(0.0005f, param(pAttack) / 1000.f), rel = std::max(0.005f, param(pRelease) / 1000.f);
        const float velSens = param(pVelSens) / 100.f;
        const double bpm = tr.tempoValid && tr.bpm > 20 ? tr.bpm : (snap ? snap->bpm : 120.0);

        const int aud = audition_.exchange(-1, std::memory_order_acq_rel);   // hear a chop whose start was just moved
        if (aud >= 0 && snap && !tr.playing && aud < (int)snap->start.size()) trigger(snap, aud, -1, false, 0, mono, rev, rate, atk, 0.8f);
        const int hit = tapPlay_.exchange(-1, std::memory_order_acq_rel);      // a chop or pad touched on the screen
        if (hit >= 0 && snap && hit < (int)snap->start.size()) trigger(snap, hit, -1, false, 0, mono, rev, rate, atk, 0.8f);

        int ev = 0, pos = 0;
        while (pos < frames) {
            // events at this position
            while (ev < nMidi && midi[ev].offset <= pos) { handleMidi(midi[ev], snap, mode, mono, rev, bank, base, flipNote, rate, atk, velSens); ++ev; }
            int next = frames; if (ev < nMidi) next = std::max(pos + 1, std::min(frames, midi[ev].offset));
            // flip step boundaries inside [pos, next)
            int seg = next;
            if (pattern && flipHeld_ && snap) {
                const int off = nextFlipStep(pos, seg, tr, bpm);
                if (off >= 0) { if (off > pos) seg = off; else { fireFlip(snap, flip, mono, rev, rate, atk, bpm); advanceFlip(tr, bpm); continue; } }
                if (ratLeft_ > 0) {   // the rest of a ratcheted step
                    if (ratWait_ < 1.0) { trigger(snap, std::min(ratSlice_, (int)snap->start.size() - 1), -1, true, 1, true, ratRev_, rate * ratPitch_, atk, 1.f); --ratLeft_; ratWait_ += ratEvery_; continue; }
                    seg = std::min(seg, pos + (int)std::min(ratWait_, 1e6));
                    ratWait_ -= seg - pos;
                }
            } else ratLeft_ = 0;
            renderVoices(outL, outR, pos, seg, snap, rel, mode);
            if (pattern && flipHeld_ && !(tr.playing && tr.ppqValid)) freeClock_ += (double)(seg - pos) * bpm / 60.0 / sr_ * 4.0;   // in 16ths
            pos = seg;
        }
        while (ev < nMidi) { handleMidi(midi[ev], snap, mode, mono, rev, bank, base, flipNote, rate, atk, velSens); ++ev; }
        applyFx(outL, outR, frames);
        if (!(pattern && flipHeld_)) viewStep_.store(0, std::memory_order_relaxed);
        const Voice* top = nullptr; for (const auto& v : voices_) if (v.active && !v.released && (!top || v.age > top->age)) top = &v;
        viewSpot_.store(top && snap ? 1 + std::max(0, std::min(63, (int)(top->pos * 64.0 / (double)snap->sample->frames()))) : 0, std::memory_order_relaxed);
        viewChop_.store(top ? top->slice + 1 : 0, std::memory_order_relaxed);
        blockCount_.fetch_add(1, std::memory_order_release);
    }

private:
    struct Voice {
        bool active = false; int note = -1, slice = 0; bool flip = false;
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

    void startFlip() { flipStepPending_ = true; freeClock_ = 0; flipStep_ = 0; flipBar_ = 0; pendingK_ = 0; freeStepK_ = -1; }
    void endFlip() { for (auto& v : voices_) if (v.active && v.flip) v.released = true; }

    void handleMidi(const MidiIn& m, Snapshot* snap, int mode, bool mono, bool rev, int bank, int base, int flipNote,
                    double rate, float atk, float velSens)
    {
        const uint8_t st = m.status & 0xF0;
        if (st == 0xB0 && (m.d1 == 123 || m.d1 == 120)) { for (auto& v : voices_) if (v.active) { v.released = true; if (m.d1 == 120) v.active = false; } flipNoteOn_ = false; flipHeld_ = latch_; return; }
        const bool on = st == 0x90 && m.d2 > 0, off = st == 0x80 || (st == 0x90 && m.d2 == 0);
        if (!on && !off) return;
        if (m.d1 == flipNote && flipOn_) {
            if (on) { flipNoteOn_ = flipHeld_ = true; startFlip(); }
            else { flipNoteOn_ = false; flipHeld_ = latch_; if (!latch_) endFlip(); }
            return;
        }
        if (off) { if (mode != 0) for (auto& v : voices_) if (v.active && !v.flip && v.note == m.d1) v.released = true; return; }
        if (!snap) return;
        const int idx = bank * 16 + (m.d1 - base);
        const int ns = (int)snap->start.size();
        if (idx < 0 || ns == 0) return;
        const float vel = (1.f - velSens) + velSens * (m.d2 / 127.f);
        if (!hostPlaying_) lastPad_.store(idx % ns, std::memory_order_relaxed);   // Edit Chop = Last follows pads you hit, not the sequence
        trigger(snap, idx % ns, m.d1, false, mode, mono, rev, rate, atk, vel);
    }

    void trigger(Snapshot* snap, int slice, int note, bool flip, int mode, bool mono, bool rev, double rate, float atk, float vel)
    {
        if (mono) for (auto& v : voices_) if (v.active && v.flip == flip) { v.released = true; v.relMul = std::min(v.relMul, choke_); }
        Voice* best = nullptr;
        for (auto& v : voices_) if (!v.active) { best = &v; break; }
        if (!best) { best = &voices_[0]; for (auto& v : voices_) if (v.age < best->age) best = &v; }
        Voice& v = *best;
        if ((size_t)slice < snap->recipe.rev.size() && snap->recipe.rev[(size_t)slice]) rev = !rev;
        if ((size_t)slice < snap->recipe.lock.size() && snap->recipe.lock[(size_t)slice]) rate *= std::pow(2.0, snap->recipe.lock[(size_t)slice] / 12.0);
        const Sample& s = *snap->sample;
        v.active = true; v.note = note; v.slice = slice; v.flip = flip; v.L = s.L.data(); v.R = s.R.data();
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
        // 0 .. 0.25; a recipe brings its own swing and the Swing knob adds to it
        const double sw = std::min(0.25f, (param(pSwing) - 50.f) / 100.f + (lastSnap_ && lastSnap_->recipe.on ? lastSnap_->recipe.swing : 0.f));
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

    void fireFlip(Snapshot* snap, int flip, bool mono, bool rev, double rate, float atk, double bpm)
    {
        (void)mono; ratLeft_ = 0;
        const Step st = planStep(*snap, flip == kFlipRecipe ? 0 : flip, (uint32_t)std::lround(param(pFlipSeed)), flipStep_, flipBar_);
        viewStep_.store((flipStep_ & 15) + 1, std::memory_order_relaxed); viewBar_.store(flipBar_, std::memory_order_relaxed);
        if (st.slice < 0) return;
        const double p = std::pow(2.0, st.pitch / 12.0); if (st.rev) rev = !rev;
        trigger(snap, st.slice, -1, true, 1, true, rev, rate * p, atk, 1.f);
        if (st.reps > 1) { ratLeft_ = st.reps - 1; ratSlice_ = st.slice; ratPitch_ = p; ratRev_ = rev; ratEvery_ = ratWait_ = sr_ * 15.0 / std::max(20.0, bpm) / st.reps; }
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

    const recipes::Recipe* chosenRecipe() const
    {
        const int k = (int)std::lround(param(pRecipe)); if (k <= 0) return nullptr;
        const int pack = std::max(0, std::min(recipes::kNumPacks - 1, (int)std::lround(param(pRecipePack))));
        return &recipes::kAll[pack * recipes::kPerPack + std::min(k, recipes::kPerPack) - 1];
    }

    Snapshot* makeSnap(const std::shared_ptr<const Sample>& s)
    {
        auto* sn = new Snapshot(); sn->sample = s;
        const float ov = param(pBpm);
        sn->bpm = ov >= 40.f ? ov : (s->bpm > 0 ? s->bpm : 120.f);
        const recipes::Recipe* rc = chosenRecipe();
        const CutSpec cut = rc ? cutForRecipe(*rc) : cutForMode((int)std::lround(param(pChopMode)), param(pSens));
        makeSlices(*s, cut, sn->bpm, *sn);
        // Edits belong to one sample cut one way: change the cut and they wait, change it back and they return.
        char k[64];
        if (cut.kind == 0) std::snprintf(k, sizeof k, "|e%d", cut.count);
        else if (cut.kind == 1) std::snprintf(k, sizeof k, "|t%.1f", (double)cut.sens);
        else std::snprintf(k, sizeof k, "|b%.2f@%.2f", cut.beats, (double)sn->bpm);
        editKey_ = s->name + k;
        {
            std::lock_guard<std::mutex> lk(listMu_); auto e = edits_.find(editKey_);
            if (e != edits_.end()) applyEdits(*sn, e->second);
            for (int i = 0; i < 16; ++i) { sn->hand[i] = hand_[i]; sn->anyHand |= hand_[i].on; }
        }
        if (rc) {
            cookRecipe(*rc, (int)sn->start.size(), s->keyMinor, sn->recipe);
            if (rc->lock && s->keyRoot >= 0) {
                const size_t ns = sn->autoStart.size();   // read once per cut, so moving a start stays quick on an MPC
                if (lockFor_ != editKey_ || lockSample_ != s || lock_.size() != ns) {
                    lock_.resize(ns); lockFor_ = editKey_; lockSample_ = s;
                    for (size_t i = 0; i < ns; ++i)
                        lock_[i] = (int8_t)intoKey(chopNote(*s, sn->autoStart[i], i + 1 < ns ? sn->autoStart[i + 1] : (uint32_t)s->frames()), s->keyRoot, s->keyMinor);
                }
                sn->recipe.lock = lock_;
            }
        }
        numSlices_.store((int)sn->start.size());
        detBpm_.store(s->bpm); detKey_.store(s->keyRoot < 0 ? -1 : s->keyRoot + (s->keyMinor ? 12 : 0));
        return sn;
    }

    EditRange shownRange() const { std::lock_guard<std::mutex> lk(listMu_); return shown_; }

    void tellHost(int i, float v)   // loader thread, never with listMu_ held: the host may ask for value text
    {
        p_[i].store(v, std::memory_order_relaxed);
        if (publishParam_) publishParam_(i, v);
    }

    // Surprise Me / Surprise All: pick a recipe other than the current one, then let the button spring back.
    void rollRecipe()
    {
        const bool all = param(pSurpriseAll) >= 0.5f; if (!all && param(pSurprise) < 0.5f) return;
        roll(all, (int)std::lround(param(pRecipePack)));
        tellHost(pSurprise, 0.f); tellHost(pSurpriseAll, 0.f);
    }
    void roll(bool all, int pack)
    {
        const int cur = (int)std::lround(param(pRecipe));
        const int count = all ? recipes::kNumPacks * recipes::kPerPack : recipes::kPerPack;
        const int now = cur <= 0 ? -1 : (all ? pack * recipes::kPerPack : 0) + cur - 1;
        int pick = (int)(dice() % (uint32_t)count); if (pick == now) pick = (pick + 1) % count;
        setRecipe(all ? pick / recipes::kPerPack : pack, pick % recipes::kPerPack + 1);
    }
    void setRecipe(int pack, int recipe)   // recipe 1..100, 0 = Off
    {
        if ((int)std::lround(param(pRecipePack)) != pack) tellHost(pRecipePack, (float)pack);
        tellHost(pRecipe, (float)recipe);
    }
    uint32_t dice() { return dice_ = hash32(dice_ + 0x9E3779B9u + (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count()); }

    // ---- the MPC's pages: taps, going back, and the picture ----
    #include "chop_pages.inl"

    // Chop Start and Start Fine always show the selected chop. A value that differs from what was last shown is a
    // move by the user (or automation). Returns true when the slices have to be rebuilt.
    bool syncEdits(bool rebuilt)
    {
        bool changed = false; const float mv = param(pChopStart), fi = param(pStartFine);
        const int ns = std::max(1, numSlices());
        const int want = (int)std::lround(param(pEditChop)), sel = std::max(0, std::min(ns, want > 0 ? want : lastPad_.load() + 1) - 1);
        ChopEdit cur; bool loaded;
        {
            std::lock_guard<std::mutex> lk(listMu_);
            loaded = editsLoaded_; editsLoaded_ = false;
            if (!loaded && !rebuilt && (std::fabs(mv - shownMove_) > 0.002f || std::fabs(fi - shownFine_) > 0.002f)) {
                auto& e = edits_[editKey_];   // belongs to the chop that was on show
                if (std::fabs(mv) < 0.05f && std::fabs(fi) < 0.05f) e.erase(editSel_.load()); else e[editSel_.load()] = {mv, fi};
                if (e.empty()) edits_.erase(editKey_);
                shownMove_ = mv; shownFine_ = fi; changed = true;
            }
            auto c = edits_.find(editKey_); if (c != edits_.end()) { auto e = c->second.find(sel); if (e != c->second.end()) cur = e->second; }
        }
        const bool fineMoved = changed && std::fabs(fi - fineText_) > 0.002f; fineText_ = fi;
        if (changed) { auditionChop_ = editSel_.load(); auditionDirty_ = true; lastEdit_ = std::chrono::steady_clock::now(); }
        const bool moved = editSel_.exchange(sel) != sel;
        if (moved || loaded || rebuilt) {
            double before, after;
            {
                Snapshot* sn = cur_.load();   // only this thread replaces or frees it
                std::lock_guard<std::mutex> lk(listMu_); before = editedStart(shown_, shownMove_, shownFine_) / shown_.sr;
                if (sel < (int)sn->start.size()) shown_ = editRange(*sn, sel);
                after = editedStart(shown_, cur.move, cur.fine) / shown_.sr;
            }
            const bool m = std::fabs(cur.move - mv) > 0.002f, f = std::fabs(cur.fine - fi) > 0.002f;
            shownMove_ = cur.move; shownFine_ = fineText_ = cur.fine;
            if (f) tellHost(pStartFine, cur.fine);
            if (m || std::fabs(before - after) > 0.0005) tellHost(pChopStart, cur.move);
            if (moved && want <= 0) tellHost(pEditChop, 0.f);   // same value, new text
        }
        else if (fineMoved) tellHost(pChopStart, mv);   // it shows the start with the fine move included
        return changed || loaded;
    }

    void auditionEdit()   // play the chop shortly after its start stops moving, and now and then while it moves
    {
        if (!auditionDirty_) return;
        using ms = std::chrono::milliseconds; const auto now = std::chrono::steady_clock::now();
        if (now - lastEdit_ < ms(60) && now - lastAudition_ < ms(180)) return;
        auditionDirty_ = false; lastAudition_ = now; audition_.store(auditionChop_, std::memory_order_release);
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
        int lastIdx = 0, lastMode = -1, lastRecipe = -1; float lastSens = -1, lastBpm = -1;
        while (run_.load()) {
            // a state restore names a file: find it and tell the wrapper which index it is
            std::string want; { std::lock_guard<std::mutex> lk(listMu_); want.swap(pendingName_); }
            if (!want.empty()) {
                rescan(); int found = -1;
                if (want == "Demo Loop 92") found = 0;
                else { std::lock_guard<std::mutex> lk(listMu_); for (size_t i = 0; i < files_.size(); ++i) if (baseName(files_[i]) == want) found = (int)i + 1; }
                if (found >= 0) { p_[pSample].store((float)found); publishIndex_.store(found); lastIdx = -1; }
            }
            if (stopPlay_.exchange(false)) tellHost(pPlayFlip, 0.f);
            const bool touched = runTaps();
            rollRecipe();
            const bool turned = watchFlip();
            const int recipe = param(pRecipe) < 0.5f ? 0 : (int)std::lround(param(pRecipePack)) * 1000 + (int)std::lround(param(pRecipe));
            const int idx = (int)std::lround(param(pSample));
            const int mode = (int)std::lround(param(pChopMode)); const float sens = param(pSens), bpm = param(pBpm);
            bool rebuild = touched || turned;
            if (idx != lastIdx) {
                rescan();
                std::shared_ptr<const Sample> next = demo_; std::string path;
                { std::lock_guard<std::mutex> lk(listMu_); if (idx > 0 && !files_.empty()) path = files_[std::min<size_t>((size_t)idx - 1, files_.size() - 1)]; }
                if (!path.empty()) {
                    auto s = std::make_shared<Sample>();
                    if (loadWavFile(path, *s)) { s->path = path; s->name = baseName(path); analyse(*s); next = s; }
                }
                loaded_ = next; lastIdx = idx; rebuild = true; listStamp_++;
                std::lock_guard<std::mutex> lk(listMu_); loadedName_ = loaded_->name;
            }
            if (recipe != lastRecipe) {
                if (lastRecipe >= 0) {   // these show the recipe's name, cut and pattern
                    if (recipe && lastRecipe && recipe / 1000 != lastRecipe / 1000) tellHost(pRecipe, param(pRecipe));
                    if (!recipe != !lastRecipe) tellHost(pFlip, param(pFlip));
                    recipeText_ = true;
                }
                lastRecipe = recipe; rebuild = true;
            }
            if (mode != lastMode || std::fabs(sens - lastSens) > 0.01f || std::fabs(bpm - lastBpm) > 0.01f) { lastMode = mode; lastSens = sens; lastBpm = bpm; rebuild = true; }
            const bool edited = syncEdits(false);   // before the rebuild, so a move lands on the cut it was made on
            if (rebuild || edited) { publish(makeSnap(loaded_)); syncEdits(true); if (recipeText_) { recipeText_ = false; tellHost(pChopMode, param(pChopMode)); } }
            auditionEdit();
            collect();
            if (wantPicture_) draw();
            std::this_thread::sleep_for(std::chrono::milliseconds(wantPicture_ ? 15 : 25));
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
    static constexpr int kFlipRecipe = 100; bool flipOn_ = false, hostPlaying_ = false;
    int ratLeft_ = 0, ratSlice_ = 0; double ratWait_ = 0, ratEvery_ = 0, ratPitch_ = 1;
    // chop edits and recipes (edits_, editsLoaded_ and shown_ are guarded by listMu_; the rest belongs to the loader)
    using EditMap = std::map<std::string, std::map<int, ChopEdit>>;
    EditMap edits_; bool editsLoaded_ = false; EditRange shown_; std::string editKey_;
    float shownMove_ = 0, shownFine_ = 0, fineText_ = 0; std::atomic<int> editSel_{0}, lastPad_{0}, audition_{-1};
    int auditionChop_ = 0; bool auditionDirty_ = false; std::chrono::steady_clock::time_point lastEdit_{}, lastAudition_{};
    std::vector<int8_t> lock_; std::string lockFor_; std::shared_ptr<const Sample> lockSample_;
    uint32_t dice_ = 1; bool recipeText_ = false; std::function<void(int, float)> publishParam_;
    // the pattern without the note (audio thread), and what the pages show of it
    bool flipNoteOn_ = false, latch_ = false, playEnded_ = false, ratRev_ = false; std::atomic<bool> stopPlay_{false};
    std::atomic<int> viewStep_{0}, viewSpot_{0}, viewChop_{0}, tapPlay_{-1}, tool_{0}; std::atomic<long> viewBar_{0};
    // steps changed by hand (guarded by listMu_), taps, and the pages (loader thread)
    HandStep hand_[16]; std::atomic<bool> stateLoaded_{false};
    struct TapAt { int what, k; };
    mutable std::mutex tapMu_; std::vector<TapAt> taps_;
    std::vector<FlipState> past_; FlipState last_; std::chrono::steady_clock::time_point lastFlipMove_{};
    int settle_ = -1; bool cleanSoon_ = false, offRecipe_ = false;
    int browsePack_ = 0, topRow_ = 0, topFile_ = 0, listStamp_ = 0;
    bool wantPicture_ = false; mutable std::mutex picMu_; Picture pic_; uint32_t picVersion_ = 1; std::string rowsFor_;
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
