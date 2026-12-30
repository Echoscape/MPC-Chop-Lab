// clap_host.cpp - a small CLAP test host for Chop Lab: descriptor, ports, params and text,
// note events (CLAP + MIDI dialects), flip with transport, sample switching, state round trip.
#include <clap/clap.h>
#include <dlfcn.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

static bool g_cb = false, g_rescan = false;
static void hp_rescan(const clap_host_t*, clap_param_rescan_flags) { g_rescan = true; }
static void hp_clear(const clap_host_t*, clap_id, clap_param_clear_flags) {}
static void hp_flush(const clap_host_t*) {}
static const clap_host_params_t HP = {hp_rescan, hp_clear, hp_flush};
static const void* h_ext(const clap_host_t*, const char* id) { return !std::strcmp(id, CLAP_EXT_PARAMS) ? &HP : nullptr; }
static void h_req(const clap_host_t*) {}
static void h_cb(const clap_host_t*) { g_cb = true; }
static clap_host_t HOST = {CLAP_VERSION_INIT, nullptr, "testhost", "x", "", "1", h_ext, h_req, h_req, h_cb};

union Ev { clap_event_header_t h; clap_event_note_t n; clap_event_param_value_t p; clap_event_midi_t m; };
struct In { std::vector<Ev> v; };
static uint32_t in_size(const clap_input_events_t* l) { return (uint32_t)((In*)l->ctx)->v.size(); }
static const clap_event_header_t* in_get(const clap_input_events_t* l, uint32_t i) { return &((In*)l->ctx)->v[i].h; }
static bool out_push(const clap_output_events_t*, const clap_event_header_t*) { return true; }
static Ev note(bool on, int key, double vel, uint32_t t) { Ev e{}; e.n.header.size = sizeof(clap_event_note_t); e.n.header.time = t; e.n.header.type = on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF; e.n.key = (int16_t)key; e.n.velocity = vel; e.n.note_id = -1; e.n.channel = 0; return e; }
static Ev pv(clap_id id, double v) { Ev e{}; e.p.header.size = sizeof(clap_event_param_value_t); e.p.header.type = CLAP_EVENT_PARAM_VALUE; e.p.param_id = id; e.p.value = v; e.p.note_id = -1; e.p.port_index = -1; e.p.channel = -1; e.p.key = -1; return e; }
static Ev midi(uint8_t a, uint8_t b, uint8_t c, uint32_t t) { Ev e{}; e.m.header.size = sizeof(clap_event_midi_t); e.m.header.type = CLAP_EVENT_MIDI; e.m.header.time = t; e.m.data[0] = a; e.m.data[1] = b; e.m.data[2] = c; return e; }
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

int main(int, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    void* lib = dlopen(argv[1], RTLD_NOW); if (!lib) { std::printf("dlopen: %s\n", dlerror()); return 1; }
    auto* entry = (const clap_plugin_entry_t*)dlsym(lib, "clap_entry"); entry->init(argv[1]);
    auto* fac = (const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    auto* d = fac->get_plugin_descriptor(fac, 0); std::printf("plugin: %s by %s v%s [%s, %s]\n", d->name, d->vendor, d->version, d->features[0], d->features[1]);
    auto* pl = fac->create_plugin(fac, &HOST, d->id); CHECK(pl && pl->init(pl), "init");
    auto* params = (const clap_plugin_params_t*)pl->get_extension(pl, CLAP_EXT_PARAMS);
    auto* state = (const clap_plugin_state_t*)pl->get_extension(pl, CLAP_EXT_STATE);
    auto* ap = (const clap_plugin_audio_ports_t*)pl->get_extension(pl, CLAP_EXT_AUDIO_PORTS);
    auto* np = (const clap_plugin_note_ports_t*)pl->get_extension(pl, CLAP_EXT_NOTE_PORTS);
    CHECK(ap && ap->count(pl, false) == 1 && ap->count(pl, true) == 0, "audio ports");
    CHECK(np && np->count(pl, true) == 1, "note ports");
    char txt[256]; const uint32_t n = params->count(pl); std::printf("params: %u\n", n); CHECK(n == 32, "param count");
    for (uint32_t i = 0; i < n; i++) { clap_param_info_t info; params->get_info(pl, i, &info); double v; params->get_value(pl, info.id, &v); params->value_to_text(pl, info.id, v, txt, sizeof txt); std::printf("  [%2u] %-12s %-6s = %s\n", i, info.name, info.module, txt); }
    pl->activate(pl, 44100, 32, 2048); pl->start_processing(pl);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    std::vector<float> L(2048), R(2048); float* chans[2] = {L.data(), R.data()};
    clap_audio_buffer_t out{}; out.data32 = chans; out.channel_count = 2;
    double beat = 0;
    auto run = [&](double secs, std::vector<Ev> evs, bool playing, double bpm, uint32_t block) {
        In in; clap_input_events_t ie{&in, in_size, in_get}; clap_output_events_t oe{nullptr, out_push};
        clap_event_transport_t tr{}; tr.header.size = sizeof tr; tr.header.type = CLAP_EVENT_TRANSPORT; tr.tempo = bpm;
        tr.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | (playing ? CLAP_TRANSPORT_IS_PLAYING : 0);
        const int blocks = (int)(secs * 44100 / block); double e2 = 0; size_t cnt = 0; bool bad = false;
        for (int b = 0; b < blocks; b++) {
            in.v.clear(); for (auto& e : evs) if (e.h.time >= (uint32_t)b * block && e.h.time < (uint32_t)(b + 1) * block) { Ev x = e; x.h.time -= b * block; in.v.push_back(x); }
            tr.song_pos_beats = (clap_beattime)std::llround(beat * CLAP_BEATTIME_FACTOR);
            clap_process_t pr{}; pr.steady_time = -1; pr.frames_count = block; pr.transport = &tr; pr.in_events = &ie; pr.out_events = &oe; pr.audio_outputs = &out; pr.audio_outputs_count = 1;
            pl->process(pl, &pr);
            for (uint32_t i = 0; i < block; i++) { if (!std::isfinite(L[i])) bad = true; e2 += L[i] * L[i]; ++cnt; }
            if (g_cb) { g_cb = false; pl->on_main_thread(pl); }
            if (playing) beat += block / 44100.0 * bpm / 60.0;
        }
        CHECK(!bad, "NaN"); return std::sqrt(e2 / std::max<size_t>(1, cnt));
    };
    double r = run(0.3, {}, false, 120, 512); std::printf("silence %.5f\n", r); CHECK(r < 1e-6, "silence");
    std::vector<Ev> pads; for (int k = 0; k < 16; k++) { pads.push_back(note(true, 36 + k, 0.8, (uint32_t)(k * 0.2 * 44100))); pads.push_back(note(false, 36 + k, 0, (uint32_t)(k * 0.2 * 44100 + 4000))); }
    r = run(3.5, pads, false, 120, 512); std::printf("pads (CLAP notes) rms %.4f\n", r); CHECK(r > 0.02, "pads");
    r = run(1.0, {midi(0x90, 36, 100, 10), midi(0x80, 36, 0, 30000)}, false, 120, 333); std::printf("pad (MIDI dialect) rms %.4f\n", r); CHECK(r > 0.01, "midi pad");
    r = run(2.5, {pv(20, 7), note(true, 24, 1.0, 0)}, true, 140, 256); std::printf("flip random @140 w/ transport rms %.4f\n", r); CHECK(r > 0.02, "flip");
    run(0.5, {note(false, 24, 0, 0), pv(20, 0)}, true, 140, 256);
    r = run(0.6, {pv(1, 1)}, false, 120, 512); std::this_thread::sleep_for(std::chrono::milliseconds(800));
    double v; params->get_value(pl, 1, &v); params->value_to_text(pl, 1, v, txt, sizeof txt); std::printf("Sample -> %s\n", txt);
    params->value_to_text(pl, 24, 0, txt, sizeof txt); std::printf("BPM -> %s\n", txt);
    params->value_to_text(pl, 2, 3, txt, sizeof txt); std::printf("Chop Mode 3 -> %s\n", txt);
    // flush (inactive-style param change), then state round trip restores the file by name
    In fin; fin.v = {pv(16, 80)}; clap_input_events_t fie{&fin, in_size, in_get}; clap_output_events_t foe{nullptr, out_push}; params->flush(pl, &fie, &foe);
    std::vector<char> blob; clap_ostream_t os{&blob, [](const clap_ostream_t* s, const void* b, uint64_t k) -> int64_t { auto* vv = (std::vector<char>*)s->ctx; vv->insert(vv->end(), (const char*)b, (const char*)b + k); return (int64_t)k; }};
    CHECK(state->save(pl, &os), "save");
    run(0.2, {pv(1, 0), pv(16, 10)}, false, 120, 512); std::this_thread::sleep_for(std::chrono::milliseconds(400));
    struct Rd { std::vector<char>* b; size_t p; } rd{&blob, 0};
    clap_istream_t is{&rd, [](const clap_istream_t* s, void* b, uint64_t k) -> int64_t { auto* q = (Rd*)s->ctx; size_t m = std::min<size_t>(k, q->b->size() - q->p); std::memcpy(b, q->b->data() + q->p, m); q->p += m; return (int64_t)m; }};
    CHECK(state->load(pl, &is), "load");
    std::this_thread::sleep_for(std::chrono::milliseconds(600)); run(0.2, {}, false, 120, 512);
    params->get_value(pl, 1, &v); params->value_to_text(pl, 1, v, txt, sizeof txt); double reso; params->get_value(pl, 16, &reso);
    std::printf("after state load: Sample=%s resonance=%.0f (state %zu bytes, host rescan %s)\n", txt, reso, blob.size(), g_rescan ? "yes" : "no");
    CHECK(std::string(txt) == "Test Loop 100 C" && std::fabs(reso - 80) < 0.01, "state round trip");
    pl->stop_processing(pl); pl->deactivate(pl); pl->destroy(pl); entry->deinit();
    std::printf(fails ? "FAILURES: %d\n" : "ALL OK\n", fails); return fails ? 1 : 0;
}
