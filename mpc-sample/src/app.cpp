// Chop Lab on Akai's MPC Sample - a test version that runs from the microSD card (firmware 1.4, Developer Mode).
// SPDX-License-Identifier: MIT, Copyright (c) 2026 ECHOSCAPE
//
// card/autorun/autorun.sh stops Akai's software, runs this from memory, and starts Akai's software again when it ends.
//   choplab --run <card folder>    play. Everything it writes goes to <card folder>/Chop Lab
//   choplab --menu                 ask which app to open, when the card holds Luma 8 as well. The answer is the exit code (menu.h)
//   choplab --bench                how much of this processor the sound needs
// Ends with 42 when the POWER button switched the unit off: then nothing is started again.
//
// The sound, the recipes and the files are the plugin's engine (../plugins/engine). This program is its host: it keeps the
// tempo, plays the pads and draws the pages. Threads: sound (real time), MIDI (plays pads at once, hands everything else to
// the app), the engine's loader, the painter, and the app itself: buttons and drawing.
#define CHOP_APP
#include "../../plugins/engine/chop_engine.h"
#include "hw/canvas.h"
#include "menu.h"
#include <condition_variable>
#include <csignal>
#include <functional>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif

using namespace chop;
constexpr int W = screen::W, H = screen::H;
constexpr uint32_t cBg = 0x0e0f12, cPanel = 0x1f2027, cLine = 0x2a2c35, cInk = 0xf4f4f8, cDim = 0x9aa0ad, cOff = 0x555966, cDark = 0x0a0b0d, cPink = 0xff4fb0, cCyan = 0x4fd6ff, cRed = 0xff5a5a;
static const uint32_t kTint[6] = {0xff4fb0, 0x4fd6ff, 0xf5c451, 0x7be495, 0x9b8cff, 0xff9a4f};      // chop 1, 2, 3... as in the app and the plugin
static uint32_t tint(int chop) { return kTint[(chop % 6 + 6) % 6]; }
static volatile sig_atomic_t gStop = 0, gPower = 0;
static bool readFile(const std::string& p, std::string& s) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[8192]; size_t n; s.clear(); while ((n = std::fread(b, 1, sizeof b, f)) > 0) s.append(b, n); std::fclose(f); return true; }
static bool writeFile(const std::string& p, const std::string& s) { const std::string t = p + ".new"; FILE* f = std::fopen(t.c_str(), "wb"); if (!f) return false; bool ok = std::fwrite(s.data(), 1, s.size(), f) == s.size() && std::fflush(f) == 0; if (ok) fsync(fileno(f)); ok = std::fclose(f) == 0 && ok; return ok && std::rename(t.c_str(), p.c_str()) == 0; }
static float unit(float v) { return std::max(0.f, std::min(1.f, v)); }
static void flushTiny()                                                   // numbers too small to hear are slow to work with: round them to 0
{
#if defined(__aarch64__)
    uint64_t r; __asm__ volatile("mrs %0, fpcr" : "=r"(r)); r |= 1u << 24; __asm__ volatile("msr fpcr, %0" : : "r"(r));
#elif defined(__x86_64__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
}

#ifdef SAMPLE_TEST
#define FAKE_CHANNELS 2
#define FAKE_PERIODS 4
#include "hw/fake_card.h"
#endif

// ---- an engine parameter as a knob sees it: 0..1, and its value in words ----
static float toUnit(const ParamDef& d, float v) { return unit(d.log ? std::log(v / d.min) / std::log(d.max / d.min) : (v - d.min) / (d.max - d.min)); }
static float fromUnit(const ParamDef& d, float u) { const float v = d.log ? d.min * std::pow(d.max / d.min, u) : d.min + u * (d.max - d.min); return d.kind == Kind::Float ? v : std::round(v); }
static std::string words(const ParamDef& d, float v)
{
    const int i = (int)std::lround(v); if (d.kind == Kind::Bool) return i ? "On" : "Off"; if (d.kind == Kind::Choice) return d.choices[(size_t)std::max(0, std::min((int)d.choices.size() - 1, i))];
    char b[32]; if (!std::strcmp(d.unit, "Hz") && v >= 1000) { std::snprintf(b, sizeof b, "%.1f kHz", (double)v / 1000); return b; }
    std::snprintf(b, sizeof b, !std::strcmp(d.unit, "st") && v > .04f ? "+%.*f" : "%.*f", d.kind == Kind::Int ? 0 : d.decimals, (double)v + 0.0); std::string s = b; if (s == "-0.0" || s == "-0") s.erase(0, 1); return *d.unit ? s + " " + d.unit : s;
}

class App {
public:
    explicit App(std::string card) : card_(std::move(card)), home_(files::join(card_, "Chop Lab")), lights_(surf_) {}
    int run()
    {
        if (!scr_.open()) { std::fprintf(stderr, "no screen\n"); return 3; }
        painter_ = std::thread([this] { paint(); }); c_.rect(0, 0, W, H, cBg); c_.text(kHuge, 160, 104, "CHOP LAB", cPink, Canvas::Centre); c_.text(kText, 160, 140, "by ECHOSCAPE", cDim, Canvas::Centre); give(0, 0, W, H);
        mkdir(home_.c_str(), 0777); mkdir((home_ + "/Projects").c_str(), 0777); std::string t; if (readFile(home_ + "/Projects/last", t)) slot_ = std::max(0, std::min(7, std::atoi(t.c_str()) - 1));
        e_.setMediaFolder("/nowhere"); e_.enablePicture(); e_.setParam(pWithMpc, 1); e_.prepare(44100); e_.start(); e_.picture(pic_, picSeen_); openSlot(slot_, true);
        if (access((home_ + "/Projects").c_str(), W_OK)) toast("Can't save on this card", 6);
        bool any = false; for (auto& p : panel::midiPorts(true)) any |= panel::openPort(surf_, p, true); if (!any) { std::fprintf(stderr, "no control surface\n"); e_.stop(); finish(); return 4; }
        static const uint8_t ask[] = {0xF0, 0x47, 0x7F, 0x5C, 0x42, 0x00, 0x00, 0xF7}; surf_.send(ask, sizeof ask); surf_.flush();   // where are the knobs? It answers as if each had moved
        power_.open(); sound_ = std::thread([this] { soundLoop(); }); pads_ = std::thread([this] { midiLoop(); });
        const int r = loop(); saveNow(); lights_.off(); stop_ = true; sound_.join(); pads_.join(); e_.stop(); surf_.close(); power_.close(); finish(r == 42); return r;
    }
private:
    // ---- notes for the engine: only the MIDI thread puts them in, only the sound thread takes them out ----
    void note(uint8_t status, uint8_t a, uint8_t b) { const unsigned w = put_.load(); if (w - got_.load() < 256) { ring_[w & 255] = {0, status, a, b}; put_.store(w + 1); } }

    // ---- sound ----
    void soundLoop()
    {
        sched_param sp{}; sp.sched_priority = 70; if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp)) std::fprintf(stderr, "sound: no real-time priority\n"); cores(1, 3); flushTiny();
        hw::Output out; std::vector<float> l, r, b; bool told = false, was = false; double lastTry = 0, ppq = 0, idle = 0; float gain = 0; long lastRep = -1; std::vector<MidiIn> ev; ev.reserve(512);
        while (!stop_) {
            if (!open_) {
                if (lastTry > 0 && now() - lastTry < 2) { screen::nap(50); continue; }
                lastTry = now(); const auto devs = panel::outputs(); if (devs.empty() && !told) std::fprintf(stderr, "sound: no card called I2S\n"); told = true;
                bool ok = false; for (auto& d : devs) for (const int per : {128, 256}) if (!ok) ok = out.open(d, per, 4);
                noSound_ = !ok; if (!ok) continue;
                e_.prepare(out.rate); l.resize((size_t)out.period); r.resize((size_t)out.period); b.assign((size_t)out.period * 2, 0.f); open_ = true;
            }
            const double t = now(); const int n = out.period; const bool play = playing_; const double bpm = tempo_, per = n * bpm / 60 / out.rate; if (play && !was) { ppq = 0; lastRep = -1; } was = play;
            // the pads. With NOTE REPEAT on, a held pad plays again on every step of the grid
            const int rep = repeat_; ev.clear(); for (unsigned g = got_; g != put_.load(); ) { MidiIn m = ring_[g & 255]; got_ = ++g; if (rep && m.status == 0x99) { if (play) continue; idle = 0; lastRep = 0; } ev.push_back(m); }
            if (rep) { static const double len[4] = {0, .5, .25, .125}; const double L = len[rep], at = play ? ppq : idle; const long k = (long)std::ceil(at / L - 1e-9); if (k != lastRep && (double)k * L < at + per) { lastRep = k; const int off = std::max(0, std::min(n - 1, (int)(((double)k * L - at) / per * n))); for (int p = 0; p < 16; ++p) if (padOn_[p]) { ev.push_back({off, 0x89, (uint8_t)(36 + p), 0}); ev.push_back({off, 0x99, (uint8_t)(36 + p), (uint8_t)padOn_[p].load()}); } } }
            idle += per;
            TransportIn tr; tr.playing = play; tr.tempoValid = tr.ppqValid = true; tr.bpm = bpm; tr.ppq = ppq; std::fill(l.begin(), l.end(), 0.f); std::fill(r.begin(), r.end(), 0.f); e_.process(l.data(), r.data(), n, ev.data(), (int)ev.size(), tr); if (play) ppq += per; pos_ = play ? ppq * 4 : -1;
            const float v = volume_, want = v * v, step = (want - gain) / (float)n; float pk[2] = {0, 0};
            for (int i = 0; i < n; ++i) { gain += step; for (int c = 0; c < 2; ++c) { const float x = c ? r[(size_t)i] : l[(size_t)i]; pk[c] = std::max(pk[c], std::fabs(x)); b[(size_t)(i * 2 + c)] = x * gain; } } gain = want; for (int c = 0; c < 2; ++c) peak_[c] = std::max(pk[c], peak_[c] * .97f);
            const float load = (float)((now() - t) * out.rate / n); load_ = load_ * .99f + load * .01f; worst_ = std::max(worst_.load(), load);
            if (!out.write(b.data(), 0)) { std::fprintf(stderr, "sound: lost the output: %s\n", std::strerror(errno)); out.close(); open_ = false; } drops_ = out.drops.load();
        }
        std::fprintf(stderr, "sound: %d gaps, usually %.0f%% busy, at most %.0f%%\n", drops_.load(), (double)load_ * 100, (double)worst_ * 100); out.close();
    }
    static void cores(int from, int to) { if (sysconf(_SC_NPROCESSORS_ONLN) <= to) return; cpu_set_t s; CPU_ZERO(&s); for (int i = from; i <= to; ++i) CPU_SET(i, &s); sched_setaffinity(0, sizeof s, &s); }

    // ---- pads, buttons, knobs and keyboards ----
    void midiLoop()
    {
        sched_param sp{}; sp.sched_priority = 60; pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp); cores(1, 3); std::vector<pollfd> f; double look = 0; int logged = 0; uint64_t seen[2] = {};
        while (!stop_) {
            if (now() > look) {                                           // a keyboard can be plugged in later
                look = now() + 2; for (size_t i = keys_.ports.size(); i--;) if (keys_.ports[i].fd < 0) keys_.ports.erase(keys_.ports.begin() + (long)i);
                for (auto& p : panel::midiPorts(false)) { bool have = false; for (auto& k : keys_.ports) have |= k.name == p.path; if (!have && keys_.ports.size() < 8) panel::openPort(keys_, p, false); }
            }
            f.clear(); for (auto* m : {&surf_, &keys_}) for (auto& p : m->ports) f.push_back({p.fd, POLLIN, 0}); if (poll(f.data(), f.size(), 50) <= 0) continue;
            for (size_t i = 0; i < f.size(); ++i) if (f[i].revents) {
                const size_t s = surf_.ports.size();
                if (i < s) {
                    surf_.read((int)i, [&](const hw::Message& m) {
                        if (logged < 200 && (m.status & 0xf0) != 0xA0 && (m.status != 0xB0 || !((seen[m.a >> 6] >> (m.a & 63)) & 1))) { ++logged; if (m.status == 0xB0) seen[m.a >> 6] |= 1ull << (m.a & 63); std::fprintf(stderr, "panel: %02X %02X %02X\n", m.status, m.a, m.b); }
                        surface(m);
                    });
                    if (surf_.ports[i].fd < 0) { std::fprintf(stderr, "the control surface went away\n"); gStop = 1; return; }
                } else {
                    keys_.read((int)(i - s), [&](const hw::Message& m) { const int k = m.status & 0xf0; if (k == 0x90 || k == 0x80) { note((uint8_t)k, m.a, m.b); if (k == 0x90 && m.b && m.a >= 36) post({'N', bank_ * 16 + m.a - 36, 1}); } });
                    if (f[i].revents & (POLLHUP | POLLERR)) { auto& p = keys_.ports[i - s]; if (p.fd >= 0) ::close(p.fd); p.fd = -1; }
                }
            }
        }
        keys_.close();
    }
    static bool careful(int n) { for (int b : {bKnobFx, bPadFx, bSample, bSeq, bErase, bRepeat, bSelect, bLevels, bMute, bSampleRec, bLoop, bChop}) if (b == n) return true; return false; }
    void surface(const hw::Message& m)
    {
        const int kind = m.status & 0xf0, ch = m.status & 15; const double t = now();
        if (ch == 9) { const int p = padOf(m.a); if (p >= 0 && (kind == 0x90 || kind == 0x80)) { presses_.shaken(t); pad(p, kind == 0x90 && m.b > 0, m.b); } return; }
        if (ch) return;
        if (kind == 0xB0) {
            if (m.a == ccWheel) { const int d = m.b <= 64 ? m.b : m.b - 128; if (d) post({'W', d, 0}); return; }
            if (m.a == ccVolume) volume_ = (float)m.b / 127.f; else if (m.a >= ccK1 && m.a <= ccFader) post({'C', m.a, m.b}); else return;
            presses_.shaken(t); return;
        }
        if (kind == 0x90 || kind == 0x80) presses_.message(m, t, careful(m.a), [this](int n) { post({'B', n, 0}); }, [this](int n) { post({'b', n, 0}); });
    }
    void pad(int p, bool on, int vel)
    {
        if (on) { if (padDown_[p]) return; padDown_[p] = true; if (padPlays_ && !shift_ && !bankHeld_) { const int v = std::max(20, vel); padOn_[p] = v; note(0x99, (uint8_t)(36 + p), (uint8_t)v); post({'N', bank_ * 16 + p, v}); } else post({'P', p, vel}); }
        else { if (!padDown_[p]) return; padDown_[p] = false; if (padOn_[p]) { padOn_[p] = 0; note(0x89, (uint8_t)(36 + p), 0); } else post({'p', p, 0}); }
    }
    struct Event { char kind; int a, b; }; void post(Event e) { std::lock_guard<std::mutex> g(em_); if (events_.size() < 4096) events_.push_back(e); }

    // ---- lights ----
    void lights()
    {
        const int step = stepNow(), ns = chops(), sel = e_.selected(), on = e_.nowChop() - 1; const bool play = playing_;
        for (int p = 0; p < 16; ++p) {
            uint32_t c = cInk; int v = 0;
            if (bankHeld_) { const int b = p; v = b < 8 && b * 16 < ns ? (b == bank_ ? 255 : 80) : 0; c = cCyan; }
            else if (shift_) { v = p < 7 ? (pic_.flipLit == p + 1 ? 255 : 70) : 0; c = cPink; }
            else if (padPlays_) { const int k = bank_ * 16 + p; if (k < ns) { c = k == on ? cInk : tint(k); v = k == on || padDown_[p] ? 255 : k == sel ? 190 : 75; } }
            else if (page_ == onFlip) { const int k = pic_.chop[p] - 1; c = k >= 0 ? tint(k) : cInk; v = k >= 0 ? 130 : p % 4 == 0 ? 26 : 9; if (play && p == step) { c = cInk; v = 255; } }
            else if (page_ == onProject && p >= 8) { c = cPink; v = slot_ == p - 8 ? 255 : used_[p - 8] ? 90 : 20; }
            lights_.pad(p, c, v);
        }
        const bool beat = play && step % 4 == 0; const auto lit = [this](int b, bool x) { lights_.led(b, x ? 2 : 1); };
        lit(bSample, page_ == onPads); lit(bChop, page_ == onChop); lit(bSeq, page_ == onFlip); lit(bLoop, page_ == onProject); lights_.led(bMute, e_.param(pWithMpc) < .5f ? 4 : 1); lit(bKnobFx, page_ == onPads && group_ >= 3); lit(bPadFx, page_ == onFlip && stepPads_);
        for (int b : {bBank, bErase, bSelect, b1, b2, b3}) lights_.led(b, 1);
        lit(bRepeat, repeat_ > 0); lit(bLevels, val(pPlayMode) > 0); lit(bTap, beat); lights_.led(bSampleRec, 0); lit(bSeqRec, rec_); lit(bPlay, play); lit(bStop, play);
        for (int i = 0; i < 8; ++i) lights_.led(ccBank + i, i == bank_ ? 127 : 0);
        for (int c = 0; c < 2; ++c) { static const float at[5] = {.03f, .12f, .3f, .6f, .92f}; int m = 0; for (int i = 0; i < 5; ++i) if (peak_[c] > at[i]) m |= 1 << i; lights_.led(ccMeterL + c, m); }
        lights_.pad(16, cCyan, 160);
    }

    // ---- projects: eight places on the card. They save themselves ----
    std::string projectFile(int s) const { return home_ + "/Projects/project" + std::to_string(s + 1) + ".choplab"; }
    static bool kept(int i) { for (int x : {pSample, pEditChop, pChopStart, pStartFine, pSurprise, pSurpriseAll, pPlayFlip, pWithMpc, pBaseNote, pFlipNote, pBank}) if (x == i) return false; return true; }   // the others are in the edits, or are the app's own
    std::string toText() const
    {
        std::string s = "CHOP LAB 1\n", name, path; double from; char b[64]; for (int i = 0; i < kNumParams; ++i) if (kept(i)) { std::snprintf(b, sizeof b, "%s=%.5g\n", params()[(size_t)i].id, (double)e_.param(i)); s += b; }
        std::snprintf(b, sizeof b, "tempo=%.5g\n", (double)tempoSet_); s += b; e_.loadedFile(name, path, from); if (path.compare(0, card_.size() + 1, card_ + "/") == 0) path = "@" + path.substr(card_.size());   // the card can have another name next time
        std::snprintf(b, sizeof b, "\nfrom=%.4f\nedits=", from); s += "name=" + name + "\npath=" + path + b; std::vector<uint8_t> d; e_.saveEdits(d); { std::string n2, p2; double f2; e_.loadedFile(n2, p2, f2); const size_t own = p2.size() + 8; if (!p2.empty() && d.size() >= own && d[d.size() - own] == 'P') d.resize(d.size() - own); } for (uint8_t x : d) { std::snprintf(b, sizeof b, "%02x", x); s += b; } return s + "\nend=1\n";
    }
    bool fromText(const std::string& t)                                   // empty text: a new project with the demo loop
    {
        std::map<std::string, std::string> m; size_t at = t.find('\n'); if (!t.empty() && (at == std::string::npos || t.compare(0, 9, "CHOP LAB "))) return false;
        while (at < t.size()) { const size_t e = t.find('\n', at + 1), q = t.find('=', at + 1); if (e == std::string::npos) break; if (q < e) m[t.substr(at + 1, q - at - 1)] = t.substr(q + 1, e - q - 1); at = e; }
        if (!t.empty() && !m.count("end")) return false;                  // cut short
        std::vector<uint8_t> d; const std::string& x = m["edits"]; for (size_t i = 0; i + 1 < x.size(); i += 2) d.push_back((uint8_t)std::strtoul(x.substr(i, 2).c_str(), nullptr, 16));
        for (int i = 0; i < kNumParams; ++i) if (kept(i)) { const ParamDef& p = params()[(size_t)i]; const auto f = m.find(p.id); float v = f == m.end() ? p.def : std::strtof(f->second.c_str(), nullptr); if (!std::isfinite(v)) v = p.def; e_.setParam(i, std::max(p.min, std::min(p.max, v))); }
        const float tp = std::strtof(m["tempo"].c_str(), nullptr); tempoSet_ = tp >= 40 && tp <= 240 ? tp : 0; std::string name = m["name"], path = m["path"]; if (!path.empty() && path[0] == '@') path = card_ + path.substr(1);
        e_.loadEdits(d.data(), d.size()); e_.restoreSample(name.empty() ? "Demo Loop 92" : name, path, std::strtod(m["from"].c_str(), nullptr)); return true;
    }
    void saveNow() { if (!e_.ready()) return; const std::string t = toText(); if (t == saved_) return; if (writeFile(projectFile(slot_), t)) { saved_ = t; used_[slot_] = true; } else toast("Can't save: card full or locked?"); }
    void openSlot(int s, bool first = false)
    {
        if (!first) { saveNow(); play(false); } slot_ = s; bank_ = 0; std::string t; const std::string f = projectFile(s); const bool any = readFile(f, t); if (!any) t.clear();
        if (!fromText(t)) { std::rename(f.c_str(), (f + ".damaged").c_str()); toast("Project not readable, kept as .damaged", 6); fromText(""); } saved_.clear(); writeFile(home_ + "/Projects/last", std::to_string(s + 1));
        for (int i = 0; i < 8; ++i) used_[i] = access(projectFile(i).c_str(), F_OK) == 0; used_[s] = true; dirty_ = true;
    }

    // ---- what is going on ----
    enum Page { onPads, onChop, onFlip, onProject };
    int chops() const { return std::max(1, (int)d_.start.size()); }
    int val(int p) const { return (int)std::lround(e_.param(p)); }
    int stepNow() const { const double p = pos_; return p < 0 ? -1 : (int)((long)p & 15); }
    bool longFile() const { return d_.sample && d_.sample->total > kMaxSeconds && !d_.sample->path.empty(); }
    void setPage(Page p) { page_ = p; list_.open = false; hold_ = -1; dirty_ = true; }
    void play(bool on) { if (on && e_.param(pWithMpc) < .5f) toast("The flip is muted: MUTE brings it back"); else if (on && !pic_.flipLit && val(pFlip) == 0 && !val(pRecipe) && pic_.flipName == "No flip yet") toast("Flip is off: pick one on the SEQ page"); playing_ = on; if (!on) { rec_ = false; flushRecorded(true); } dirty_ = true; }
    void setTempo(float v) { tempoSet_ = std::max(40.f, std::min(240.f, v)); dirty_ = true; }
    void tapTempo() { const double t = now(); if (t - tapLast_ > 2) taps_ = 0; if (taps_++) { const double b = 60 / (t - tapLast_); tapBpm_ = taps_ == 2 ? b : tapBpm_ * .6 + b * .4; if (taps_ > 2) setTempo((float)std::lround(tapBpm_)); } tapLast_ = t; dirty_ = true; }
    void pickBank(int b) { const int n = std::max(1, (chops() + 15) / 16); bank_ = (b % n + n) % n; e_.setParam(pBank, (float)bank_); toast("Chops " + std::to_string(bank_ * 16 + 1) + " to " + std::to_string(std::min(chops(), bank_ * 16 + 16))); }
    void choose(int c, bool sound) { c = std::max(0, std::min(chops() - 1, c)); e_.select(c); if (c / 16 != bank_) { bank_ = c / 16; e_.setParam(pBank, (float)bank_); } if (sound) e_.hear(c); dirty_ = true; }
    void style(int k) { e_.tap(tapFlip, k); toast(std::string("Flip: ") + params()[pFlip].choices[(size_t)k]); }
    void nextStyle(int d) { const int k = val(pRecipe) ? 1 : (val(pFlip) - 1 + d + 7) % 7 + 1; style(k); }
    void nextCut(int d) { const int n = (int)params()[pChopMode].choices.size(); e_.tap(tapCut, (val(pRecipe) ? val(pChopMode) : (val(pChopMode) + d + n) % n) + 1); dirty_ = true; }
    void undo() { e_.tap(tapDo, doBack); toast("The flip before this one"); }
    void record() { rec_ = !rec_; if (rec_) { if (!playing_) play(true); toast("Recording: play the pads"); } dirty_ = true; }
    // A pad played while recording takes the nearest step. One that is a little early waits for its step to pass, or the chop would sound twice.
    struct Recorded { long step; int chop; }; std::vector<Recorded> recorded_;
    void flushRecorded(bool all = false) { const double p = pos_; for (size_t i = 0; i < recorded_.size();) if (all || p < 0 || p >= (double)recorded_[i].step + .1) { e_.ask(Engine::Ask::stepChop, (int)(recorded_[i].step & 15), recorded_[i].chop); recorded_.erase(recorded_.begin() + (long)i); } else ++i; }
    void played(int chop) { chop %= chops(); e_.select(chop); const double p = pos_; if (rec_ && p >= 0) recorded_.push_back({std::lround(p), chop}); dirty_ = true; }

    // ---- the 16 steps under the pads: an empty one takes the picked chop, a tap on a full one clears it, held it can be changed ----
    // What a held step is, kept here: the engine's picture of it comes a moment later, and a turning knob must not go by the old one.
    struct Held { int chop = 0, pitch = 0, reps = 1; bool back = false; } held_;
    void stepPad(int i) { if (pic_.chop[i]) { hold_ = i; holdAt_ = now(); held_ = {pic_.chop[i] - 1, pic_.pitch[i] - 24, (pic_.mark[i] & 3) + 1, (pic_.mark[i] & 4) != 0}; choose(pic_.chop[i] - 1, !playing_); } else { const int c = e_.selected(); e_.ask(Engine::Ask::stepChop, i, c); if (!playing_) e_.hear(c); hold_ = i; holdAt_ = 0; held_ = {c, 0, 1, false}; } dirty_ = true; }
    void stepPadUp(int i) { if (hold_ != i) return; if (holdAt_ > 0 && now() - holdAt_ < .4) e_.ask(Engine::Ask::stepChop, i, -1); hold_ = -1; dirty_ = true; }

    // ---- lists. The wheel moves, a push chooses, the left button goes back ----
    struct List { bool open = false; std::string title, mid; std::vector<std::pair<std::string, std::string>> rows; int sel = 0; std::function<void(int)> move, pick; std::function<void()> back, middle; };
    void show(List l) { l.open = true; l.sel = std::max(0, std::min((int)l.rows.size() - 1, l.sel)); list_ = std::move(l); hold_ = -1; dirty_ = true; }
    void shut() { list_.open = false; dirty_ = true; }
    void listMove(int d) { const int n = (int)list_.rows.size(); if (!n) return; list_.sel = std::max(0, std::min(n - 1, list_.sel + d)); dirty_ = true; if (const auto f = list_.move) f(list_.sel); }
    void listPick() { if (list_.rows.empty()) return; if (const auto f = list_.pick) f(list_.sel); else shut(); dirty_ = true; }
    void listBack() { if (const auto f = list_.back) f(); else shut(); dirty_ = true; }
    void recipes(int pack, bool keep = false)
    {
        using namespace chop::recipes; pack = (pack + kNumPacks) % kNumPacks; List l; l.title = kPacks[pack]; l.mid = "Next pack"; for (int i = 0; i < kPerPack; ++i) l.rows.push_back({recipeName(pack, i + 1), recipeTags(kAll[pack * kPerPack + i])}); const bool here = val(pRecipe) && val(pRecipePack) == pack; l.sel = here ? val(pRecipe) - 1 : 0;
        const auto cook = [this, pack](int k) { if (val(pRecipePack) == pack && val(pRecipe) == k + 1) return; e_.setParam(pRecipePack, (float)pack); e_.setParam(pRecipe, (float)(k + 1)); if (!playing_) play(true); };
        l.move = cook; l.pick = [this, cook](int k) { cook(k); shut(); }; l.middle = [this, pack] { recipes(pack + 1); }; e_.tap(tapPack, pack + 1); (void)keep; show(std::move(l));
    }
    void browse(const std::string& path)
    {
        where_ = path; List l; const bool top = path == card_; l.title = top ? "microSD card" : path.substr(path.find_last_of('/') + 1); auto v = std::make_shared<std::vector<files::Entry>>(); if (!files::list(path, *v, true) && !top) { browse(card_); return; }
        for (auto& e : *v) { l.rows.push_back({e.name, e.folder ? "folder" : ""}); if (d_.sample && e.path == d_.sample->path) l.sel = (int)l.rows.size() - 1; }
        l.back = [this, top, path] { if (top) { shut(); return; } const std::string was = path.substr(path.find_last_of('/') + 1); browse(path.substr(0, path.find_last_of('/'))); for (size_t i = 0; i < list_.rows.size(); ++i) if (list_.rows[i].first == was) list_.sel = (int)i; };
        l.pick = [this, v](int k) { const auto e = (*v)[(size_t)k]; if (e.folder) { browse(e.path); return; } shut(); toast("Loading " + e.name, 30); bank_ = 0; e_.setParam(pBank, 0); e_.setParam(pBpm, 0); e_.ask(Engine::Ask::open, 0, 0, e.path); }; show(std::move(l));
    }
    void files_() { browse(where_.empty() ? card_ : where_); }
    void part(int by) { toast("Loading...", 30); partAsked_ = true; e_.tap(tapDo, by < 0 ? doPartBack : doPartNext); }
    void saveFlip(int bars) { toast("Saving, keep playing", 30); e_.ask(Engine::Ask::saveFlip, bars, 0, home_, (double)tempo_); }
    void saveChops() { toast("Saving, keep playing", 30); e_.ask(Engine::Ask::saveChops, 0, 0, home_); }
    void saveMenu() { List l; l.title = "Save as WAV, in the folder Chop Lab"; l.rows = {{"The flip, 1 bar", ""}, {"The flip, 4 bars", ""}, {"Every chop, one file each", std::to_string(chops())}}; l.sel = 1; l.pick = [this](int k) { shut(); if (k == 2) saveChops(); else saveFlip(k ? 4 : 1); }; show(std::move(l)); }
    void ask(const std::string& q, const char* yes, std::function<void()> f) { List l; l.title = q; l.rows = {{"Keep it as it is", ""}, {yes, ""}}; l.pick = [this, f](int k) { shut(); if (k) f(); }; show(std::move(l)); }
    void menu()
    {
        List l; l.title = "Menu"; l.rows = {{"Save as WAV", "to the card"}, {"Start over", "empty project"}, {"Tempo follows the loop", ""}, {"Find the loop's tempo again", ""}, {"About this test version", ""}, {"Back to Akai's software", ""}};
        l.pick = [this](int k) { shut(); if (k == 0) saveMenu(); else if (k == 1) ask("Empty project " + std::to_string(slot_ + 1) + "?", "Start over", [this] { play(false); fromText(""); bank_ = 0; }); else if (k == 2) follow(); else if (k == 3) { e_.setParam(pBpm, 0); toast("The loop's tempo is found by itself"); } else if (k == 4) about(); else ask("Leave Chop Lab?", "Back to Akai", [this] { quit_ = true; }); }; show(std::move(l));
    }
    void follow() { tempoSet_ = 0; toast("The tempo follows the loop"); }
    void about() { List l; l.title = "About"; l.rows = {{"Chop Lab for MPC Sample", VERSION}, {"Sound processor in use", std::to_string((int)std::lround(load_ * 100)) + "%"}, {"At most", std::to_string((int)std::lround(worst_ * 100)) + "%"}, {"Gaps in the sound", std::to_string(drops_)}, {"Sound output", noSound_ ? "not found" : "working"}}; show(std::move(l)); }

    // ---- knobs. They point somewhere already, so a turn moves a value along its own way: nothing jumps, and both ends can be reached ----
    struct Knob { std::string name, text; float v = 0; int steps = 0; std::function<void(float)> set; };
    static float along(float v, float was, float is) { return unit(is > was ? v + (1 - v) * (is - was) / std::max(1e-4f, 1 - was) : v - v * (was - is) / std::max(1e-4f, was)); }
    void paramKnob(int i, int k, const char* name = nullptr) { const ParamDef& d = params()[(size_t)k]; const float v = e_.param(k); knob_[i] = {name ? name : d.name, words(d, v), toUnit(d, v), d.kind == Kind::Float ? 0 : (int)(d.max - d.min), [this, k, &d](float x) { e_.setParam(k, fromUnit(d, x)); }}; }
    void wholeKnob(int i, const char* n, std::string t, int v, int lo, int hi, std::function<void(int)> f) { knob_[i] = {n, std::move(t), (float)(v - lo) / (float)(hi - lo), hi - lo, [lo, hi, f](float x) { f(lo + (int)std::lround(x * (float)(hi - lo))); }}; }
    void turnKnob(int i, float is)
    {
        const float was = at_[i]; at_[i] = is; if (was < 0 || is == was || list_.open) return; pageKnobs(); Knob k = knob_[i]; if (!k.set) return;
        float v = k.v; if (fineName_[i] == k.name && std::fabs(fine_[i] - v) * (float)std::max(1, k.steps) <= (k.steps ? .51f : .002f)) v = fine_[i];   // between two whole numbers: go on from there
        v = along(v, was, is); fine_[i] = v; fineName_[i] = k.name; k.set(v); dirty_ = true;
    }
    static constexpr int kGroups = 5;
    const char* groupName() const { static const char* const n[kGroups] = {"Pitch", "Play", "Envelope", "Filter", "Dirt"}; return n[group_]; }
    static std::string signed_(int v) { return (v > 0 ? "+" : "") + std::to_string(v); }
    static std::string tempoText(float v) { char b[16]; std::snprintf(b, sizeof b, std::fabs(v - std::round(v)) < .05f ? "%.0f" : "%.1f", (double)v); return b; }
    void pageKnobs()
    {
        for (auto& k : knob_) k = {};
        if (page_ == onPads) { static const int g[kGroups][3] = {{pPitch, pKeyLock, pSwing}, {pPlayMode, pChoke, pReverse}, {pAttack, pRelease, pVelSens}, {pFiltType, pCutoff, pReso}, {pDrive, pCrush, pLofi}}; for (int i = 0; i < 3; ++i) paramKnob(i, g[group_][i]); }
        else if (page_ == onChop) {
            paramKnob(0, pChopStart); paramKnob(1, pStartFine); const float mv = e_.param(pChopStart); knob_[0].text = std::fabs(mv) < .05f ? "as cut" : signed_((int)std::lround(mv)) + "%"; if (val(pChopMode) == 3 && !val(pRecipe)) paramKnob(2, pSens); else loopKnob(2);
        } else if (page_ == onFlip) {
            if (hold_ >= 0) {
                const auto upd = [this](Engine::Ask q, int v) { e_.ask(q, hold_, v); holdAt_ = 0; dirty_ = true; };
                wholeKnob(0, "Step pitch", signed_(held_.pitch) + " st", held_.pitch, -24, 24, [this, upd](int v) { if (v != held_.pitch) upd(Engine::Ask::stepPitch, held_.pitch = v); }); wholeKnob(1, "Repeats", std::to_string(held_.reps), held_.reps, 1, 4, [this, upd](int v) { if (v != held_.reps) upd(Engine::Ask::stepReps, held_.reps = v); });
                wholeKnob(2, "Direction", held_.back ? "Backwards" : "Forwards", held_.back, 0, 1, [this, upd](int v) { if (v != (int)held_.back) { held_.back = v; upd(Engine::Ask::stepTurn, 0); } });
            } else { paramKnob(0, pSwing); paramKnob(1, pFlipSeed, "Shuffle seed"); paramKnob(2, pPitch); }
        } else { wholeKnob(0, tempoSet_ > 0 ? "Tempo" : "Tempo (loop's)", tempoText(tempo_), (int)std::lround(tempo_.load()), 40, 240, [this](int v) { setTempo((float)v); }); paramKnob(1, pSwing); loopKnob(2); }
    }
    void loopKnob(int i) { wholeKnob(i, val(pBpm) ? "Loop is" : "Loop is (found)", tempoText(d_.bpm) + " BPM", std::max(40, std::min(200, (int)std::lround(d_.bpm))), 40, 200, [this](int v) { e_.setParam(pBpm, (float)v); }); }

    // ---- the three buttons above the screen: what they say and what they do, also with SHIFT held ----
    enum Look { Plain, On, Hot };
    struct Soft { std::string name; int look = 0; std::function<void()> f; };
    void softs(Soft (&s)[3])
    {
        const bool sh = shift_; const std::string cut = val(pRecipe) ? "Recipe's cut" : params()[pChopMode].choices[(size_t)val(pChopMode)];
        if (list_.open) { s[0] = {"Back", Plain, [this] { listBack(); }}; if (list_.middle) s[1] = {list_.mid, Plain, [this] { const auto f = list_.middle; f(); }}; if (!list_.rows.empty()) s[2] = {list_.pick ? "Choose" : "Done", Hot, [this] { listPick(); }}; return; }
        if (page_ == onPads) {
            s[0] = {sh ? "< Knobs" : groupName(), On, [this, sh] { group_ = (group_ + (sh ? kGroups - 1 : 1)) % kGroups; }};
            if (sh && longFile()) { s[1] = {"< Earlier", Plain, [this] { part(-1); }}; s[2] = {"Later >", Plain, [this] { part(1); }}; }
            else { s[1] = {cut, Plain, [this, sh] { nextCut(sh ? -1 : 1); }}; s[2] = {"Load file", Hot, [this] { files_(); }}; }
        } else if (page_ == onChop) { s[0] = {cut, On, [this, sh] { nextCut(sh ? -1 : 1); }}; s[1] = {"Hear it", Plain, [this] { e_.hear(e_.selected()); }}; s[2] = {"As cut", Hot, [this] { asCut(); }}; }
        else if (page_ == onFlip) {
            s[0] = {val(pRecipe) ? "Flip styles" : params()[pFlip].choices[(size_t)val(pFlip)], On, [this, sh] { nextStyle(sh ? -1 : 1); }}; s[1] = sh ? Soft{stepPads_ ? "Pads: steps" : "Pads: chops", Plain, [this] { stepPads_ = !stepPads_; }} : Soft{"Recipes", Plain, [this] { openRecipes(); }};
            s[2] = sh ? Soft{"New flip", Hot, [this] { newFlip(); }} : Soft{"Surprise", Hot, [this] { surprise(); }};
        } else { s[0] = {"Projects", On, [this] { projects(); }}; s[1] = {"Save WAV", Plain, [this] { saveMenu(); }}; s[2] = {"Menu", Hot, [this] { menu(); }}; }
    }
    void openRecipes() { recipes(val(pRecipe) ? val(pRecipePack) : std::max(0, pic_.packLit - 1)); }
    void surprise() { e_.tap(tapDo, doSurpriseAll); if (!playing_) play(true); }
    void newFlip() { e_.tap(tapDo, doNewFlip); if (!playing_) play(true); }
    void asCut() { e_.setParam(pChopStart, 0); e_.setParam(pStartFine, 0); toast("Chop " + std::to_string(e_.selected() + 1) + " starts where it was cut"); }
    void projects() { List l; l.title = "Your projects"; l.sel = slot_; for (int i = 0; i < 8; ++i) l.rows.push_back({"Project " + std::to_string(i + 1), slot_ == i ? "open" : used_[i] ? "saved" : "empty"}); l.pick = [this](int k) { shut(); if (k != slot_) openSlot(k); }; show(std::move(l)); }

    // ---- the MPC's own controls ----
    void button(int n)
    {
        const bool sh = shift_; dirty_ = true;
        switch (n) {
            case b1: case b2: case b3: { Soft s[3]; softs(s); if (const auto f = s[n - b1].f) f(); break; }
            case bSample: setPage(onPads); break; case bChop: setPage(onChop); break; case bSeq: setPage(onFlip); break; case bLoop: setPage(onProject); break;
            case bKnobFx: group_ = page_ == onPads && group_ == 3 ? 4 : 3; setPage(onPads); break; case bPadFx: if (page_ == onFlip && !list_.open) stepPads_ = !stepPads_; else { stepPads_ = true; setPage(onFlip); } break;
            case bMute: { const bool on = e_.param(pWithMpc) < .5f; e_.setParam(pWithMpc, on ? 1.f : 0.f); toast(on ? "The flip plays" : "Flip muted: play the pads yourself"); break; }
            case bErase: if (sh) asCut(); else { e_.tap(tapDo, doClear); toast("All steps cleared. SHIFT and − brings them back", 4); } break;
            case bRepeat: if (sh || !repeat_) repeat_ = repeat_ ? repeat_ % 3 + 1 : repWas_; else { repWas_ = repeat_; repeat_ = 0; } toast(repeat_ ? std::string("Note repeat: ") + (repeat_ == 1 ? "1/8" : repeat_ == 2 ? "1/16" : "1/32") : "Note repeat off"); break;
            case bLevels: { const int k = sh ? pChoke : pPlayMode, c = (int)params()[(size_t)k].choices.size(), v = (val(k) + 1) % c; e_.setParam(k, (float)v); toast(std::string("Pads: ") + params()[(size_t)k].choices[(size_t)v]); break; }
            case bSelect: if (sh) saveMenu(); else files_(); break; case bTap: tapHeld_ = true; tapTempo(); break;
            case bMinus: if (sh) undo(); else pickBank(bank_ - 1); break; case bPlus: if (sh) newFlip(); else pickBank(bank_ + 1); break;
            case bSampleRec: toast("No sampling in this test version"); break; case bSeqRec: record(); break; case bPlay: play(true); break;
            case bStop: if (sh) stopAt_ = now(); else { if (!playing_) hush_ = true; play(false); } break;
            case bPush: push(); break; case bBank: bankHeld_ = true; bankUsed_ = false; bankAt_ = now(); break; case bShift: shift_ = true; break;
            default: break;
        }
    }
    void release(int n)
    {
        if (n == bShift) { shift_ = false; stopAt_ = 0; dirty_ = true; } else if (n == bStop) stopAt_ = 0; else if (n == bTap) tapHeld_ = false;
        else if (n == bBank && bankHeld_) { bankHeld_ = false; if (!bankUsed_ && now() - bankAt_ < 1) pickBank(bank_ + (shift_ ? -1 : 1)); dirty_ = true; }
    }
    void push() { if (list_.open) listPick(); else if (page_ == onProject) follow(); else if (page_ == onFlip) openRecipes(); else e_.hear(e_.selected()); }
    void wheel(int d)
    {
        if (tapHeld_) { setTempo(std::round(tempo_) + (float)d); return; } if (list_.open) { listMove(d); return; }
        if (page_ == onProject) setTempo(std::round(tempo_) + (float)d);
        else if (page_ == onFlip && hold_ >= 0) { const int n = chops(), c = held_.chop = ((held_.chop + d) % n + n) % n; e_.ask(Engine::Ask::stepChop, hold_, c); choose(c, !playing_); holdAt_ = 0; }
        else if (page_ == onChop && shift_) { e_.tap(tapDo, doNudge + (d > 0 ? 4 : 3)); dirty_ = true; }   // a thousandth of a second
        else choose(e_.selected() + d, !playing_);
    }
    void handle(const Event& e)
    {
        switch (e.kind) {
            case 'N': played(e.a); break; case 'B': button(e.a); break; case 'b': release(e.a); break; case 'W': wheel(e.a); break; case 'p': stepPadUp(e.a); break;
            case 'C': { const float v = (float)e.b / 127.f; if (e.a < ccVolume) turnKnob(e.a - ccK1, v); else if (e.a == ccFader) { const float was = at_[3]; at_[3] = v; if (was >= 0 && v != was) { const ParamDef& d = params()[pVolume]; e_.setParam(pVolume, fromUnit(d, along(toUnit(d, e_.param(pVolume)), was, v))); toast("Volume " + words(d, e_.param(pVolume))); } } break; }
            case 'P': if (bankHeld_) { bankUsed_ = true; if (e.a < 8 && e.a * 16 < chops()) pickBank(e.a); } else if (shift_) { if (e.a < 7) style(e.a + 1); } else if (list_.open) break; else if (page_ == onFlip) stepPad(e.a); else if (page_ == onProject && e.a >= 8 && e.a - 8 != slot_) openSlot(e.a - 8); break;
            default: break;
        }
    }

    // ---- drawing ----
    void toast(const std::string& s, double secs = 2.5) { toast_ = s; toastEnd_ = now() + secs; dirty_ = true; }
    static constexpr int kTop = 46, kPicH = 120, kKnobY = 170;
    void drawAll()
    {
        c_.clip(0, 0, W, H); c_.rect(0, 0, W, H, cBg); Soft s[3]; softs(s);
        for (int i = 0; i < 3; ++i) { if (s[i].name.empty()) continue; const int x = 2 + i * 107; c_.box(x, 0, 102, 21, 5, s[i].look == On ? cCyan : s[i].look == Hot ? cPink : cPanel); c_.text(kText, x + 51, 10, s[i].name, s[i].look ? cDark : cInk, Canvas::Centre, 98); }
        if (list_.open) drawList(); else { status(); body(); pageKnobs(); knobs(); } strip(); noteBox();
    }
    void body() { if (page_ == onPads) loopPicture(); else if (page_ == onChop) chopPicture(); else if (page_ == onFlip) stepsPicture(); else projectPicture(); }
    void noteBox() { if (now() >= toastEnd_) return; const int w = std::min(W - 8, Canvas::width(kText, toast_) + 20); c_.box(160 - w / 2, 142, w, 24, 8, cInk); c_.text(kText, 160, 153, toast_, cDark, Canvas::Centre, w - 12); }
    void status()
    {
        const int sel = e_.selected(); c_.box(2, 25, 26, 18, 5, tint(sel)); c_.text(kBold, 15, 33, std::to_string(sel + 1), cDark, Canvas::Centre); const std::string nm = page_ == onFlip ? pic_.flipName : page_ == onProject ? "Project " + std::to_string(slot_ + 1) : pic_.title; c_.text(kName, 34, 33, nm, cInk, Canvas::Left, 178);
        const bool on = playing_; drawnPlay_ = on; c_.text(kBold, 294, 33, tempoText(tempo_) + " BPM", cInk, Canvas::Right); if (rec_) c_.box(302, 27, 13, 13, 7, cRed); else if (on) c_.tri(303, 33, 12, 0x7be495); else c_.box(303, 28, 11, 11, 2, cOff);
    }
    void knobs()
    {
        for (int i = 0; i < 3; ++i) { const Knob& k = knob_[i]; const int x = 2 + i * 107; c_.box(x, kKnobY, 102, 44, 6, cPanel); if (k.name.empty()) continue; c_.text(kTiny, x + 7, kKnobY + 9, k.name, cDim, Canvas::Left, 90); c_.text(Canvas::width(kBig, k.text) > 90 ? kBold : kBig, x + 7, kKnobY + 24, k.text, cInk, Canvas::Left, 92); c_.box(x + 7, kKnobY + 36, 88, 4, 2, cDark); c_.box(x + 7, kKnobY + 36, std::max(3, (int)(88 * k.v)), 4, 2, cCyan); }
    }
    void strip()                                                          // the 16 steps, always in sight. On their own page: what the pads and knobs do there
    {
        c_.rect(0, 216, W, 24, cBg); if (page_ == onFlip && !list_.open) { c_.text(kTiny, 160, 227, hold_ >= 0 ? "Turn a knob, or the dial for another chop" : stepPads_ ? "Hit: put in or take out.  Hold: change it" : rec_ ? "Play: each hit takes a step" : "The pads play the chops", cDim, Canvas::Centre, 316); return; }
        const int step = stepNow(); for (int i = 0; i < 16; ++i) { const int x = i * 20 + 1, k = pic_.chop[i] - 1; if (i == step) c_.box(x - 1, 216, 20, 24, 5, cInk); c_.box(x + 1, 218, 16, 20, 4, k < 0 ? (i % 4 ? 0x17181d : cLine) : tint(k)); if (k >= 0) c_.text(kTiny, x + 9, 227, std::to_string(k + 1), cDark, Canvas::Centre, 17); }
    }
    void drawList()
    {
        c_.text(kBold, 6, 33, list_.title, cCyan, Canvas::Left, 250); const int n = (int)list_.rows.size(), per = 7; c_.text(kTiny, 314, 33, n ? std::to_string(list_.sel + 1) + " of " + std::to_string(n) : "", cDim, Canvas::Right); int top = std::max(0, std::min(n - per, list_.sel - per / 2)); if (!n) c_.text(kText, 160, 120, "No WAV or MP3 files here", cDim, Canvas::Centre);
        for (int i = 0; i < per && top + i < n; ++i) { const int y = kTop + i * 24; const bool s = top + i == list_.sel; const auto& r = list_.rows[(size_t)(top + i)]; if (s) c_.box(2, y, 316, 23, 6, cCyan); const int rw = r.second.empty() ? 0 : Canvas::width(kText, r.second) + 12; c_.text(kName, 10, y + 11, r.first, s ? cDark : cInk, Canvas::Left, 300 - rw); c_.text(kText, 310, y + 11, r.second, s ? cDark : cDim, Canvas::Right); }
    }
    void loopPicture()                                                    // the whole loop, each chop in its colour
    {
        c_.box(2, kTop, 316, kPicH, 6, cDark); if (!d_.sample || d_.sample->peaks.empty()) return; const Sample& s = *d_.sample; const double n = (double)std::max<size_t>(1, s.frames()); const int y0 = kTop + 18, h = kPicH - 34, sel = e_.selected(), on = e_.nowChop() - 1, ns = chops(); int last = -99;
        const auto at = [&](size_t f) { return 5 + (int)((double)f / n * 310); };
        for (int i = 0; i < (int)d_.start.size(); ++i) { const int a = at(d_.start[(size_t)i]), b = at(d_.end[(size_t)i]); const bool here = i / 16 == bank_; c_.rect(a, y0, std::max(1, b - a), h, tint(i), i == on ? 150 : i == sel ? 105 : here ? 46 : 16); c_.rect(a, y0, 1, h, tint(i), here ? 255 : 90); if (a - last >= 17) { c_.text(kTiny, a + 1, kTop + kPicH - 8, std::to_string(i + 1), tint(i), Canvas::Left, 0, here ? 255 : 130); last = a; } }
        if (sel < (int)d_.start.size()) { const int a = at(d_.start[(size_t)sel]), b = at(d_.end[(size_t)sel]); c_.rect(a, y0, std::max(2, b - a), 2, cInk); c_.rect(a, y0 + h - 2, std::max(2, b - a), 2, cInk); }
        for (int x = 0; x < 155; ++x) { int q = 0; for (int k = x * Sample::kPeaks / 155; k < (x + 1) * Sample::kPeaks / 155; ++k) q = std::max<int>(q, s.peaks[(size_t)k]); const int z = std::max(1, q * (h / 2 - 5) / 255); c_.rect(5 + x * 2, y0 + h / 2 - z, 1, z * 2, cInk); }
        if (const int spot = e_.nowSpot()) c_.rect(5 + (spot - 1) * 310 / 64, y0, 2, h, cInk);
        c_.text(kTiny, 8, kTop + 9, std::to_string(ns) + (ns == 1 ? " chop" : " chops") + "  " + pic_.key, cDim); std::string r = longFile() ? clockText(s.from) + " to " + clockText(s.from + (double)s.frames() / s.sr) + " of " + clockText(s.total) : d_.lost ? "file missing" : pic_.flipName; c_.text(kTiny, 312, kTop + 9, r, d_.lost ? cRed : cDim, Canvas::Right, 190);
    }
    static std::string clockText(double s) { char b[24]; std::snprintf(b, sizeof b, "%d:%02d", (int)s / 60, (int)s % 60); return b; }
    void chopPicture()                                                    // the picked chop, close up, with what comes just before and after
    {
        c_.box(2, kTop, 316, kPicH, 6, cDark); const int sel = e_.selected(); if (!d_.sample || sel >= (int)d_.start.size()) return; const Sample& s = *d_.sample; const double n = (double)s.frames(), a = d_.start[(size_t)sel], b = d_.end[(size_t)sel], len = std::max(64.0, b - a), from = std::max(0.0, a - len * .2), to = std::min(n, b + len * .2), span = std::max(1.0, to - from); const int y0 = kTop + 18, h = kPicH - 34;
        if (zoomFor_ != d_.version || zoomSel_ != sel) { zoomFor_ = d_.version; zoomSel_ = sel; const size_t hop = (size_t)std::max(1.0, span / 310 / 48); float top = 1e-5f; for (int x = 0; x < 310; ++x) { float q = 0; for (size_t f = (size_t)(from + span * x / 310), e = std::min((size_t)n, std::max(f + 1, (size_t)(from + span * (x + 1) / 310))); f < e; f += hop) q = std::max(q, std::max(std::fabs(s.L[f]), std::fabs(s.R[f]))); zoom_[x] = q; top = std::max(top, q); } for (float& q : zoom_) q /= top; }
        const auto at = [&](double f) { return 5 + (int)((f - from) / span * 310); }; const int xa = at(a), xb = at(b); const bool on = e_.nowChop() - 1 == sel; c_.rect(xa, y0, std::max(2, xb - xa), h, tint(sel), on ? 110 : 60);
        for (int x = 0; x < 310; ++x) { const int z = std::max(1, (int)(zoom_[x] * (float)(h / 2 - 4))); const bool in = x + 5 >= xa && x + 5 < xb; c_.rect(5 + x, y0 + h / 2 - z, 1, z * 2, in ? cInk : cOff); }
        c_.rect(xa - 1, y0, 3, h, cPink); c_.box(xa - 5, y0 - 3, 11, 9, 3, cPink); c_.rect(xb - 1, y0, 2, h, cDim);
        char t[48]; std::snprintf(t, sizeof t, "starts at %.3f s", s.from + a / s.sr); c_.text(kTiny, 8, kTop + 7, t, cInk); std::snprintf(t, sizeof t, "%.0f ms long", (b - a) / s.sr * 1000); c_.text(kTiny, 312, kTop + 7, t, cDim, Canvas::Right); c_.text(kTiny, 160, kTop + kPicH - 8, shift_ ? "SHIFT and the dial: 1 ms at a time" : "Dial or pads: another chop", cDim, Canvas::Centre);
    }
    void stepsPicture()                                                   // laid out as the pads are: 1 to 8 in the lower half of the pads, so here 1 to 8 above and 9 to 16 below
    {
        c_.rect(0, kTop, W, kPicH, cBg); const int step = stepNow(); for (int i = 0; i < 16; ++i) {
            const int x = 2 + (i & 7) * 40, y = kTop + (i / 8) * 61, k = pic_.chop[i] - 1, m = pic_.mark[i]; const bool here = i == step, held = i == hold_; if (here || held) c_.box(x - 1, y - 1, 38, 60, 7, held ? cCyan : cInk); const int in = here || held ? 2 : 0; c_.box(x + in, y + in, 36 - 2 * in, 58 - 2 * in, 6 - in, k < 0 ? (i % 4 ? 0x17181d : cLine) : tint(k));
            if (k < 0) { c_.text(kTiny, x + 18, y + 28, std::to_string(i + 1), cOff, Canvas::Centre); continue; }
            c_.text(kBold, x + 5, y + 11, std::to_string(k + 1), cDark); if (m & 8) c_.box(x + 27, y + 7, 5, 5, 2, cDark);   // a dot: changed by hand
            for (int b = 0; b < 8; ++b) { const int two = pic_.stepBar[i][b / 2], z = std::max(1, (b & 1 ? two % 8 : two / 8) * 2); c_.rect(x + 4 + b * 4 - (b / 4), y + 30 - z / 2, 2, z, cDark); }
            const int st = pic_.pitch[i] - 24; if (st) c_.text(kTiny, x + 5, y + 49, signed_(st), cDark); if (m & 3) c_.text(kTiny, x + 33, y + 49, "x" + std::to_string((m & 3) + 1), cDark, Canvas::Right); if (m & 4) c_.tri(x + (st && (m & 3) ? 15 : 24), y + (m & 3 && !st ? 11 : st && (m & 3) ? 41 : 49), 7, cDark, 1);
        }
    }
    void projectPicture()
    {
        c_.rect(0, kTop, W, kPicH, cBg); c_.text(kTiny, 6, kTop + 7, pic_.title + "  " + pic_.key, cInk, Canvas::Left, 200); c_.text(kTiny, 314, kTop + 7, "Dial: tempo", cDim, Canvas::Right); c_.text(kTiny, 6, kTop + 27, "Pads 9 to 16 open a project. They save themselves.", cDim, Canvas::Left, 308);
        for (int i = 0; i < 8; ++i) { const int x = 2 + (i & 3) * 80, y = kTop + (i < 4 ? 80 : 40); const bool on = slot_ == i; c_.box(x, y, 76, 36, 6, on ? cPink : cPanel); c_.text(kName, x + 14, y + 17, std::to_string(i + 1), on ? cDark : cInk, Canvas::Centre); c_.text(kTiny, x + 27, y + 17, on ? "open" : used_[i] ? "saved" : "empty", on ? cDark : used_[i] ? cInk : cOff); }
    }

    // ---- the painter: copies finished parts to the screen, so drawing never waits for its slow link ----
    void piece(int x, int y, int w, int h, const std::function<void()>& f) { c_.clip(x, y, w, h); f(); noteBox(); c_.clip(0, 0, W, H); give(x, y, w, h); }
    void give(int x, int y, int w, int h)
    {
        std::lock_guard<std::mutex> g(pm_); for (int j = y; j < y + h; ++j) std::copy(&c_.px[(size_t)(j * W + x)], &c_.px[(size_t)(j * W + x)] + w, &shown_[(size_t)(j * W + x)]);
        if (bx1_ <= bx0_) { bx0_ = x; by0_ = y; bx1_ = x + w; by1_ = y + h; } else { bx0_ = std::min(bx0_, x); by0_ = std::min(by0_, y); bx1_ = std::max(bx1_, x + w); by1_ = std::max(by1_, y + h); } pc_.notify_one();
    }
    void paint()
    {
        std::vector<uint32_t> f((size_t)(W * H)); while (true) { int x, y, w, h; { std::unique_lock<std::mutex> g(pm_); pc_.wait(g, [this] { return bx1_ > bx0_ || painted_; }); if (bx1_ <= bx0_) return; x = bx0_; y = by0_; w = bx1_ - bx0_; h = by1_ - by0_; bx1_ = bx0_ = 0; for (int j = y; j < y + h; ++j) std::copy(&shown_[(size_t)(j * W + x)], &shown_[(size_t)(j * W + x)] + w, &f[(size_t)(j * W + x)]); } scr_.show(f.data(), x, y, w, h); }
    }
    void finish(bool off = false) { c_.clip(0, 0, W, H); c_.rect(0, 0, W, H, cBg); c_.text(kTitle, 160, 112, off ? "Switching off" : "Starting Akai's software", cInk, Canvas::Centre, 310); c_.text(kText, 160, 142, "Your project is saved", cDim, Canvas::Centre); give(0, 0, W, H); { std::lock_guard<std::mutex> g(pm_); painted_ = true; } pc_.notify_one(); painter_.join(); scr_.close(); }

    int loop()
    {
        double lastFrame = 0, lastSave = now(), lastLights = 0, powerAt = -9; int step = -2, spot = 0, chop = 0;
        while (!gStop && !quit_) {
            alarm(30); std::vector<Event> ev; { std::lock_guard<std::mutex> g(em_); ev.swap(events_); } for (auto& e : ev) handle(e);
            const double t = now(); if (e_.detail(d_)) { if (bank_ * 16 >= chops()) { bank_ = 0; e_.setParam(pBank, 0); } if (partAsked_) { partAsked_ = false; toastEnd_ = 0; } dirty_ = true; } if (e_.picture(pic_, picSeen_)) dirty_ = true;
            tempo_ = tempoSet_ > 0 ? tempoSet_ : std::max(40.f, std::min(240.f, d_.bpm)); const std::string said = e_.takeReply(); if (!said.empty()) { toast(said, 5); std::fprintf(stderr, "%s\n", said.c_str()); } padPlays_ = list_.open || (page_ != onProject && (page_ != onFlip || !stepPads_ || rec_)); flushRecorded();
            if (power_.pressed() || gPower) { gPower = 0; if (t - powerAt < 4) return 42; powerAt = t; toast("Press POWER again to switch off", 4); } if (stopAt_ > 0 && t - stopAt_ > 1) return 0;
            if (hush_.exchange(false)) for (int p = 0; p < 16; ++p) padOn_[p] = 0;
            if (toastEnd_ > 0 && t > toastEnd_) { toastEnd_ = 0; dirty_ = true; } if (playing_ != drawnPlay_ && !list_.open) dirty_ = true; const int s = stepNow(), sp = e_.nowSpot(), ch = e_.nowChop();
            if (t - lastLights > .03) { lastLights = t; lights(); surf_.flush(); } if (t - lastSave > 1.5) { lastSave = t; saveNow(); }
            if (dirty_ && t - lastFrame > .03) { dirty_ = false; lastFrame = t; drawAll(); give(0, 0, W, H); step = s; spot = sp; chop = ch; }
            else if (!dirty_ && t - lastFrame > .04 && (s != step || sp != spot || ch != chop)) {
                lastFrame = t; if (!list_.open && ((page_ == onPads && (sp != spot || ch != chop)) || (page_ == onChop && ch != chop) || (page_ == onFlip && s != step))) piece(0, kTop - 1, W, kPicH + 1, [this] { c_.rect(0, kTop - 1, W, 1, cBg); body(); });
                if (s != step) piece(0, 216, W, 24, [this] { strip(); }); step = s; spot = sp; chop = ch;
            }
            screen::nap(4);
        }
        return 0;
    }

    std::string card_, home_; Engine e_; Engine::Detail d_; Picture pic_; uint32_t picSeen_ = 0; Canvas c_; panel::Display scr_; panel::Power power_; hw::Midi surf_, keys_; Lights lights_; Presses presses_; std::thread painter_, sound_, pads_;
    MidiIn ring_[256] = {}; std::atomic<unsigned> put_{0}, got_{0}; std::atomic<bool> stop_{false}, open_{false}, noSound_{false}, playing_{false}, padPlays_{true}, shift_{false}, bankHeld_{false}, hush_{false}, padDown_[16] = {}; std::atomic<int> drops_{0}, bank_{0}, repeat_{0}, padOn_[16] = {}; std::atomic<float> load_{0}, worst_{0}, volume_{.5f}, tempo_{92}, peak_[2] = {}; std::atomic<double> pos_{-1};
    std::mutex em_, pm_; std::condition_variable pc_; std::vector<Event> events_; std::vector<uint32_t> shown_ = std::vector<uint32_t>((size_t)(W * H)); int bx0_ = 0, by0_ = 0, bx1_ = 0, by1_ = 0; bool painted_ = false;
    Page page_ = onPads; int group_ = 0, slot_ = 0, hold_ = -1, repWas_ = 2, taps_ = 0; float tempoSet_ = 0; double holdAt_ = 0; bool stepPads_ = true, dirty_ = true, quit_ = false, rec_ = false, drawnPlay_ = false, tapHeld_ = false, bankUsed_ = false, partAsked_ = false, used_[8] = {};
    List list_; Knob knob_[3]; float at_[4] = {-1, -1, -1, -1}, fine_[3] = {}, zoom_[310] = {}; uint32_t zoomFor_ = 0; int zoomSel_ = -1; std::string fineName_[3], toast_, where_, saved_; double toastEnd_ = 0, tapLast_ = 0, tapBpm_ = 0, stopAt_ = 0, bankAt_ = 0;
};

// How long the sound takes to make, compared with how long it lasts: the demo loop with the flip, the filter, drive and 16 pads at once.
static int bench()
{
    flushTiny(); Engine e; e.setParam(pWithMpc, 1); e.setParam(pChoke, 0); e.setParam(pPlayMode, 2); e.setParam(pFiltType, 1); e.setParam(pCutoff, 6000); e.setParam(pDrive, 40); e.prepare(44100); e.start(); screen::nap(300);
    double sum = 0, top = 0; const int N = 44100 * 10 / 128; for (int i = 0; i < N; ++i) { float l[128] = {}, r[128] = {}; MidiIn m[16]; for (int p = 0; p < 16; ++p) m[p] = {0, 0x90, (uint8_t)(36 + p), 100}; TransportIn tr; tr.playing = tr.tempoValid = tr.ppqValid = true; tr.bpm = 92; tr.ppq = i * 128 * 92 / 60. / 44100; const double t = now(); e.process(l, r, 128, m, i % 400 ? 0 : 16, tr); const double d = now() - t; sum += d; top = std::max(top, d); }
    std::printf("%.1f%% of one core, busiest block %.1f%%\n", sum / (N * 128 / 44100.) * 100, top / (128 / 44100.) * 100); return 0;
}

int main(int argc, char** argv)
{
    std::setvbuf(stderr, nullptr, _IONBF, 0); const std::string what = argc > 1 ? argv[1] : ""; if (what == "--bench") return bench();
    if (what != "--menu" && (what != "--run" || argc < 3)) { std::fprintf(stderr, "Chop Lab for MPC Sample " VERSION ": started by autorun.sh\n"); return 2; }
    std::fprintf(stderr, "Chop Lab for MPC Sample " VERSION " %s\n", what.c_str()); for (int s : {SIGTERM, SIGINT, SIGHUP}) signal(s, [](int) { gStop = 1; }); signal(SIGPIPE, SIG_IGN);
#ifdef SAMPLE_TEST
    signal(SIGUSR1, [](int) { gPower = 1; }); if (const char* p = std::getenv("SAMPLE_PCM")) { hw::Output::testPcm = p; fake::rec = std::fopen(p, "wb"); hw::doIoctl = fake::card; }
#endif
    if (what == "--menu") _exit(gStop ? 0 : menu::run(gStop, gPower));
    auto* app = new App(argv[2]); const int r = app->run(); std::fprintf(stderr, "end: %d\n", r); _exit(r);
}
