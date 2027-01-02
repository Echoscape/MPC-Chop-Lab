// panel.h - the MPC Sample itself: its screen, its control surface, its sound card and its power button.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
// The way to the screen, the surface and the power button follows MAGPIE's hardware layer (firmware/src/hal/, MIT License,
// Copyright (c) 2026 thoughtgrain and MAGPIE contributors), which runs on a real MPC Sample. See MAGPIE-LICENSE.txt.
#pragma once
#include "screen.h"
#include "sound.h"
#include <dirent.h>
#include <linux/fb.h>
#include <linux/input.h>

namespace panel {
constexpr int W = screen::W, H = screen::H;
inline int io(int fd, unsigned long req, void* arg) { int r; do r = ::ioctl(fd, (int)req, arg); while (r < 0 && (errno == EINTR || errno == EAGAIN)); return r; }

// ---- the screen: 320x240 over a slow (SPI) link, so the kernel has to be told which part changed ----------------------
class Display {
public:
    ~Display() { close(); }
    const char* name() const { return fd_ < 0 && !map_ ? "none" : drm_ ? "drm" : "framebuffer"; }
    bool open()
    {
        if (const char* t = std::getenv("SAMPLE_FB")) { const int f = ::open(t, O_RDWR); if (f < 0) return false; len_ = W * H * 4; pitch_ = W * 4; void* m = mmap(nullptr, len_, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0); ::close(f); map_ = m == MAP_FAILED ? nullptr : (uint8_t*)m; return map_; }   // tests: a file
        for (int i = 0; i < 4; ++i) if (openDrm("/dev/dri/card" + std::to_string(i))) return true;
        return openFb();
    }
    void show(const uint32_t* px, int x, int y, int w, int h)
    {
        const int x1 = std::min(W, x + w), y1 = std::min(H, y + h); x = std::max(0, x); y = std::max(0, y); if (!map_ || x1 <= x || y1 <= y) return;
        for (int r = y; r < y1; ++r) std::memcpy(map_ + (size_t)r * pitch_ + (size_t)x * 4, px + r * W + x, (size_t)(x1 - x) * 4);
        if (!drm_) return;
        drm_clip_rect c{(unsigned short)x, (unsigned short)y, (unsigned short)x1, (unsigned short)y1}; drm_mode_fb_dirty_cmd d{}; d.fb_id = fb_; d.num_clips = 1; d.clips_ptr = (uintptr_t)&c;
        if (io(fd_, DRM_IOCTL_MODE_DIRTYFB, &d) < 0 && !told_) { told_ = true; std::fprintf(stderr, "screen: DIRTYFB: %s\n", std::strerror(errno)); }
    }
    void close()                                                          // lets go of everything, or Akai's software can't start
    {
        if (map_) munmap(map_, len_);
        map_ = nullptr;
        if (fd_ >= 0 && fb_) io(fd_, DRM_IOCTL_MODE_RMFB, &fb_);
        if (fd_ >= 0 && handle_) { drm_mode_destroy_dumb d{handle_}; io(fd_, DRM_IOCTL_MODE_DESTROY_DUMB, &d); }
        if (fd_ >= 0) { if (drm_) io(fd_, DRM_IOCTL_DROP_MASTER, nullptr); ::close(fd_); }
        fd_ = -1; fb_ = handle_ = 0; drm_ = false;
    }
private:
    int fd_ = -1; uint32_t fb_ = 0, handle_ = 0; uint8_t* map_ = nullptr; size_t len_ = 0, pitch_ = 0; bool drm_ = false, told_ = false;
    bool no(const char* what) { std::fprintf(stderr, "screen: %s: %s\n", what, std::strerror(errno)); close(); return false; }
    bool openDrm(const std::string& path)
    {
        fd_ = ::open(path.c_str(), O_RDWR | O_CLOEXEC); if (fd_ < 0) return false;
        bool mine = false; for (int i = 0; i < 100 && !mine; ++i) { mine = io(fd_, DRM_IOCTL_SET_MASTER, nullptr) == 0; if (mine || (errno != EBUSY && errno != EINVAL)) break; screen::nap(30); }   // Akai's software may hold it for a moment after it is stopped
        if (!mine) return no("can't take the screen");
        drm_ = true; uint32_t crtcs[8]{}, conns[8]{}, encs[8]{}; drm_mode_card_res res{}; res.crtc_id_ptr = (uintptr_t)crtcs; res.connector_id_ptr = (uintptr_t)conns; res.encoder_id_ptr = (uintptr_t)encs; res.count_crtcs = res.count_connectors = res.count_encoders = 8;
        if (io(fd_, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0 || !res.count_crtcs || !res.count_connectors) return no("no outputs");
        drm_mode_modeinfo mode{}; uint32_t conn = 0, enc = 0;
        for (uint32_t c = 0; c < std::min(res.count_connectors, 8u) && !conn; ++c) {
            drm_mode_modeinfo modes[16]{}; drm_mode_get_connector q{}; q.connector_id = conns[c]; q.count_modes = 16; q.modes_ptr = (uintptr_t)modes; if (io(fd_, DRM_IOCTL_MODE_GETCONNECTOR, &q) < 0) continue;
            for (uint32_t m = 0; m < std::min(q.count_modes, 16u); ++m) if (modes[m].hdisplay == W && modes[m].vdisplay == H) { mode = modes[m]; conn = conns[c]; enc = q.encoder_id; break; }
        }
        if (!conn) { errno = ENODEV; return no("no 320x240 screen"); }
        uint32_t crtc = crtcs[0]; if (enc) { drm_mode_get_encoder e{}; e.encoder_id = enc; if (io(fd_, DRM_IOCTL_MODE_GETENCODER, &e) == 0 && e.crtc_id) crtc = e.crtc_id; }
        drm_mode_create_dumb cd{}; cd.width = W; cd.height = H; cd.bpp = 32; if (io(fd_, DRM_IOCTL_MODE_CREATE_DUMB, &cd) < 0) return no("no buffer"); handle_ = cd.handle;
        drm_mode_fb_cmd2 add{}; add.width = W; add.height = H; add.pixel_format = 0x34325258; add.handles[0] = cd.handle; add.pitches[0] = cd.pitch; if (io(fd_, DRM_IOCTL_MODE_ADDFB2, &add) < 0) return no("can't use the buffer"); fb_ = add.fb_id;
        drm_mode_map_dumb md{}; md.handle = cd.handle; if (io(fd_, DRM_IOCTL_MODE_MAP_DUMB, &md) < 0) return no("can't map the buffer");
        void* m = mmap(nullptr, (size_t)cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, (off_t)md.offset); if (m == MAP_FAILED) return no("can't map the buffer"); map_ = (uint8_t*)m; len_ = (size_t)cd.size; pitch_ = cd.pitch; std::memset(map_, 0, len_);
        drm_mode_crtc set{}; set.crtc_id = crtc; set.fb_id = fb_; set.set_connectors_ptr = (uintptr_t)&conn; set.count_connectors = 1; set.mode = mode; set.mode_valid = 1; if (io(fd_, DRM_IOCTL_MODE_SETCRTC, &set) < 0) return no("can't show the buffer");
        std::fprintf(stderr, "screen: %s, pitch %zu\n", path.c_str(), pitch_); return true;
    }
    bool openFb()
    {
        fd_ = ::open("/dev/fb0", O_RDWR | O_CLOEXEC); if (fd_ < 0) return no("/dev/fb0"); fb_var_screeninfo v{}; fb_fix_screeninfo f{};
        if (io(fd_, FBIOGET_VSCREENINFO, &v) < 0 || io(fd_, FBIOGET_FSCREENINFO, &f) < 0 || v.xres != (unsigned)W || v.yres != (unsigned)H || v.bits_per_pixel != 32) { errno = ENODEV; return no("/dev/fb0 is not 320x240"); }
        void* m = mmap(nullptr, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0); if (m == MAP_FAILED) return no("/dev/fb0"); map_ = (uint8_t*)m; len_ = f.smem_len; pitch_ = f.line_length; std::fprintf(stderr, "screen: /dev/fb0\n"); return true;
    }
};

// ---- MIDI: the pads, buttons and knobs are a MIDI port called "Control Surface"; every other port is a jack or USB ------
struct PortName { std::string path, name; };
inline std::vector<PortName> midiPorts(bool surface)
{
    std::vector<PortName> v; if (const char* t = std::getenv(surface ? "SAMPLE_SURFACE" : "SAMPLE_KEYS")) { if (*t) v.push_back({t, t}); return v; }
    if (std::getenv("SAMPLE_SURFACE")) return v;
    for (int c = 0; c < 16; ++c) {
        const std::string dir = "/proc/asound/card" + std::to_string(c); DIR* d = opendir(dir.c_str()); if (!d) continue;
        while (const dirent* e = readdir(d)) if (!std::strncmp(e->d_name, "midi", 4)) {
            char b[200] = {}; if (FILE* f = std::fopen((dir + "/" + e->d_name).c_str(), "r")) { if (!std::fgets(b, sizeof b, f)) b[0] = 0; std::fclose(f); } std::string n = b; while (!n.empty() && (n.back() == '\n' || n.back() == ' ')) n.pop_back();
            if (hw::contains(n, "Control Surface") == surface) v.push_back({"/dev/snd/midiC" + std::to_string(c) + "D" + (e->d_name + 4), n});
        }
        closedir(d);
    }
    return v;
}
inline bool openPort(hw::Midi& m, const PortName& p, bool surface)
{
    hw::Port q; q.fd = ::open(p.path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC); q.out = q.fd >= 0; if (q.fd < 0) q.fd = ::open(p.path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (q.fd < 0) return false;
    q.surface = surface; q.name = p.path; m.ports.push_back(q); std::fprintf(stderr, "midi: %s (%s)%s\n", p.path.c_str(), p.name.c_str(), surface ? ": pads, knobs and buttons" : ""); return true;
}

// ---- sound: the headphones, line out and speaker are the card "I2S". The USB cable's audio is another card ------------
inline std::vector<hw::Output::Device> outputs()
{
    if (hw::Output::testPcm) return hw::Output::devices();
    std::vector<hw::Output::Device> v; for (auto& c : hw::cards()) if (hw::contains(c.id + " " + c.name, "I2S") && access(("/dev/snd/pcmC" + std::to_string(c.num) + "D0p").c_str(), F_OK) == 0) v.push_back({c.num, 0, c.name, 0}); return v;
}

// ---- the power button: held by the app while it runs, or the MPC could switch off before the work is saved ----------------
class Power {
public:
    void open()
    {
        for (int i = 0; i < 32; ++i) {
            const int f = ::open(("/dev/input/event" + std::to_string(i)).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (f < 0) continue; unsigned char k[KEY_MAX / 8 + 1] = {};
            if (io(f, EVIOCGBIT(EV_KEY, sizeof k), k) < 0 || !(k[KEY_POWER / 8] >> (KEY_POWER % 8) & 1)) { ::close(f); continue; } ::ioctl(f, (int)EVIOCGRAB, 1); fds_.push_back(f);
        }
    }
    bool pressed() { bool yes = false; for (int f : fds_) { input_event e[8]; ssize_t n; while ((n = ::read(f, e, sizeof e)) > 0) for (size_t i = 0; i < (size_t)n / sizeof *e; ++i) yes |= e[i].type == EV_KEY && e[i].code == KEY_POWER && e[i].value == 1; } return yes; }
    void close() { for (int f : fds_) { ::ioctl(f, (int)EVIOCGRAB, 0); ::close(f); } fds_.clear(); }
private:
    std::vector<int> fds_;
};
} // namespace panel
