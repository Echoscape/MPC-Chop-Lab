// ChopLab.cpp - ECHOSCAPE Chop Lab for Akai MPC (MPC Plugin SDK, VST2 ABI)
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
//
// A sample chopper instrument. Load a WAV (or the built-in demo loop), Chop Lab finds its tempo,
// key and transients, cuts it into slices and lays them across the pads: pad 1 plays slice 1 of
// the current bank, pad 2 slice 2, and so on (8 banks x 16 pads, like the Chop Lab app).
// Hold the Flip note (C0 by default) and Chop Lab replays the chops in a new order in time with the
// MPC's sequencer. Pick a Recipe (2,100 of them, in 21 packs) and the Flip note plays that instead.
// Hit a pad, then turn Chop Start / Start Fine to move where its chop begins.
//
// 2.8 has touch pages that show the loop, its chops and the 16 steps they are rearranged into (skin/). An MPC page can only
// show parameters, so everything on the screen is one: "shown" parameters the plugin sets for pictures and words to follow,
// and "tap" parameters the buttons set. They come after the engine's 34 and are never automated. Build with
// CHOP_NO_SCREEN to leave them out (plugins for other hosts).
//
// Samples (WAV and MP3): the Sample parameter lists what it finds in
//   1. "Chop Lab Samples", a folder beside your "VST2 Plugins" folder or at the top of any drive, and
//   2. Content/Samples inside the plugin folder.
// The FIND page also opens any folder on any drive. 32 seconds are loaded at a time; the page moves through longer files.
//
// All the DSP lives in engine/chop_engine.h (shared with the CLAP build); this file only adapts it
// to the MPC framework: parameters, MIDI, transport, state and value text.

#include "mpc_plugin.h"
#include "chop_engine.h"

#ifndef CHOP_NO_SCREEN
// Everything on the MPC's pages. The order is permanent (an MPC project keeps values by place): append only, and put any
// new sound parameter after these too.
namespace view {
using P = chop::Picture;
enum Id {
    vTool = chop::kNumParams,          // what a tap on a step does: a chop::Tool
    vTap,                              // x9 taps, see kTapSize. 0 = no finger
    vStep = vTap + chop::kNumTaps,     // shown: the step playing, 0 = none
    vSpot,                             // shown: where in the loop it is, 0 = silent
    vPadLit, vSelPad, vFlipLit, vCutLit, vPackLit, vRowLit, vFileLit,
    vTitle, vTempo, vKey, vFlipName, vChops, vPicked, vRecipePage, vFilePage,   // shown words
    vRowName, vRowTags = vRowName + P::kRows, vFile = vRowTags + P::kRows,
    vBar = vFile + P::kFiles, vTint = vBar + P::kCols, vNum = vTint + P::kCols,
    vChop = vNum + P::kCols, vStepBar = vChop + 16, vPitch = vStepBar + 64, vMark = vPitch + 16, vPad = vMark + 16,
    vCell = vPad + 16,
    // 2.9: shown on FIND
    vWhere = vCell + P::kRows * P::kCells, vPart, vKind, kTotal = vKind + P::kFiles
};
static const char* const kTapName[chop::kNumTaps] = {"Step Tap", "Wave Tap", "Pad Tap", "Flip Tap", "Cut Tap", "Pack Tap", "Row Tap", "File Tap", "Do Tap"};
static constexpr int kWords = vBar - vTitle + 2;
inline int word(int index) { return index >= vTitle && index < vBar ? index - vTitle : index == vWhere || index == vPart ? vBar - vTitle + index - vWhere : -1; }   // -1 = not words
static const int kTapSize[chop::kNumTaps] = {16, P::kCols, 16, 7, 7, chop::recipes::kNumPacks, P::kRows, P::kFiles, chop::kNumDos - 1};
}
#endif

class ChopLab : public mpc::Plugin
{
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Chop Lab";
        i.vendor = "ECHOSCAPE";
        i.uniqueId = MPC_FOURCC('E', 'c', 'C', 'L');   // == "uid" in plugin.json
        i.version = 2900;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 0;
        return i;
    }

    ChopLab() : mpc::Plugin(makeInfo())
    {
        for (const chop::ParamDef& d : chop::params())
        {
            mpc::Param p;
            switch (d.kind)
            {
                case chop::Kind::Float:
                    p = d.log ? mpc::logParam(d.id, d.name, d.min, d.max, d.def, d.unit, d.decimals)
                              : mpc::floatParam(d.id, d.name, d.min, d.max, d.def, d.unit, d.decimals);
                    break;
                case chop::Kind::Int:  p = mpc::intParam(d.id, d.name, (int)d.min, (int)d.max, (int)d.def, d.unit); break;
                case chop::Kind::Bool: p = mpc::boolParam(d.id, d.name, d.def >= 0.5f); break;
                case chop::Kind::Choice:
                {
                    std::vector<std::string> c(d.choices.begin(), d.choices.end());
                    p = mpc::choiceParam(d.id, d.name, c, (int)d.def);
                    break;
                }
            }
            if (std::string(d.id) == "attack") p.skew = 0.4f;
            addParam(p);
        }
#ifndef CHOP_NO_SCREEN
        addPageParams();
        engine_.enablePicture();
#endif
        // Sample folders: <drive>/Chop Lab Samples (beside "VST2 Plugins") and Content/Samples.
        std::vector<std::string> dirs;
        const std::string pf = mpc::pluginFolder();
        if (!pf.empty())
        {
            std::string up = pf;
            for (int k = 0; k < 2; ++k) { size_t s = up.find_last_of("/\\"); if (s != std::string::npos) up = up.substr(0, s); }
            dirs.push_back(up + "/Chop Lab Samples");
        }
        dirs.push_back(mpc::contentPath("Samples"));
        engine_.setSampleFolders(dirs);
        engine_.setPublisher([this](int i, float v) { publish(i, v); });   // called on the engine's loader thread
        engine_.start();
    }

    ~ChopLab() override
    {
#ifndef CHOP_NO_SCREEN
        quit_.store(true); if (screen_.joinable()) screen_.join();
#endif
        engine_.stop();
    }

    void prepare(double sampleRate, int) override
    {
        syncAll(); engine_.prepare(sampleRate);
#ifndef CHOP_NO_SCREEN
        // started here, not in the constructor: the MPC also makes instances only to read the plugin's details
        if (!screen_.joinable()) screen_ = std::thread([this] { screenLoop(); });
#endif
    }
    void reset() override { syncAll(); engine_.reset(); }
    void parameterChanged(int index, float plainValue) override
    {
        if (index < chop::kNumParams) { engine_.setParam(index, plainValue); return; }
#ifndef CHOP_NO_SCREEN
        const int k = (int)std::lround(plainValue);
        if (index == view::vTool) engine_.setTool(k);
        else if (index >= view::vTap && index < view::vStep && k > 0) {
            // The MPC sends one tap as two presses, 30-140 ms apart: the second one doesn't count.
            const int t = index - view::vTap;
            const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            if (lastTap_[t].load() == k && now - tapTime_[t].load() < 190) return;
            lastTap_[t].store(k); tapTime_[t].store(now); engine_.tap(t, k);
        }
#endif
    }

    void process(mpc::ProcessContext& ctx) override
    {
        takeRestored();

        for (int i = 0; i < ctx.numMidiEvents && i < kMaxEvents; ++i)
        {
            const mpc::MidiEvent& e = ctx.midi[i];
            midiBuf_[i] = {e.sampleOffset, e.data[0], e.data[1], e.data[2]};
        }
        const int nMidi = std::min(ctx.numMidiEvents, kMaxEvents);

        chop::TransportIn tr;
        tr.playing = ctx.transport.valid && ctx.transport.playing;
        tr.tempoValid = ctx.transport.valid && ctx.transport.tempoValid;
        tr.ppqValid = ctx.transport.valid && ctx.transport.ppqValid;
        tr.bpm = ctx.transport.bpm; tr.ppq = ctx.transport.ppqPos;

        float* L = ctx.outputs[0];
        float* R = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        std::fill(L, L + ctx.numFrames, 0.0f);
        if (R != L) std::fill(R, R + ctx.numFrames, 0.0f);
        engine_.process(L, R, ctx.numFrames, midiBuf_, nMidi, tr);
#ifndef CHOP_NO_SCREEN
        awake_.store(true, std::memory_order_relaxed);
#endif
    }

    bool formatValue(int index, float v, std::string& out) override
    {
#ifndef CHOP_NO_SCREEN
        if (const int w = view::word(index); w >= 0) { std::lock_guard<std::mutex> lk(wordsMu_); out = words_[w]; return true; }
#endif
        switch (index)
        {
            case chop::pSample:
            {
                out = engine_.sampleName((int)std::lround(v));
                if (out.size() > 24) out = out.substr(0, 23) + "~";
                return true;
            }
            case chop::pBaseNote:
            case chop::pFlipNote: out = chop::noteName((int)std::lround(v)); return true;
            case chop::pBpm:
            {
                char b[32];
                if (v < 40.0f) std::snprintf(b, sizeof b, "Auto %.1f", (double)engine_.detectedBpm());
                else std::snprintf(b, sizeof b, "%.1f", (double)v);
                out = b; return true;
            }
            case chop::pKeyLock:
            {
                const int k = engine_.detectedKey();
                const int sel = (int)std::lround(v);
                std::string det = k < 0 ? "?" : std::string(chop::kNoteNames[k % 12]) + (k >= 12 ? "m" : "");
                out = sel == 0 ? "Off (" + det + ")" : std::string(chop::kNoteNames[(sel - 1) % 12]) + " (from " + det + ")";
                return true;
            }
            case chop::pEditChop: out = engine_.editChopText(v); return true;
            case chop::pChopStart: out = engine_.chopStartText(v); return true;
            case chop::pRecipe: out = engine_.recipeText(v); return true;
            case chop::pFlip: if (!engine_.recipeOn()) return false; out = "Recipe"; return true;
            case chop::pChopMode:
            {
                if (engine_.recipeOn()) { out = "Recipe (" + std::to_string(engine_.numSlices()) + ")"; return true; }
                static const char* const m[7] = {"16 Equal", "32 Equal", "8 Equal", "Transient", "1/4 Beat", "1/8 Beat", "Bars"};
                char b[48]; std::snprintf(b, sizeof b, "%s (%d)", m[std::max(0, std::min(6, (int)std::lround(v)))], engine_.numSlices());
                out = b; return true;
            }
            default: return false;
        }
    }

    // The loaded file is saved by name, so a project finds it again even if files were added.
    // "CL" | 2 | u16 name length | name | chop edits, steps, and where the file is. Version 1 (Chop Lab 2.0) was "CL" | 1 | name.
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        const std::string n = engine_.stateSampleName();
        out.push_back('C'); out.push_back('L'); out.push_back(2);
        out.push_back((uint8_t)n.size()); out.push_back((uint8_t)(n.size() >> 8));
        out.insert(out.end(), n.begin(), n.end());
        engine_.saveEdits(out);
    }
    void loadExtraState(const uint8_t* d, size_t n) override
    {
        if (n < 3 || d[0] != 'C' || d[1] != 'L') return;
        size_t at = 3, len = n - 3;
        if (d[2] == 2)
        {
            if (n < 5) return;
            at = 5; len = d[3] | ((size_t)d[4] << 8);
            if (at + len > n) return;
        }
        else if (d[2] != 1) return;
        engine_.loadEdits(d + at + len, n - at - len);
        engine_.restoreSampleByName(std::string(reinterpret_cast<const char*>(d + at), len));
        set(chop::pPlayFlip, 0.f);   // a project never opens playing
#ifndef CHOP_NO_SCREEN
        engine_.dropTaps(); refresh_.store(true);
#endif
    }

private:
    // The MPC reads a value's text again only when the value changes, so when just the text did, move the value by
    // less than a step (whole numbers round back; Chop Start moves by under a thousandth of a percent).
    void publish(int i, float v)
    {
        const mpc::Param& p = param(i);
        const float exact = p.toNormalised(v), was = getNormalised(i);
        float to = exact;
        if (std::fabs(was - exact) < 1e-7f)
            to = exact + (p.kind == mpc::Param::Kind::Float ? 4e-6f : 0.1f / std::max(1.0f, p.max - p.min)) * (exact > 0.5f ? -1.0f : 1.0f);
        setNormalised(i, to);
        notifyHostParameterChanged(i);
    }

    // A project's sample may have been found while nothing was playing: its number comes first, then everything is passed on.
    void takeRestored() { const int i = engine_.takeIndexToPublish(); if (i >= 0) set(chop::pSample, (float)i); }
    void syncAll() { takeRestored(); for (int i = 0; i < chop::kNumParams; ++i) engine_.setParam(i, get(i)); }

#ifndef CHOP_NO_SCREEN
    void addPageParams()
    {
        using namespace view;
        auto quiet = [this](mpc::Param p) { p.automatable = false; addParam(p); };
        auto step = [&](const std::string& id, const std::string& name, int n) { quiet(mpc::intParam(id.c_str(), name.c_str(), 0, n - 1, 0)); };
        auto text = [&](const std::string& id, const std::string& name) { quiet(mpc::floatParam(id.c_str(), name.c_str(), 0.f, 1.f, 0.f, "", 3)); };
        auto steps = [&](const char* id, const char* name, int count, int n) { for (int i = 1; i <= count; ++i) step(id + std::to_string(i), name + std::to_string(i), n); };
        auto texts = [&](const char* id, const char* name, int count) { for (int i = 1; i <= count; ++i) text(id + std::to_string(i), name + std::to_string(i)); };
        quiet(mpc::choiceParam("ui_tool", "Step Tool", {"Place", "Repeat", "Pitch", "Backwards"}, 0));
        for (int t = 0; t < chop::kNumTaps; ++t) step("ui_tap" + std::to_string(t + 1), kTapName[t], kTapSize[t] + 1);
        step("ui_step", "Now Step", 17); step("ui_spot", "Now Spot", P::kCols + 1); step("ui_padlit", "Now Pad", 17); step("ui_selpad", "Sel Pad", 17);
        step("ui_flip", "Flip Lit", 8); step("ui_cut", "Cut Lit", 8); step("ui_pack", "Pack Lit", chop::recipes::kNumPacks + 1);
        step("ui_row", "Row Lit", P::kRows + 1); step("ui_file", "File Lit", P::kFiles + 1);
        text("ui_title", "Title"); text("ui_tempo", "Tempo"); text("ui_key", "Key"); text("ui_fname", "Flip Name"); text("ui_chops", "Chops");
        text("ui_picked", "Picked"); text("ui_rpage", "Recipe Page"); text("ui_fpage", "File Page");
        texts("ui_rname", "Row Name ", P::kRows); texts("ui_rtags", "Row Tags ", P::kRows); texts("ui_fline", "File ", P::kFiles);
        steps("ui_bar", "Bar ", P::kCols, 100); steps("ui_tint", "Tint ", P::kCols, 90); steps("ui_num", "Num ", P::kCols, 129);
        steps("ui_chop", "Step Chop ", 16, 129); steps("ui_sbar", "Step Bar ", 64, 64); steps("ui_pit", "Step Pit ", 16, 49); steps("ui_mark", "Step Mark ", 16, 16);
        steps("ui_pad", "Pad ", 16, 129); steps("ui_cell", "Cell ", P::kRows * P::kCells, 49);
        text("ui_where", "Where"); text("ui_part", "Part"); steps("ui_kind", "Kind ", P::kFiles, 4);
    }

    // Keeps the pages up to date. The MPC redraws something only when it is told its value changed, and telling it can wait on
    // the screen, so this has its own thread and never holds a lock while telling. Only what changed is sent: the moving marks
    // up to 30 times a second, everything else at most 8 times a second.
    void screenLoop()
    {
        using namespace view;
        chop::Picture p; uint32_t version = 0; bool pending = false; int wait = 0;
        while (!quit_.load())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            if (!awake_.load(std::memory_order_relaxed)) continue;      // the MPC is still loading us
            show(vStep, engine_.nowStep()); show(vSpot, engine_.nowSpot());
            { const int c = engine_.nowChop(); int lit = 0; for (int i = 0; c && i < 16 && !lit; ++i) if (p.pad[i] == c) lit = i + 1; show(vPadLit, lit); }
            if (engine_.picture(p, version)) pending = true;
            if (refresh_.exchange(false)) pending = true;   // a project load wrote over what is shown
            if (wait > 0) { --wait; continue; }
            if (!pending) continue;
            pending = false; wait = 3;
            show(vSelPad, p.selPad); show(vFlipLit, p.flipLit); show(vCutLit, p.cutLit); show(vPackLit, p.packLit); show(vRowLit, p.rowLit); show(vFileLit, p.fileLit);
            say(vTitle, p.title); say(vTempo, p.tempo); say(vKey, p.key); say(vFlipName, p.flipName); say(vChops, p.chops); say(vPicked, p.picked);
            say(vRecipePage, p.recipePage); say(vFilePage, p.filePage); say(vWhere, p.where); say(vPart, p.part);
            for (int i = 0; i < P::kRows; ++i) { say(vRowName + i, p.rowName[i]); say(vRowTags + i, p.rowTags[i]); }
            for (int i = 0; i < P::kFiles; ++i) { say(vFile + i, p.file[i]); show(vKind + i, p.kind[i]); }
            for (int i = 0; i < 16; ++i) {
                show(vChop + i, p.chop[i]); show(vPitch + i, p.pitch[i]); show(vMark + i, p.mark[i]); show(vPad + i, p.pad[i]);
                for (int b = 0; b < 4; ++b) show(vStepBar + i * 4 + b, p.stepBar[i][b]);
            }
            for (int c = 0; c < P::kCols; ++c) { show(vBar + c, p.bar[c]); show(vTint + c, p.tint[c]); show(vNum + c, p.num[c]); }
            for (int i = 0; i < P::kRows * P::kCells; ++i) show(vCell + i, p.cell[i / P::kCells][i % P::kCells]);
        }
    }
    void show(int index, int value)
    {
        if (quit_.load() || getInt(index) == value) return;
        setNormalised(index, param(index).toNormalised((float)value)); notifyHostParameterChanged(index);
    }
    void say(int index, const std::string& now)   // the value steps along with the words, so the MPC reads them again
    {
        { std::lock_guard<std::mutex> lk(wordsMu_); std::string& was = words_[view::word(index)]; if (was == now) return; was = now; }
        const float v = getNormalised(index) + 0.0625f;
        setNormalised(index, v > 0.95f ? 0.0625f : v); notifyHostParameterChanged(index);
    }

    std::thread screen_; std::atomic<bool> quit_{false}, awake_{false}, refresh_{false};
    std::mutex wordsMu_; std::string words_[view::kWords];
    std::atomic<int> lastTap_[chop::kNumTaps] = {}; std::atomic<int64_t> tapTime_[chop::kNumTaps] = {};
#endif

    static constexpr int kMaxEvents = 1024;
    chop::Engine engine_;
    chop::MidiIn midiBuf_[kMaxEvents];
};

MPC_PLUGIN_ENTRY(ChopLab)
