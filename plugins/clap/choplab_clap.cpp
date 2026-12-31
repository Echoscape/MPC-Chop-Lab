// choplab_clap.cpp - ECHOSCAPE Chop Lab as a CLAP instrument (Bitwig, Reaper, FL Studio, ...).
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
//
// Same engine as the MPC plugin (engine/chop_engine.h). Notes from C1 (MIDI 36) up play the
// slices of the current bank; hold the Flip note (C0, MIDI 24) to hear the chops rearranged in
// time with the host. The host shows the parameters in its own generic panel (no custom GUI).
//
// Samples: every .wav in
//   - the folder named by the CHOPLAB_SAMPLES environment variable
//   - Documents/Chop Lab Samples   (Windows: %USERPROFILE%\Documents, Linux: ~/Documents)
//   - ~/Chop Lab Samples           (Linux)
//   - "Chop Lab Samples" next to the .clap file
// Pick one with the Sample parameter (0 = the built-in demo loop).

#include <clap/clap.h>
#include "chop_engine.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
  #include <shlobj.h>
#else
  #include <dlfcn.h>
#endif

namespace {

using chop::kNumParams;

std::string moduleDir()
{
#if defined(_WIN32)
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&moduleDir, &m);
    wchar_t w[MAX_PATH * 2]; DWORD n = GetModuleFileNameW(m, w, MAX_PATH * 2);
    int len = WideCharToMultiByte(CP_UTF8, 0, w, (int)n, nullptr, 0, nullptr, nullptr);
    std::string s((size_t)len, 0); WideCharToMultiByte(CP_UTF8, 0, w, (int)n, &s[0], len, nullptr, nullptr);
    size_t p = s.find_last_of("\\/"); return p == std::string::npos ? std::string() : s.substr(0, p);
#else
    Dl_info info; if (!dladdr((void*)&moduleDir, &info) || !info.dli_fname) return {};
    std::string s = info.dli_fname; size_t p = s.find_last_of('/'); return p == std::string::npos ? std::string() : s.substr(0, p);
#endif
}

std::vector<std::string> sampleFolders()
{
    std::vector<std::string> d;
    if (const char* e = std::getenv("CHOPLAB_SAMPLES")) d.push_back(e);
#if defined(_WIN32)
    wchar_t* docs = nullptr;
    if (SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs) == S_OK) {
        int len = WideCharToMultiByte(CP_UTF8, 0, docs, -1, nullptr, 0, nullptr, nullptr);
        std::string s((size_t)std::max(0, len - 1), 0); WideCharToMultiByte(CP_UTF8, 0, docs, -1, &s[0], len, nullptr, nullptr);
        d.push_back(s + "\\Chop Lab Samples");
    }
    if (docs) CoTaskMemFree(docs);
    const std::string md = moduleDir(); if (!md.empty()) d.push_back(md + "\\Chop Lab Samples");
#else
    if (const char* h = std::getenv("HOME")) { d.push_back(std::string(h) + "/Documents/Chop Lab Samples"); d.push_back(std::string(h) + "/Chop Lab Samples"); }
    const std::string md = moduleDir(); if (!md.empty()) d.push_back(md + "/Chop Lab Samples");
#endif
    return d;
}

struct Plug {
    clap_plugin_t plugin;
    const clap_host_t* host = nullptr;
    chop::Engine engine;
    std::atomic<float> value[kNumParams];
    std::atomic<bool> rescanPending{false};
    chop::MidiIn ev[2048];
};

Plug* self(const clap_plugin_t* p) { return (Plug*)p->plugin_data; }

std::string valueText(Plug* s, int i, float v)
{
    const auto& d = chop::params()[(size_t)i];
    char b[96];
    switch (i) {
        case chop::pSample: return s->engine.sampleName((int)std::lround(v));
        case chop::pBaseNote: case chop::pFlipNote: return chop::noteName((int)std::lround(v));
        case chop::pBpm:
            if (v < 40.f) std::snprintf(b, sizeof b, "Auto %.1f", (double)s->engine.detectedBpm()); else std::snprintf(b, sizeof b, "%.1f", (double)v);
            return b;
        case chop::pKeyLock: {
            const int k = s->engine.detectedKey(), sel = (int)std::lround(v);
            std::string det = k < 0 ? "?" : std::string(chop::kNoteNames[k % 12]) + (k >= 12 ? "m" : "");
            return sel == 0 ? "Off (" + det + ")" : std::string(chop::kNoteNames[(sel - 1) % 12]) + " (from " + det + ")";
        }
        case chop::pEditChop: return s->engine.editChopText(v);
        case chop::pChopStart: return s->engine.chopStartText(v);
        case chop::pRecipe: return s->engine.recipeText(v);
        case chop::pChopMode:
            std::snprintf(b, sizeof b, "%s (%d slices)", d.choices[(size_t)std::max(0, std::min(6, (int)std::lround(v)))], s->engine.numSlices());
            return b;
        default: break;
    }
    switch (d.kind) {
        case chop::Kind::Bool: return v >= 0.5f ? "On" : "Off";
        case chop::Kind::Choice: return d.choices[(size_t)std::max(0, std::min((int)d.choices.size() - 1, (int)std::lround(v)))];
        case chop::Kind::Int: std::snprintf(b, sizeof b, "%d", (int)std::lround(v)); return b;
        default: std::snprintf(b, sizeof b, "%.*f %s", d.decimals, (double)v, d.unit); return b;
    }
}

void setValue(Plug* s, int i, double v)
{
    const auto& d = chop::params()[(size_t)i];
    v = std::max((double)d.min, std::min((double)d.max, v));
    if (d.kind != chop::Kind::Float) v = std::round(v);
    s->value[i].store((float)v); s->engine.setParam(i, (float)v);
}

void handleEvent(Plug* s, const clap_event_header_t* h, int& n)
{
    if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
    switch (h->type) {
        case CLAP_EVENT_PARAM_VALUE: {
            auto* e = (const clap_event_param_value_t*)h;
            if (e->param_id < (clap_id)kNumParams) setValue(s, (int)e->param_id, e->value);
            break;
        }
        case CLAP_EVENT_NOTE_ON: case CLAP_EVENT_NOTE_OFF: {
            auto* e = (const clap_event_note_t*)h;
            if (e->key < 0 || e->key > 127 || n >= 2048) break;
            const bool on = h->type == CLAP_EVENT_NOTE_ON && e->velocity > 0;
            s->ev[n++] = {(int)h->time, (uint8_t)(on ? 0x90 : 0x80), (uint8_t)e->key, (uint8_t)(on ? std::max(1, (int)std::lround(e->velocity * 127)) : 0)};
            break;
        }
        case CLAP_EVENT_MIDI: {
            auto* e = (const clap_event_midi_t*)h;
            if (n < 2048) s->ev[n++] = {(int)h->time, e->data[0], e->data[1], e->data[2]};
            break;
        }
        default: break;
    }
}

// ---- plugin -------------------------------------------------------------------------------
bool p_init(const clap_plugin_t* p)
{
    Plug* s = self(p);
    for (int i = 0; i < kNumParams; ++i) { s->value[i].store(chop::params()[(size_t)i].def); s->engine.setParam(i, s->value[i].load()); }
    s->engine.setSampleFolders(sampleFolders());
    s->engine.setPublisher([s](int i, float v) {   // called on the engine's loader thread
        s->value[i].store(v); s->rescanPending.store(true); if (s->host) s->host->request_callback(s->host);
    });
    s->engine.start();
    return true;
}
void p_destroy(const clap_plugin_t* p) { Plug* s = self(p); s->engine.stop(); delete s; }
bool p_activate(const clap_plugin_t* p, double sr, uint32_t, uint32_t) { self(p)->engine.prepare(sr); return true; }
void p_deactivate(const clap_plugin_t*) {}
bool p_start(const clap_plugin_t*) { return true; }
void p_stop(const clap_plugin_t*) {}
void p_reset(const clap_plugin_t* p) { self(p)->engine.reset(); }

clap_process_status p_process(const clap_plugin_t* p, const clap_process_t* pr)
{
    Plug* s = self(p);
    const int restored = s->engine.takeIndexToPublish();
    if (restored >= 0) { s->value[chop::pSample].store((float)restored); s->rescanPending.store(true); if (s->host) s->host->request_callback(s->host); }
    int n = 0;
    const uint32_t ne = pr->in_events ? pr->in_events->size(pr->in_events) : 0;
    for (uint32_t i = 0; i < ne; ++i) handleEvent(s, pr->in_events->get(pr->in_events, i), n);
    chop::TransportIn tr;
    if (pr->transport) {
        tr.playing = (pr->transport->flags & CLAP_TRANSPORT_IS_PLAYING) != 0;
        tr.tempoValid = (pr->transport->flags & CLAP_TRANSPORT_HAS_TEMPO) != 0;
        tr.ppqValid = (pr->transport->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE) != 0;
        tr.bpm = pr->transport->tempo; tr.ppq = (double)pr->transport->song_pos_beats / (double)CLAP_BEATTIME_FACTOR;
    }
    if (pr->audio_outputs_count < 1 || pr->audio_outputs[0].channel_count < 1) return CLAP_PROCESS_CONTINUE;
    float* L = pr->audio_outputs[0].data32[0];
    float* R = pr->audio_outputs[0].channel_count > 1 ? pr->audio_outputs[0].data32[1] : L;
    const int frames = (int)pr->frames_count;
    std::fill(L, L + frames, 0.f); if (R != L) std::fill(R, R + frames, 0.f);
    for (int i = 0; i < n; ++i) s->ev[i].offset = std::max(0, std::min(frames - 1, s->ev[i].offset));
    s->engine.process(L, R, frames, s->ev, n, tr);
    return CLAP_PROCESS_CONTINUE;
}

// ---- params -------------------------------------------------------------------------------
uint32_t par_count(const clap_plugin_t*) { return kNumParams; }
bool par_info(const clap_plugin_t*, uint32_t i, clap_param_info_t* info)
{
    if (i >= (uint32_t)kNumParams) return false;
    const auto& d = chop::params()[i];
    std::memset(info, 0, sizeof *info);
    const int id = (int)i;
    info->id = i; info->flags = CLAP_PARAM_IS_AUTOMATABLE;
    if (d.kind != chop::Kind::Float) info->flags |= CLAP_PARAM_IS_STEPPED;
    if (d.kind == chop::Kind::Choice || d.kind == chop::Kind::Bool) info->flags |= CLAP_PARAM_IS_ENUM;
    std::snprintf(info->name, sizeof info->name, "%s", d.name);
    std::snprintf(info->module, sizeof info->module, "%s",
                  id >= chop::pRecipePack ? "Recipes" : id >= chop::pEditChop ? "Chop Edit" :
                  i <= chop::pBpm && (i == chop::pFlip || i == chop::pFlipSeed || i == chop::pFlipNote || i == chop::pSwing) ? "Flip" :
                  (i >= chop::pFiltType && i <= chop::pLofi) ? "FX" : (i >= chop::pPitch && i <= chop::pVelSens) ? "Voice" : "Chop");
    info->min_value = d.min; info->max_value = d.max; info->default_value = d.def;
    return true;
}
bool par_value(const clap_plugin_t* p, clap_id id, double* v) { if (id >= (clap_id)kNumParams) return false; *v = self(p)->value[id].load(); return true; }
bool par_v2t(const clap_plugin_t* p, clap_id id, double v, char* out, uint32_t cap)
{
    if (id >= (clap_id)kNumParams) return false;
    std::snprintf(out, cap, "%s", valueText(self(p), (int)id, (float)v).c_str()); return true;
}
bool par_t2v(const clap_plugin_t* p, clap_id id, const char* txt, double* v)
{
    if (id >= (clap_id)kNumParams) return false;
    const auto& d = chop::params()[id];
    for (size_t k = 0; k < d.choices.size(); ++k) if (!std::strcmp(txt, d.choices[k])) { *v = (double)k; return true; }
    char* end = nullptr; double x = std::strtod(txt, &end);
    if (id == chop::pChopStart && end != txt && !std::strchr(end, '%')) {   // a time: 1.234 or 0:01.234
        if (*end == ':') x = x * 60 + std::strtod(end + 1, nullptr);
        x = self(p)->engine.moveForSeconds(x);
    }
    if (id == chop::pEditChop) {   // A05, or Last
        if (!std::strncmp(txt, "Last", 4)) { *v = 0; return true; }
        const int bank = (txt[0] | 32) - 'a'; if (bank >= 0 && bank < 8) { *v = bank * 16 + std::max(1, std::atoi(txt + 1)); return true; }
    }
    if (id == chop::pRecipe && end == txt) {   // Off, or a recipe's name in the current pack
        if (!std::strcmp(txt, "Off")) { *v = 0; return true; }
        for (int k = 1; k <= chop::recipes::kPerPack; ++k) if (self(p)->engine.recipeText((float)k) == txt) { *v = k; return true; }
    }
    if (end == txt) return false;
    *v = x; return true;
}
void par_flush(const clap_plugin_t* p, const clap_input_events_t* in, const clap_output_events_t*)
{
    Plug* s = self(p); int n = 0;
    const uint32_t ne = in ? in->size(in) : 0;
    for (uint32_t i = 0; i < ne; ++i) { const auto* h = in->get(in, i); if (h->type == CLAP_EVENT_PARAM_VALUE) handleEvent(s, h, n); }
}
const clap_plugin_params_t s_params = {par_count, par_info, par_value, par_v2t, par_t2v, par_flush};

// ---- ports --------------------------------------------------------------------------------
uint32_t ap_count(const clap_plugin_t*, bool input) { return input ? 0 : 1; }
bool ap_get(const clap_plugin_t*, uint32_t i, bool input, clap_audio_port_info_t* info)
{
    if (input || i != 0) return false;
    std::memset(info, 0, sizeof *info);
    info->id = 0; std::snprintf(info->name, sizeof info->name, "Main"); info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = 2; info->port_type = CLAP_PORT_STEREO; info->in_place_pair = CLAP_INVALID_ID;
    return true;
}
const clap_plugin_audio_ports_t s_audio = {ap_count, ap_get};

uint32_t np_count(const clap_plugin_t*, bool input) { return input ? 1 : 0; }
bool np_get(const clap_plugin_t*, uint32_t i, bool input, clap_note_port_info_t* info)
{
    if (!input || i != 0) return false;
    std::memset(info, 0, sizeof *info);
    info->id = 0; info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI; info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
    std::snprintf(info->name, sizeof info->name, "Pads");
    return true;
}
const clap_plugin_note_ports_t s_notes = {np_count, np_get};

// ---- state: "CLB2" | u32 count | f32 values[count] | u32 nameLen | name | chop edits (2.7) ----
bool st_save(const clap_plugin_t* p, const clap_ostream_t* os)
{
    Plug* s = self(p);
    std::vector<uint8_t> b; auto put = [&](const void* d, size_t n) { b.insert(b.end(), (const uint8_t*)d, (const uint8_t*)d + n); };
    put("CLB2", 4); uint32_t c = kNumParams; put(&c, 4);
    for (int i = 0; i < kNumParams; ++i) { float v = s->value[i].load(); put(&v, 4); }
    const std::string name = s->engine.stateSampleName(); uint32_t nl = (uint32_t)name.size(); put(&nl, 4); put(name.data(), name.size());
    s->engine.saveEdits(b);   // 2.7; older versions stop reading at the name
    size_t off = 0;
    while (off < b.size()) { int64_t w = os->write(os, b.data() + off, b.size() - off); if (w <= 0) return false; off += (size_t)w; }
    return true;
}
bool st_load(const clap_plugin_t* p, const clap_istream_t* is)
{
    Plug* s = self(p);
    std::vector<uint8_t> b; uint8_t buf[4096];
    for (;;) { int64_t r = is->read(is, buf, sizeof buf); if (r < 0) return false; if (r == 0) break; b.insert(b.end(), buf, buf + r); }
    if (b.size() < 8 || std::memcmp(b.data(), "CLB2", 4)) return false;
    uint32_t c; std::memcpy(&c, b.data() + 4, 4); size_t pos = 8;
    for (uint32_t i = 0; i < c && pos + 4 <= b.size(); ++i, pos += 4) { float v; std::memcpy(&v, b.data() + pos, 4); if (i < (uint32_t)kNumParams) setValue(s, (int)i, v); }
    std::string name;
    if (pos + 4 <= b.size()) {
        uint32_t nl; std::memcpy(&nl, b.data() + pos, 4); pos += 4;
        if (pos + nl <= b.size()) { name.assign((const char*)b.data() + pos, nl); pos += nl; }
        else pos = b.size();
    }
    pos = std::min(pos, b.size());
    s->engine.loadEdits(b.data() + pos, b.size() - pos);
    s->engine.restoreSampleByName(name);
    if (s->host) { auto* hp = (const clap_host_params_t*)s->host->get_extension(s->host, CLAP_EXT_PARAMS); if (hp) hp->rescan(s->host, CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT); }
    return true;
}
const clap_plugin_state_t s_state = {st_save, st_load};

const void* p_ext(const clap_plugin_t*, const char* id)
{
    if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &s_params;
    if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &s_audio;
    if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &s_notes;
    if (!std::strcmp(id, CLAP_EXT_STATE)) return &s_state;
    return nullptr;
}
void p_main(const clap_plugin_t* p)
{
    Plug* s = self(p);
    if (s->rescanPending.exchange(false) && s->host) {
        auto* hp = (const clap_host_params_t*)s->host->get_extension(s->host, CLAP_EXT_PARAMS);
        if (hp) hp->rescan(s->host, CLAP_PARAM_RESCAN_VALUES | CLAP_PARAM_RESCAN_TEXT);
    }
}

const char* const kFeatures[] = {CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SAMPLER, CLAP_PLUGIN_FEATURE_DRUM_MACHINE, CLAP_PLUGIN_FEATURE_STEREO, nullptr};
const clap_plugin_descriptor_t kDesc = {
    CLAP_VERSION_INIT, "us.thumpermusic.choplab", "Chop Lab", "ECHOSCAPE", "https://www.thumpermusic.us/",
    "https://github.com/Echoscape/MPC-Chop-Lab", "https://ko-fi.com/jamiestarrmusic", "2.7.0",
    "Sample chopper: tempo, key and transient detection, 8 banks of 16 pads, editable chop starts, Flip rearranger, 2,100 recipes, lo-fi FX", kFeatures};

const clap_plugin_t* create(const clap_plugin_factory_t*, const clap_host_t* host, const char* id)
{
    if (std::strcmp(id, kDesc.id)) return nullptr;
    Plug* s = new Plug(); s->host = host;
    s->plugin.desc = &kDesc; s->plugin.plugin_data = s;
    s->plugin.init = p_init; s->plugin.destroy = p_destroy; s->plugin.activate = p_activate; s->plugin.deactivate = p_deactivate;
    s->plugin.start_processing = p_start; s->plugin.stop_processing = p_stop; s->plugin.reset = p_reset; s->plugin.process = p_process;
    s->plugin.get_extension = p_ext; s->plugin.on_main_thread = p_main;
    return &s->plugin;
}
uint32_t f_count(const clap_plugin_factory_t*) { return 1; }
const clap_plugin_descriptor_t* f_desc(const clap_plugin_factory_t*, uint32_t i) { return i == 0 ? &kDesc : nullptr; }
const clap_plugin_factory_t s_factory = {f_count, f_desc, create};

bool e_init(const char*) { return true; }
void e_deinit() {}
const void* e_factory(const char* id) { return !std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? &s_factory : nullptr; }

} // namespace

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, e_init, e_deinit, e_factory};
