// vst_host.cpp - a small VST2-ABI test host for the Chop Lab MPC plugin (native build).
// Loads the library, checks identity and parameters, plays pads and the Flip note with a running
// transport, switches samples from a test folder, round-trips state, varies block sizes and times
// the audio callback.
#include "mpc_vst2_abi.h"
#include <dlfcn.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

static VstTimeInfo gTime; static bool gPlaying = false;
static VstIntPtr hostCb(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime) return (VstIntPtr)&gTime;
    return 0;
}
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL); if (!lib) { std::printf("dlopen: %s\n", dlerror()); return 1; }
    auto entry = (AEffect* (*)(audioMasterCallback))dlsym(lib, "VSTPluginMain");
    AEffect* fx = entry(hostCb);
    auto D = [&](VstInt32 op, VstInt32 idx = 0, VstIntPtr val = 0, void* ptr = nullptr, float opt = 0) { return fx->dispatcher(fx, op, idx, val, ptr, opt); };
    D(effOpen);
    char s[256] = {0};
    D(effGetEffectName, 0, 0, s); std::printf("name=%s ", s); CHECK(!std::strcmp(s, "Chop Lab"), "name");
    D(effGetVendorString, 0, 0, s); std::printf("vendor=%s ", s); CHECK(!std::strcmp(s, "ECHOSCAPE"), "vendor");
    std::printf("uid=%c%c%c%c params=%d in=%d out=%d synth=%d\n", (fx->uniqueID >> 24) & 255, (fx->uniqueID >> 16) & 255, (fx->uniqueID >> 8) & 255, fx->uniqueID & 255,
                fx->numParams, fx->numInputs, fx->numOutputs, !!(fx->flags & effFlagsIsSynth));
    CHECK(fx->numParams == 25 && fx->numOutputs == 2 && (fx->flags & effFlagsIsSynth), "shape");
    for (int i = 0; i < fx->numParams; ++i) {
        char n[64] = {0}, d[64] = {0}, l[64] = {0};
        D(effGetParamName, i, 0, n); D(effGetParamDisplay, i, 0, d); D(effGetParamLabel, i, 0, l);
        std::printf("  [%2d] %-12s = %s %s\n", i, n, d, l);
        CHECK(std::strlen(n) <= 12 && std::strlen(n) > 0, "param name length %d", i);
    }
    const double sr = 48000; D(effSetSampleRate, 0, 0, nullptr, (float)sr); D(effSetBlockSize, 0, 512); D(effMainsChanged, 0, 1);
    std::memset(&gTime, 0, sizeof gTime); gTime.sampleRate = sr; gTime.tempo = 96; gTime.timeSigNumerator = 4; gTime.timeSigDenominator = 4;

    std::vector<float> L(512), R(512); float* outs[2] = {L.data(), R.data()};
    struct Ev { VstMidiEvent e; };
    double total = 0, peak = 0; size_t nanCount = 0; double cpuSec = 0, audioSec = 0;
    auto run = [&](double secs, std::vector<std::pair<int, std::vector<uint8_t>>> midi, int block, bool playing, double& energy) {
        energy = 0; size_t n = (size_t)(secs * sr); size_t pos = 0; int bi = 0;
        while (pos < n) {
            int b = block > 0 ? block : (32 + (bi * 97) % 481); ++bi; if (pos + b > n) b = (int)(n - pos);
            std::vector<VstMidiEvent> evs; for (auto& m : midi) if (m.first >= (int)pos && m.first < (int)(pos + b)) {
                VstMidiEvent e{}; e.type = kVstMidiType; e.byteSize = sizeof e; e.deltaFrames = m.first - (int)pos;
                for (size_t k = 0; k < 3; ++k) e.midiData[k] = (char)m.second[k]; evs.push_back(e); }
            std::vector<char> buf(sizeof(VstEvents) + sizeof(VstEvent*) * (evs.size() + 2));
            auto* ve = (VstEvents*)buf.data(); ve->numEvents = (VstInt32)evs.size();
            for (size_t k = 0; k < evs.size(); ++k) ve->events[k] = (VstEvent*)&evs[k];
            if (!evs.empty()) D(effProcessEvents, 0, 0, ve);
            gTime.flags = kVstTempoValid | kVstPpqPosValid | (playing ? kVstTransportPlaying : 0);
            auto t0 = std::chrono::steady_clock::now();
            fx->processReplacing(fx, nullptr, outs, b);
            cpuSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); audioSec += b / sr;
            for (int i = 0; i < b; ++i) { if (!std::isfinite(L[i]) || !std::isfinite(R[i])) ++nanCount; energy += L[i] * L[i]; peak = std::max(peak, (double)std::fabs(L[i])); }
            if (playing) gTime.ppqPos += b * gTime.tempo / 60.0 / sr;
            gTime.samplePos += b; pos += b;
        }
        energy = std::sqrt(energy / n); total += energy;
    };
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    double e;
    run(0.5, {}, 512, false, e); std::printf("silence rms=%.5f\n", e); CHECK(e < 1e-6, "silent without notes");
    std::vector<std::pair<int, std::vector<uint8_t>>> pads;
    for (int k = 0; k < 16; ++k) { pads.push_back({(int)(k * 0.2 * sr), {0x90, (uint8_t)(36 + k), 100}}); pads.push_back({(int)(k * 0.2 * sr + 0.15 * sr), {0x80, (uint8_t)(36 + k), 0}}); }
    run(3.6, pads, 0, false, e); std::printf("16 pads (random block sizes) rms=%.4f\n", e); CHECK(e > 0.02, "pads make sound");
    // Flip with the transport running
    auto setP = [&](int i, float norm) { fx->setParameter(fx, i, norm); };
    setP(20, 1.0f / 7 * 3);   // Flip = Shuffle
    run(2.5, {{0, {0x90, 24, 100}}}, 256, true, e); std::printf("flip w/ transport rms=%.4f\n", e); CHECK(e > 0.02, "flip plays");
    run(0.6, {{0, {0x80, 24, 0}}}, 256, true, e);
    setP(20, 0);
    // switch to a file in the test folder (Sample = 1)
    setP(1, 1.0f / 127);
    std::this_thread::sleep_for(std::chrono::milliseconds(800));
    char d[64]; D(effGetParamDisplay, 1, 0, d); std::printf("Sample -> %s\n", d);
    D(effGetParamDisplay, 24, 0, d); std::printf("BPM -> %s\n", d);
    D(effGetParamDisplay, 7, 0, d); std::printf("Key Lock -> %s\n", d);
    D(effGetParamDisplay, 2, 0, d); std::printf("Chop Mode -> %s\n", d);
    run(1.0, {{0, {0x90, 36, 120}}}, 128, false, e); std::printf("file pad rms=%.4f\n", e); CHECK(e > 0.01, "file plays");
    // state round trip: save, change sample, restore -> sample name back
    void* chunk = nullptr; VstIntPtr sz = D(effGetChunk, 0, 0, &chunk); std::vector<uint8_t> saved((uint8_t*)chunk, (uint8_t*)chunk + sz);
    std::printf("state %ld bytes\n", (long)sz); CHECK(sz > 20, "state");
    setP(1, 0); setP(0, 0.2f); std::this_thread::sleep_for(std::chrono::milliseconds(300));
    D(effSetChunk, 0, (VstIntPtr)saved.size(), saved.data());
    double dummy; run(0.1, {}, 256, false, dummy); std::this_thread::sleep_for(std::chrono::milliseconds(800)); run(0.1, {}, 256, false, dummy);
    D(effGetParamDisplay, 1, 0, d); std::printf("after restore Sample -> %s  volume norm=%.3f\n", d, fx->getParameter(fx, 0));
    CHECK(std::string(d) == "Test Loop 100 C", "restored sample name");
    CHECK(nanCount == 0, "NaN/inf in output (%zu)", nanCount);
    std::printf("peak=%.3f  CPU %.2f%% of real time (x86, one instance)\n", peak, 100 * cpuSec / audioSec);
    D(effMainsChanged, 0, 0); D(effClose);
    std::printf(fails ? "FAILURES: %d\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
