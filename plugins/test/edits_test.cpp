// Engine test for 2.7: chop start edits, recipes on the Flip note, Surprise, saved edits, state-load races.
#include "chop_engine.h"
using namespace chop;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)
#if defined(__SANITIZE_THREAD__)
static const int kSlow = 5;
#else
static const int kSlow = 1;
#endif
static void nap(int ms = 90) { std::this_thread::sleep_for(std::chrono::milliseconds(ms * kSlow)); }
static std::vector<float> play(Engine& e, double secs, std::vector<MidiIn> ev, TransportIn tr = {}, int block = 128)
{
    const double sr = 44100; size_t n = (size_t)(secs * sr); std::vector<float> L(n), R(n);
    for (size_t p = 0; p < n; p += (size_t)block) {
        const int b = (int)std::min<size_t>((size_t)block, n - p); std::vector<MidiIn> m;
        for (auto x : ev) if (x.offset >= (int)p && x.offset < (int)p + b) { x.offset -= (int)p; m.push_back(x); }
        e.process(&L[p], &R[p], b, m.data(), (int)m.size(), tr); if (tr.playing) tr.ppq += b * tr.bpm / 60 / sr;
    }
    for (float x : L) if (!std::isfinite(x)) { ++fails; std::printf("FAIL NaN\n"); break; }
    return L;
}
static double rms(const std::vector<float>& v) { double s = 0; for (float x : v) s += x * x; return std::sqrt(s / v.size()); }
static double at(const Engine& e) { return std::atof(e.chopStartText(e.param(pChopStart)).c_str()); }

int main()
{
    Sample demo; makeDemo(demo); const double slice = demo.frames() / 44100.0 / 16;
    Engine e; std::atomic<int> told[kNumParams]; for (auto& t : told) t = 0;
    e.setPublisher([&](int i, float) { ++told[i]; });
    e.start(); e.prepare(44100); nap();
    for (int i = 0; i < kNumParams; ++i) CHECK(told[i] == 0, "param %d announced at start", i);
    // hit pad 5 with the transport stopped: Chop Start shows it
    play(e, 0.05, {{0, 0x90, 40, 100}}); nap();
    CHECK(e.editChopText(0) == "Last A05", "%s", e.editChopText(0).c_str());
    CHECK(std::fabs(at(e) - 4 * slice) < 0.002, "start %.3f want %.3f", at(e), 4 * slice);
    play(e, 1.0, {});
    // move it: it is heard once by itself, and the audio of pad 5 now starts there
    e.setParam(pChopStart, 50); nap(200); CHECK(std::fabs(at(e) - 4.5 * slice) < 0.002, "moved to %.3f", at(e));
    { const double q = rms(play(e, 0.2, {})); CHECK(q > 0.0005, "edit is auditioned (%.5f)", q); } play(e, 1.0, {}); CHECK(rms(play(e, 0.2, {})) < 1e-5, "audition ends");
    e.setParam(pStartFine, 10); nap(); CHECK(std::fabs(at(e) - 4.5 * slice - 0.010) < 0.002, "fine %.4f", at(e));
    play(e, 1.0, {});
    e.setParam(pVelSens, 0); auto a = play(e, 0.1, {{0, 0x90, 40, 127}});
    const size_t off = (size_t)std::llround((4.5 * slice + 0.010) * 44100); double err = 9; for (int d = -2; d <= 2; ++d) { double x = 0; for (size_t i = 200; i < 3000; ++i) x = std::max(x, (double)std::fabs(a[i] - demo.L[off + (size_t)d + i])); err = std::min(err, x); }
    CHECK(err < 0.02, "pad 5 plays from the new start (err %.4f)", err);
    // the chop before it now ends there; a start can't pass the next chop
    e.setParam(pChopStart, 100); e.setParam(pStartFine, 50); nap(); CHECK(at(e) < 5 * slice && at(e) > 5 * slice - 0.008, "limit %.3f", at(e));
    play(e, 0.02, {{0, 0x90, 41, 100}}); nap(); e.setParam(pChopStart, -100); nap(); CHECK(at(e) >= 5 * slice - 0.006, "next chop can't pass it %.3f", at(e));
    // typing a time
    e.setParam(pChopStart, 0); nap(); play(e, 0.02, {{0, 0x90, 40, 100}}); nap(); e.setParam(pStartFine, 0); nap();
    e.setParam(pChopStart, e.moveForSeconds(1.234)); nap(); CHECK(std::fabs(at(e) - 1.234) < 0.0011, "typed %.4f", at(e));
    // while the transport plays, sequenced pads don't change the selection
    TransportIn tr; tr.playing = tr.ppqValid = tr.tempoValid = true; tr.bpm = 92; play(e, 0.1, {{0, 0x90, 45, 100}}, tr); nap(); CHECK(e.editChopText(0) == "Last A05", "sequence moved the selection");
    e.setParam(pEditChop, 2); nap(); CHECK(e.param(pChopStart) == 0 && std::fabs(at(e) - slice) < 0.002, "Edit Chop A02 %.3f", at(e));
    // another cut has its own edits; going back brings them back
    e.setParam(pEditChop, 5); nap(); const double keep = at(e); e.setParam(pChopMode, 1); nap(); CHECK(std::fabs(at(e) - 2 * slice) < 0.002, "32 cut %.3f", at(e));
    e.setParam(pChopMode, 0); nap(); CHECK(std::fabs(at(e) - keep) < 0.002, "edit came back %.3f", at(e));
    // save, change, restore the way a host does it: parameters first, then the blob, with the loader running in between
    std::vector<uint8_t> blob; e.saveEdits(blob); float saved[kNumParams]; for (int i = 0; i < kNumParams; ++i) saved[i] = e.param(i);
    e.setParam(pChopStart, -30); nap(); e.setParam(pEditChop, 9); nap(); e.setParam(pChopStart, 70); nap();
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, saved[i]); nap(60); e.loadEdits(blob.data(), blob.size()); nap();
    CHECK(std::fabs(at(e) - keep) < 0.002, "restored %.3f want %.3f", at(e), keep); e.setParam(pEditChop, 9); nap(); CHECK(e.param(pChopStart) == 0, "no stray edit");
    std::vector<uint8_t> again; e.saveEdits(again); CHECK(again == blob, "edits round trip");
    for (size_t cut = 0; cut < blob.size(); ++cut) { Engine x; x.loadEdits(blob.data(), cut); }   // damaged blobs are survived
    { Engine x; x.start(); x.prepare(44100); for (int i = 0; i < kNumParams; ++i) x.setParam(i, saved[i]); x.loadEdits(blob.data(), blob.size()); nap(); CHECK(std::fabs(at(x) - keep) < 0.002, "fresh instance"); }
    e.loadEdits(nullptr, 0); nap(); std::vector<uint8_t> none; e.saveEdits(none); CHECK(none.size() == 2, "2.0 project clears edits");
    e.setParam(pChopStart, 0); e.setParam(pEditChop, 0); nap();
    e.setParam(pFlip, 0); nap(200);
    // every pack: the Flip note plays the recipe with Flip = Off; Off gives silence again and leaves settings alone
    play(e, 1.0, {});
    for (int p = 0; p < recipes::kNumPacks; ++p) {
        e.setParam(pRecipePack, (float)p); e.setParam(pRecipe, (float)(1 + (p * 37) % 100)); nap(150); CHECK(e.param(pChopMode) == 0 && e.param(pPitch) == 0, "settings untouched");
        const double q = rms(play(e, 1.5, {{0, 0x90, 24, 100}, {60000, 0x80, 24, 0}})); CHECK(q > 0.003, "pack %d (%s) %s silent: %.4f", p, recipes::kPacks[p], e.recipeText(e.param(pRecipe)).c_str(), q); play(e, 0.6, {});
        tr.ppq = 0.7; CHECK(rms(play(e, 1.5, {{0, 0x90, 24, 100}, {60000, 0x80, 24, 0}}, tr)) > 0.003, "pack %d with transport", p); play(e, 0.6, {});
    }
    e.setParam(pRecipe, 0); nap(); CHECK(e.numSlices() == 16, "cut back to 16"); CHECK(rms(play(e, 1.0, {{0, 0x90, 24, 100}, {30000, 0x80, 24, 0}})) < 1e-5, "Off is off"); play(e, 1.0, {});
    // Surprise: springs back, always a new recipe, Me stays in the pack
    e.setParam(pRecipePack, 4); int distinct = 0; float last = -1;
    for (int k = 0; k < 12; ++k) { e.setParam(pSurprise, 1); nap(70); CHECK(e.param(pSurprise) == 0, "springs back"); CHECK(e.param(pRecipePack) == 4, "stays in pack"); if (e.param(pRecipe) != last) ++distinct; last = e.param(pRecipe); CHECK(last >= 1 && last <= 100, "range"); }
    CHECK(distinct == 12, "always another recipe (%d)", distinct); bool other = false;
    for (int k = 0; k < 8; ++k) { e.setParam(pSurpriseAll, 1); nap(70); other = other || e.param(pRecipePack) != 4; CHECK(e.param(pSurpriseAll) == 0, "springs back"); } CHECK(other, "All leaves the pack");
    // stress: everything moving at once while it plays
    for (int k = 0; k < 150; ++k) { e.setParam(pChopStart, (float)((k * 37) % 200 - 100)); e.setParam(pRecipe, (float)(k % 101)); e.setParam(pRecipePack, (float)(k % 21)); e.setParam(pChopMode, (float)(k % 7)); e.setParam(pEditChop, (float)(k % 129));
        play(e, 0.03, {{0, 0x90, 24, 100}, {100, 0x90, (uint8_t)(36 + k % 16), 100}}); std::this_thread::sleep_for(std::chrono::milliseconds(4)); }
    e.stop(); std::printf(fails ? "FAILURES: %d\n" : "ALL OK\n", fails); return fails ? 1 : 0;
}
