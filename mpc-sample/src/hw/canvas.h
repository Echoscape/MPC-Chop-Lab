// canvas.h - a picture in memory (1280x800, or 320x240 on the MPC Sample): boxes, letters, lines and dials. Everything is clipped, so a small part is quick to redraw.
// SPDX-License-Identifier: MIT, Copyright (c) 2026 ECHOSCAPE
#pragma once
#include "assets_gen.h"
#include "screen.h"
#include <cmath>
extern "C" const unsigned char kLetters[];
__asm__(".section .rodata\n.global kLetters\nkLetters:\n.incbin \"" ASSETS "\"\n.previous\n");

struct Canvas {
    static constexpr int W = screen::W, H = screen::H; std::vector<uint32_t> px = std::vector<uint32_t>((size_t)(W * H)); int x0 = 0, y0 = 0, x1 = W, y1 = H;
    void clip(int x, int y, int w, int h) { x0 = std::max(0, x); y0 = std::max(0, y); x1 = std::min(W, x + w); y1 = std::min(H, y + h); }
    bool out(int x, int y, int w, int h) const { return x >= x1 || y >= y1 || x + w <= x0 || y + h <= y0; }
    static uint32_t mix(uint32_t d, uint32_t c, int a) { const uint32_t rb = ((d & 0xff00ff) * (uint32_t)(256 - a) + (c & 0xff00ff) * (uint32_t)a) >> 8, g = ((d & 0xff00) * (uint32_t)(256 - a) + (c & 0xff00) * (uint32_t)a) >> 8; return (rb & 0xff00ff) | (g & 0xff00); }
    void dot(int x, int y, uint32_t c, int a) { if (x < x0 || y < y0 || x >= x1 || y >= y1 || a <= 0) return; uint32_t& d = px[(size_t)(y * W + x)]; d = a >= 255 ? c : mix(d, c, a); }
    void row(int x, int y, int w, uint32_t c, int a) { if (y < y0 || y >= y1) return; const int b = std::min(x1, x + w); x = std::max(x, x0); if (b <= x) return; uint32_t* d = &px[(size_t)(y * W + x)]; if (a >= 255) std::fill(d, d + (b - x), c); else for (int i = x; i < b; ++i, ++d) *d = mix(*d, c, a); }
    void rect(int x, int y, int w, int h, uint32_t c, int a = 255) { for (int j = std::max(y, y0); j < std::min(y + h, y1); ++j) row(x, j, w, c, a); }
    void box(int x, int y, int w, int h, int r, uint32_t c, int a = 255)  // filled, with round corners
    {
        if (out(x, y, w, h) || w <= 0 || h <= 0) return; r = std::min(r, std::min(w, h) / 2);
        for (int j = std::max(0, y0 - y); j < std::min(h, y1 - y); ++j) {
            const int k = std::min(j, h - 1 - j); if (k >= r) { row(x, y + j, w, c, a); continue; }
            const float dy = (float)r - (float)k - .5f, in = (float)r - std::sqrt(std::max(0.f, (float)(r * r) - dy * dy)); const int f = (int)in; const int e = (int)((1 - (in - (float)f)) * (float)a);
            dot(x + f, y + j, c, e); dot(x + w - 1 - f, y + j, c, e); row(x + f + 1, y + j, w - 2 * f - 2, c, a);
        }
    }
    void card(int x, int y, int w, int h, int r, uint32_t fill, uint32_t edge, int line = 1) { box(x, y, w, h, r, edge); box(x + line, y + line, w - 2 * line, h - 2 * line, r - line, fill); }
    static unsigned next(const char*& s) { const unsigned char c = (unsigned char)*s++; if (c < 0x80) return c; int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1; unsigned v = c & (0x3fu >> n); while (n-- && (*s & 0xc0) == 0x80) v = v << 6 | (unsigned)(*s++ & 0x3f); return v; }
    static const Glyph& glyph(int font, unsigned ch) { const unsigned *b = kChars, *e = kChars + sizeof kChars / sizeof *kChars; if (ch >= 32 && ch < 127) return kGlyphs[kFonts[font].first + (int)ch - 32]; const unsigned* f = std::find(b, e, ch); if (f == e) f = b + 31; return kGlyphs[kFonts[font].first + (f - b)]; }
    static int width(int font, const std::string& s) { int w = 0; for (const char* p = s.c_str(); *p;) w += glyph(font, next(p)).adv; return (w + 32) / 64; }
    static std::string fit(int font, std::string s, int w) { if (w <= 0 || width(font, s) <= w) return s; while (!s.empty() && width(font, s + "…") > w) { while (!s.empty() && (s.back() & 0xc0) == 0x80) s.pop_back(); if (!s.empty()) s.pop_back(); } return s + "…"; }
    enum { Left, Centre, Right };
    void text(int font, int x, int y, const std::string& str, uint32_t c, int side = Left, int maxW = 0, int a = 255)   // y: the middle of a capital letter
    {
        const std::string s = fit(font, str, maxW); const int w = width(font, s); if (side == Centre) x -= w / 2; else if (side == Right) x -= w; const int top = y + kFonts[font].cap / 2 - kFonts[font].ascent; if (out(x - 4, top, w + 8, kFonts[font].ascent * 3 / 2)) return; int pen = x * 64;
        for (const char* p = s.c_str(); *p;) { const Glyph& g = glyph(font, next(p)); const unsigned char* m = kLetters + g.off; const int gx = (pen + 32) / 64 + g.l; for (int j = 0; j < g.h; ++j) for (int i = 0; i < g.w; ++i) if (m[j * g.w + i]) dot(gx + i, top + g.t + j, c, m[j * g.w + i] * a / 255); pen += g.adv; }
    }
    void line(float ax, float ay, float bx, float by, float w, uint32_t c, int a)   // mostly flat lines, as in the live picture
    {
        if (bx < ax) { std::swap(ax, bx); std::swap(ay, by); } const float dx = bx - ax, dy = by - ay;
        if (std::fabs(dy) <= dx) { const float m = dx > 0 ? dy / dx : 0, hw = w * .5f * std::sqrt(1 + m * m); for (int x = (int)ax; x < (int)bx; ++x) { const float y = ay + m * ((float)x + .5f - ax); column(x, y - hw, y + hw, c, a); } }
        else { if (dy < 0) { std::swap(ax, bx); std::swap(ay, by); } const float m = (bx - ax) / (by - ay), hw = w * .5f * std::sqrt(1 + m * m); for (int y = (int)ay; y < (int)by; ++y) { const float x = ax + m * ((float)y + .5f - ay); for (int i = (int)std::floor(x - hw); i <= (int)(x + hw); ++i) dot(i, y, c, (int)((float)a * std::max(0.f, std::min((float)i + 1, x + hw) - std::max((float)i, x - hw)))); } }
    }
    void column(int x, float a, float b, uint32_t c, int al) { for (int y = (int)std::floor(a); y <= (int)b; ++y) dot(x, y, c, (int)((float)al * std::max(0.f, std::min((float)y + 1, b) - std::max((float)y, a)))); }
    void dial(int cx, int cy, int r, int w, float v, uint32_t from, uint32_t to, uint32_t off)   // three quarters of a ring
    {
        if (out(cx - r, cy - r, 2 * r, 2 * r)) return;
        for (int y = -r; y <= r; ++y) for (int x = -r; x <= r; ++x) { const float d = std::sqrt((float)(x * x + y * y)), e = std::min((float)r - d, d - (float)(r - w)) + .5f; if (e <= 0) continue; float t = std::atan2((float)-x, (float)y) / 6.2831853f; if (t < 0) t += 1; t = (t - .125f) / .75f; if (t < 0 || t > 1) continue; dot(cx + x, cy + y, t <= v ? mix(from, to, (int)(std::max(0.f, t * 2 - 1) * 255)) : off, (int)(std::min(1.f, e) * 255)); }
    }
    void tri(int x, int y, int s, uint32_t c, int dir = 0) { for (int i = 0; i < s; ++i) { const float h = (float)(dir == 0 ? s - i : i + 1) * .58f; column(x + i, (float)y - h, (float)y + h, c, 255); } }   // play, or pointing left
};
