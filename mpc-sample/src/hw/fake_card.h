// fake_card.h - tests only: a pretend sound card like a Live III's (54 outputs, 32 bit, 44.1 kHz, at most 3 periods), which keeps real time
// and writes outputs 1 and 2 to a file. SPDX-License-Identifier: MIT, Copyright (c) 2026 ECHOSCAPE
#pragma once
namespace fake {
#ifndef FAKE_CHANNELS
#define FAKE_CHANNELS 54
#define FAKE_PERIODS 3
#endif
constexpr int kCh = FAKE_CHANNELS; inline double due = 0; inline FILE* rec = nullptr; inline int per = 0;
inline int fail(int e) { errno = e; return -1; }
inline int card(int, unsigned long rq, void* arg)
{
    const unsigned long req = rq & 0xffffffffu; const auto iv = [&](int k) -> snd_interval& { return ((snd_pcm_hw_params*)arg)->intervals[k - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL]; };
    const auto cut = [&](int k, unsigned lo, unsigned hi) { auto& i = iv(k); i.min = std::max(i.min, lo); i.max = std::min(i.max, hi); return i.min <= i.max; };
    if (req == (SNDRV_PCM_IOCTL_HW_REFINE & 0xffffffffu) || req == (SNDRV_PCM_IOCTL_HW_PARAMS & 0xffffffffu)) {
        auto& p = *(snd_pcm_hw_params*)arg; auto& f = p.masks[SNDRV_PCM_HW_PARAM_FORMAT - SNDRV_PCM_HW_PARAM_FIRST_MASK]; if (!(f.bits[0] & 1u << SNDRV_PCM_FORMAT_S32_LE)) return fail(EINVAL); f.bits[0] = 1u << SNDRV_PCM_FORMAT_S32_LE; f.bits[1] = 0;
        if (!cut(SNDRV_PCM_HW_PARAM_CHANNELS, kCh, kCh) || !cut(SNDRV_PCM_HW_PARAM_RATE, 44100, 44100) || !cut(SNDRV_PCM_HW_PARAM_PERIOD_SIZE, 64, 1024) || !cut(SNDRV_PCM_HW_PARAM_PERIODS, 2, FAKE_PERIODS)) return fail(EINVAL);
        if (req == (SNDRV_PCM_IOCTL_HW_PARAMS & 0xffffffffu)) { per = (int)iv(SNDRV_PCM_HW_PARAM_PERIOD_SIZE).min; iv(SNDRV_PCM_HW_PARAM_BUFFER_SIZE).min = (unsigned)per * iv(SNDRV_PCM_HW_PARAM_PERIODS).min; } return 0;
    }
    if (req == (SNDRV_PCM_IOCTL_SW_PARAMS & 0xffffffffu)) { const auto& s = *(snd_pcm_sw_params*)arg; return s.boundary && s.avail_min ? 0 : fail(EINVAL); }
    if (req == (SNDRV_PCM_IOCTL_PREPARE & 0xffffffffu)) { due = 0; return 0; }
    if (req == (SNDRV_PCM_IOCTL_WRITEI_FRAMES & 0xffffffffu)) {
        auto& t = *(snd_xferi*)arg; const double n = now(); if (due == 0) due = n; const double len = (double)t.frames / 44100; if (n > due + len * FAKE_PERIODS && !std::getenv("SAMPLE_LOOSE")) { due = 0; return fail(EPIPE); } due += len; if (due - len * (FAKE_PERIODS - 1) > n) usleep((useconds_t)((due - len * (FAKE_PERIODS - 1) - n) * 1e6));
        const int32_t* x = (const int32_t*)t.buf; if (rec) { for (size_t i = 0; i < t.frames; ++i) std::fwrite(x + i * kCh, 4, 2, rec); std::fflush(rec); } t.result = (snd_pcm_sframes_t)t.frames; return 0;
    }
    if (req == (SNDRV_PCM_IOCTL_DROP & 0xffffffffu)) return 0; return fail(ENOTTY);
}
}
