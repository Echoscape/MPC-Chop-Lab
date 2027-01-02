// sound.h - the MPC's sound output and its MIDI ports, straight from the kernel (ALSA), while the MPC software is stopped.
// SPDX-License-Identifier: MIT, Copyright (c) 2026 ECHOSCAPE
//
// No alsa-lib: the programs are static, so they run on every MPC OS. Everything found is written to the log, because
// which card and how many channels there are differs by model (a Live III has 54 outputs, older models 4 or 6).
#pragma once
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>

namespace hw {
inline int kernelIoctl(int fd, unsigned long req, void* arg) { int r; do r = ::ioctl(fd, (int)req, arg); while (r < 0 && errno == EINTR); return r; }
inline int (*doIoctl)(int, unsigned long, void*) = kernelIoctl;           // the tests put a pretend sound card here

struct Card { int num = 0; std::string id, name; bool controller = false, hdmi = false; };
inline bool contains(const std::string& s, const char* w) { std::string a = s, b = w; for (auto& c : a) c = (char)std::tolower((unsigned char)c); for (auto& c : b) c = (char)std::tolower((unsigned char)c); return a.find(b) != std::string::npos; }
inline std::vector<Card> cards()
{
    std::vector<Card> v;
    for (int i = 0; i < 16; ++i) {
        const int f = open(("/dev/snd/controlC" + std::to_string(i)).c_str(), O_RDONLY | O_CLOEXEC); if (f < 0) continue;
        snd_ctl_card_info in{}; if (doIoctl(f, SNDRV_CTL_IOCTL_CARD_INFO, &in) == 0) {
            Card c; c.num = i; c.id = (const char*)in.id; c.name = (const char*)in.name; const std::string all = c.id + " " + c.name + " " + (const char*)in.longname;
            for (const char* w : {"MPC", "Force", "Akai", "ADA2", "inMusic"}) c.controller |= contains(all, w);
            for (const char* w : {"hdmi", "displayport", "spdif", "loopback"}) c.hdmi |= contains(all, w);
            v.push_back(c);
        }
        close(f);
    }
    return v;
}

class Output {
public:
    struct Device { int card, dev; std::string name; int score; };
    int channels = 0, rate = 0, period = 0, buffer = 0; bool s16 = false; std::atomic<int> drops{0}; std::string name;

    static std::vector<Device> devices()                                  // the MPC's own output first
    {
        std::vector<Device> v; if (testPcm) return {{-1, 0, testPcm, 0}}; for (auto& c : cards()) for (int d = 0; d < 8; ++d) { const std::string p = "/dev/snd/pcmC" + std::to_string(c.num) + "D" + std::to_string(d) + "p"; if (access(p.c_str(), F_OK) == 0) v.push_back({c.num, d, c.name, (c.controller ? 20 : 0) - (c.hdmi ? 30 : 0) + (contains(c.name + c.id, "codec") || c.id == "Audio" ? 10 : 0) - d}); }
        for (size_t i = 1; i < v.size(); ++i) for (size_t j = i; j && v[j].score > v[j - 1].score; --j) std::swap(v[j], v[j - 1]);
        return v;
    }
    bool open(const Device& d, int per, int periods)
    {
        close(); const std::string p = "/dev/snd/pcmC" + std::to_string(d.card) + "D" + std::to_string(d.dev) + "p"; name = d.name;
        fd_ = ::open(d.card < 0 ? "/dev/null" : p.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC); if (fd_ < 0) { std::fprintf(stderr, "sound: %s: %s\n", p.c_str(), std::strerror(errno)); return false; }
        fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) & ~O_NONBLOCK);
        if (!setup(per, periods)) { std::fprintf(stderr, "sound: %s (%s): %s\n", p.c_str(), d.name.c_str(), std::strerror(errno)); close(); return false; }
        std::fprintf(stderr, "sound: %s (%s) %d channels, %d Hz, %s, %d x %d\n", p.c_str(), d.name.c_str(), channels, rate, s16 ? "16 bit" : "32 bit", period, buffer / std::max(1, period)); return true;
    }
    bool setup(int per, int periods)
    {
        snd_pcm_hw_params any; fill(any); mask(any, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
        snd_pcm_hw_params q = any; if (doIoctl(fd_, SNDRV_PCM_IOCTL_HW_REFINE, &q) < 0) return false;
        const auto &ch = iv(q, SNDRV_PCM_HW_PARAM_CHANNELS), &rt = iv(q, SNDRV_PCM_HW_PARAM_RATE); std::fprintf(stderr, "sound: can do %u-%u channels, %u-%u Hz, formats %08x\n", ch.min, ch.max, rt.min, rt.max, q.masks[SNDRV_PCM_HW_PARAM_FORMAT - SNDRV_PCM_HW_PARAM_FIRST_MASK].bits[0]);
        const int wantCh = (int)std::max(2u, ch.min); int rates[3] = {44100, 48000, (int)rt.min}; errno = EINVAL;
        for (const int r : rates) for (const int f : {SNDRV_PCM_FORMAT_S32_LE, SNDRV_PCM_FORMAT_S16_LE}) for (const bool loose : {false, true}) {
            snd_pcm_hw_params h = any; mask(h, SNDRV_PCM_HW_PARAM_FORMAT, (unsigned)f); exact(h, SNDRV_PCM_HW_PARAM_CHANNELS, (unsigned)wantCh); exact(h, SNDRV_PCM_HW_PARAM_RATE, (unsigned)r);
            if (loose) { auto& z = iv(h, SNDRV_PCM_HW_PARAM_PERIOD_SIZE); z.min = (unsigned)per; auto& b = iv(h, SNDRV_PCM_HW_PARAM_BUFFER_SIZE); b.min = (unsigned)(per * periods); b.max = (unsigned)(per * periods * 4); }
            else { exact(h, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, (unsigned)per); exact(h, SNDRV_PCM_HW_PARAM_PERIODS, (unsigned)periods); }
            if (doIoctl(fd_, SNDRV_PCM_IOCTL_HW_PARAMS, &h) < 0) continue;
            channels = (int)iv(h, SNDRV_PCM_HW_PARAM_CHANNELS).min; rate = (int)iv(h, SNDRV_PCM_HW_PARAM_RATE).min; period = (int)iv(h, SNDRV_PCM_HW_PARAM_PERIOD_SIZE).min; buffer = (int)iv(h, SNDRV_PCM_HW_PARAM_BUFFER_SIZE).min; s16 = f == SNDRV_PCM_FORMAT_S16_LE;
            snd_pcm_sw_params s{}; s.tstamp_mode = SNDRV_PCM_TSTAMP_NONE; s.period_step = 1; s.avail_min = (snd_pcm_uframes_t)period; s.start_threshold = (snd_pcm_uframes_t)(buffer - period); s.stop_threshold = (snd_pcm_uframes_t)buffer; s.boundary = (snd_pcm_uframes_t)buffer; while (s.boundary * 2 <= (snd_pcm_uframes_t)0x7fffffff - (snd_pcm_uframes_t)buffer) s.boundary *= 2;
            if (doIoctl(fd_, SNDRV_PCM_IOCTL_SW_PARAMS, &s) < 0 || doIoctl(fd_, SNDRV_PCM_IOCTL_PREPARE, nullptr) < 0) return false;
            raw_.assign((size_t)(period * channels), 0); return true;
        }
        return false;
    }
    // One period of stereo, to outputs pair*2+1 and +2. Waits until the sound card takes it.
    bool write(const float* x, int pair)
    {
        const int a = pair * 2 + 1 < channels ? pair * 2 : 0;
        for (int i = 0; i < period; ++i) for (int c = 0; c < 2; ++c) { const float v = std::max(-1.f, std::min(1.f, x[i * 2 + c])); const size_t at = (size_t)(i * channels + a + c); if (s16) ((int16_t*)raw_.data())[at] = (int16_t)std::lround(v * 32767.f); else raw_[at] = (int32_t)std::lround((double)v * 2147483000.0); }
        snd_xferi t{}; t.buf = raw_.data(); t.frames = (snd_pcm_uframes_t)period;
        for (int k = 0; k < 8; ++k) { if (doIoctl(fd_, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &t) == 0) return true; if (errno == EPIPE || errno == ESTRPIPE) { ++drops; if (doIoctl(fd_, SNDRV_PCM_IOCTL_PREPARE, nullptr) < 0) return false; } else if (errno != EAGAIN) return false; }
        return false;
    }
    void clearPairs() { std::fill(raw_.begin(), raw_.end(), 0); }
    void close() { if (fd_ >= 0) { doIoctl(fd_, SNDRV_PCM_IOCTL_DROP, nullptr); ::close(fd_); } fd_ = -1; }
    static inline const char* testPcm = nullptr;                           // tests: a pretend sound card
private:
    int fd_ = -1; std::vector<int32_t> raw_;
    static snd_interval& iv(snd_pcm_hw_params& p, int k) { return p.intervals[k - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL]; }
    static void exact(snd_pcm_hw_params& p, int k, unsigned v) { auto& i = iv(p, k); i.min = i.max = v; i.integer = 1; i.openmin = i.openmax = 0; }
    static void mask(snd_pcm_hw_params& p, int k, unsigned bit) { auto& m = p.masks[k - SNDRV_PCM_HW_PARAM_FIRST_MASK]; std::memset(&m, 0, sizeof m); m.bits[bit >> 5] = 1u << (bit & 31); }
    static void fill(snd_pcm_hw_params& p) { std::memset(&p, 0, sizeof p); for (auto& m : p.masks) std::memset(m.bits, 0xff, sizeof m.bits); for (auto& i : p.intervals) { i.min = 0; i.max = ~0u; } p.rmask = ~0u; p.info = ~0u; }
};

// ---- MIDI: the MPC's own pads, buttons and knobs, the MIDI sockets, and any keyboard that is plugged in --------------
struct Port { int fd = -1, card = 0, sub = 0; bool surface = false, out = false; std::string name; uint8_t status = 0, d[2] = {0, 0}; int have = 0; bool sysex = false; std::string queue; };
struct Message { int port; uint8_t status, a, b; };

class Midi {
public:
    std::vector<Port> ports; std::string model;                            // model: the name of the MPC's own control surface
    void openAll()
    {
        for (auto& c : cards()) for (int dev = 0; dev < 4; ++dev) {
            const std::string p = "/dev/snd/midiC" + std::to_string(c.num) + "D" + std::to_string(dev); if (access(p.c_str(), F_OK)) continue;
            const int ctl = ::open(("/dev/snd/controlC" + std::to_string(c.num)).c_str(), O_RDONLY | O_CLOEXEC);
            for (int sub = 0; sub < 8 && ports.size() < 24; ++sub) {
                int want = sub; if (ctl >= 0) doIoctl(ctl, SNDRV_CTL_IOCTL_RAWMIDI_PREFER_SUBDEVICE, &want); else if (sub) break;
                Port q; q.fd = ::open(p.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC); q.out = q.fd >= 0; if (q.fd < 0) q.fd = ::open(p.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (q.fd < 0) break;
                snd_rawmidi_info in{}; in.stream = SNDRV_RAWMIDI_STREAM_INPUT; const bool ok = doIoctl(q.fd, SNDRV_RAWMIDI_IOCTL_INFO, &in) == 0;
                if (ok && (int)in.subdevice != sub) { ::close(q.fd); break; }   // there are no more
                q.card = c.num; q.sub = sub; q.name = c.name + " " + (ok && in.subname[0] ? (const char*)in.subname : std::to_string(sub)); q.surface = c.controller && (contains(q.name, "Public") || contains(q.name, "Private") || (sub < 2 && !contains(q.name, "DIN") && !contains(q.name, "Port")));
                if (q.surface && model.empty()) model = c.name;
                std::fprintf(stderr, "midi: %s sub %d \"%s\"%s%s\n", p.c_str(), sub, q.name.c_str(), q.surface ? " (pads and buttons)" : "", q.out ? "" : " (input only)"); ports.push_back(q);
            }
            if (ctl >= 0) ::close(ctl);
        }
    }
    void addTest(const char* path) { Port q; q.fd = ::open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC); q.surface = q.out = true; q.name = path; model = "MPC LIVE III"; if (q.fd >= 0) ports.push_back(q); }
    template <class F> void read(int i, F&& got)
    {
        uint8_t b[256]; ssize_t n; Port& p = ports[(size_t)i];
        while ((n = ::read(p.fd, b, sizeof b)) > 0) for (ssize_t k = 0; k < n; ++k) {
            const uint8_t c = b[k]; if (c >= 0xf8) continue;
            if (c == 0xf0) { p.sysex = true; p.status = 0; continue; }
            if (c & 0x80) { p.sysex = false; p.status = c < 0xf0 ? c : 0; p.have = 0; continue; }
            if (p.sysex || !p.status) continue;
            p.d[p.have++] = c; const int need = (p.status & 0xe0) == 0xc0 ? 1 : 2; if (p.have < need) continue; p.have = 0; got(Message{i, p.status, p.d[0], need == 2 ? p.d[1] : (uint8_t)0});
        }
        if (n < 0 && errno == ENODEV) { ::close(p.fd); p.fd = -1; }
    }
    void send(const uint8_t* d, size_t n) { for (auto& p : ports) if (p.surface && p.out && p.fd >= 0 && p.queue.size() < 65536) p.queue.append((const char*)d, n); }   // one thread only, and never waits
    void flush() { for (auto& p : ports) if (!p.queue.empty() && p.fd >= 0) { const ssize_t r = ::write(p.fd, p.queue.data(), p.queue.size()); if (r > 0) p.queue.erase(0, (size_t)r); } }
    void close() { for (auto& p : ports) if (p.fd >= 0) ::close(p.fd); ports.clear(); }
};
} // namespace hw
