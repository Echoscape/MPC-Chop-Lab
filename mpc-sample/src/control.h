// control.h - the MPC Sample's buttons, pads, knobs and lights: their numbers, and how to tell a real press from a shake.
// SPDX-License-Identifier: MIT, Copyright (c) 2026 ECHOSCAPE
#pragma once
#include "hw/panel.h"
#include <chrono>

enum Btn { bKnobFx = 0, bPadFx = 1, bSample = 6, bSeq = 7, bErase = 9, bRepeat = 11, b1 = 12, b2 = 13, b3 = 14, bBank = 35, bSelect = 36, bLevels = 40, bMute = 43, bShift = 49, bTap = 53, bPlus = 54, bMinus = 55, bSampleRec = 73, bLoop = 74, bChop = 75, bSeqRec = 80, bStop = 81, bPlay = 82, bPush = 111 };
enum Cc { ccK1 = 16, ccVolume = 19, ccFader = 20, ccBank = 57, ccMeterL = 83, ccWheel = 100 };
inline double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline int padOf(int note) { static const int map[16] = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53}; for (int i = 0; i < 16; ++i) if (map[i] == note) return i; return -1; }

// Most buttons: 1 dim, 2 white, 3 dim red, 4 red. PLAY is green and the record buttons are red.
class Lights {
public:
    explicit Lights(hw::Midi& m) : m_(m) { for (auto& x : led_) x = -1; for (auto& x : pad_) x = ~0u; }
    void led(int cc, int v) { if (led_[cc] == v) return; led_[cc] = v; const uint8_t d[3] = {0xB0, (uint8_t)cc, (uint8_t)v}; m_.send(d, 3); }
    void pad(int p, uint32_t c, int level)   // 0 to 15, and 16 = the PAD BANK button
    {
        const auto part = [&](int s) { return (c >> s & 255) * (uint32_t)std::min(255, level) / 512; }; const uint32_t x = part(16) << 16 | part(8) << 8 | part(0);
        if (pad_[p] == x) return;
        pad_[p] = x; const uint8_t d[12] = {0xF0, 0x47, 0x7F, 0x5C, 0x65, 0, 4, (uint8_t)p, (uint8_t)(x >> 16 & 127), (uint8_t)(x >> 8 & 127), (uint8_t)(x & 127), 0xF7}; m_.send(d, 12);
    }
    void off() { for (int p = 0; p < 17; ++p) pad(p, 0, 0); for (int i = 0; i < 128; ++i) if (led_[i] > 0) led(i, 0); for (int i = 0; i < 20; ++i) { m_.flush(); screen::nap(5); } }
private:
    hw::Midi& m_; int led_[128]; uint32_t pad_[17];
};

// Turning a knob or hitting a pad shakes the panel, which can then report presses nobody made, some without a release.
// So a press that arrives right after one of those, or one that "careful" names, only counts as a whole press: down, held, up.
class Presses {
public:
    void shaken(double t) { shaken_ = t; }
    template <class Down, class Up> void message(const hw::Message& m, double t, bool careful, Down&& down, Up&& up)
    {
        if ((m.status & 0xf0) == 0x90 && m.b) { if (m.b != 127) return; at_[m.a] = t; waits_[m.a] = careful || t - shaken_ < .1; if (!waits_[m.a]) down(m.a); }
        else { if (waits_[m.a] && at_[m.a] > 0 && t - at_[m.a] > .008) down(m.a); waits_[m.a] = false; at_[m.a] = 0; up(m.a); }
    }
private:
    double shaken_ = 0, at_[128] = {}; bool waits_[128] = {};
};
