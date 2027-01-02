// menu.h - what opens when the card holds more than one app: Chop Lab, Luma 8, or back to Akai's software.
// SPDX-License-Identifier: MIT, Copyright (c) 2026 ECHOSCAPE
#pragma once
#include "control.h"
#include "hw/canvas.h"
#include <csignal>
#include <poll.h>

namespace menu {
enum Choice { akai = 0, chopLab = 11, luma = 12, off = 42 };              // card/autorun/autorun.sh knows these numbers
inline int run(const volatile sig_atomic_t& stop, volatile sig_atomic_t& power)
{
    struct Item { int code; const char *name, *what; uint32_t c; }; static const Item items[3] = {{chopLab, "CHOP LAB", "Chop a loop and flip it", 0xff4fb0}, {luma, "LUMA 8", "Pocket groovebox, eight lanes", 0x4fd6ff}, {akai, "Akai's software", "", 0x9aa0ad}};
    panel::Display scr; if (!scr.open()) return akai;
    hw::Midi surf; bool any = false; for (auto& p : panel::midiPorts(true)) any |= panel::openPort(surf, p, true); if (!any) { std::fprintf(stderr, "menu: no control surface\n"); return akai; }
    panel::Power button; button.open(); Canvas c; Lights lights(surf); Presses presses; int sel = 0, done = -1; bool dirty = true; double powerAt = -9; bool powerAsked = false;
    while (done < 0 && !stop) {
        alarm(30); const double t = now(); std::vector<pollfd> f; for (auto& p : surf.ports) f.push_back({p.fd, POLLIN, 0});
        if (poll(f.data(), f.size(), 30) > 0) for (size_t i = 0; i < f.size(); ++i) if (f[i].revents) surf.read((int)i, [&](const hw::Message& m) {
            if ((m.status & 15) == 9) { presses.shaken(t); const int p = padOf(m.a); if ((m.status & 0xf0) == 0x90 && m.b > 10 && p >= 0 && p < 3) { sel = p; done = items[p].code; } return; }
            if (m.status == 0xB0) { if (m.a == ccWheel && m.b) { sel = std::max(0, std::min(2, sel + (m.b <= 64 ? 1 : -1))); dirty = true; } else if (m.a != ccWheel) presses.shaken(t); return; }
            if ((m.status & 0xe0) != 0x80) return;
            presses.message(m, t, true, [&](int n) { if (n == bPush || n == bPlay) done = items[sel].code; else if (n >= b1 && n <= b3) { sel = n - b1; done = items[sel].code; } }, [](int) {});
        });
        if (!surf.ports.empty() && surf.ports[0].fd < 0) { std::fprintf(stderr, "menu: the control surface went away\n"); break; }
        if (button.pressed() || power) { power = 0; if (t - powerAt < 4) done = off; powerAt = t; powerAsked = dirty = true; }
        if (powerAsked && t - powerAt > 4) { powerAsked = false; dirty = true; }
        for (int i = 0; i < 16; ++i) lights.pad(i, i < 3 ? items[i].c : 0, i < 3 ? (i == sel ? 255 : 90) : 0);
        for (int b : {b1, b2, b3}) lights.led(b, b - b1 == sel ? 2 : 1);
        lights.led(bPlay, 1); surf.flush(); if (!dirty && done < 0) continue;
        dirty = false; c.rect(0, 0, c.W, c.H, 0x0e0f12);
        static const char* const top[3] = {"Chop Lab", "Luma 8", "Akai"};
        for (int i = 0; i < 3; ++i) { c.box(2 + i * 107, 0, 102, 21, 5, i == sel ? items[i].c : 0x1f2027); c.text(kText, 53 + i * 107, 10, top[i], i == sel ? 0x0e0f12 : 0xe9e9ee, Canvas::Centre); }
        for (int i = 0; i < 3; ++i) {
            const int y = 30 + i * 70, h = i < 2 ? 62 : 36; const bool on = i == sel; c.card(6, y, 308, h, 9, on ? 0x2a2c35 : 0x17181d, on ? items[i].c : 0x2a2c35, 2);
            c.box(18, y + h / 2 - 12, 24, 24, 6, items[i].c); c.text(kBold, 30, y + h / 2, std::to_string(i + 1), 0x0e0f12, Canvas::Centre);
            c.text(i < 2 ? kTitle : kName, 54, y + (i < 2 ? 22 : 17), items[i].name, 0xf4f4f8); c.text(kTiny, 54, y + 43, items[i].what, 0x9aa0ad);
        }
        c.text(kTiny, 160, 222, powerAsked ? "Press POWER again to switch off" : "Hit pad 1, 2 or 3, or turn the dial and push it", powerAsked ? 0xff5a5a : 0x9aa0ad, Canvas::Centre);
        if (done >= 0) { c.rect(0, 0, c.W, c.H, 0x0e0f12); c.text(kTitle, 160, 118, done == off ? "Switching off" : done == akai ? "Starting Akai's software" : "Opening " + std::string(items[sel].name), 0xf4f4f8, Canvas::Centre, 310); }
        scr.show(c.px.data(), 0, 0, c.W, c.H);
    }
    lights.off(); surf.close(); button.close(); scr.close(); return done < 0 ? (int)akai : done;
}
}
