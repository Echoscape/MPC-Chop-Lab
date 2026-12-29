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
// Samples: Chop Lab lists every .wav it finds in
//   1. "Chop Lab Samples", a folder beside your "VST2 Plugins" folder on the same drive, and
//   2. Content/Samples inside the plugin folder.
// Pick one with the Sample parameter. Files up to 32 seconds are loaded; longer ones are cut.
//
// All the DSP lives in engine/chop_engine.h (shared with the CLAP build); this file only adapts it
// to the MPC framework: parameters, MIDI, transport, state and value text.

#include "mpc_plugin.h"
#include "chop_engine.h"

class ChopLab : public mpc::Plugin
{
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Chop Lab";
        i.vendor = "ECHOSCAPE";
        i.uniqueId = MPC_FOURCC('E', 'c', 'C', 'L');   // == "uid" in plugin.json
        i.version = 2700;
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

    ~ChopLab() override { engine_.stop(); }

    void prepare(double sampleRate, int) override { syncAll(); engine_.prepare(sampleRate); }
    void reset() override { syncAll(); engine_.reset(); }
    void parameterChanged(int index, float plainValue) override { engine_.setParam(index, plainValue); }

    void process(mpc::ProcessContext& ctx) override
    {
        const int restored = engine_.takeIndexToPublish();
        if (restored >= 0) set(chop::pSample, (float)restored);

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
    }

    bool formatValue(int index, float v, std::string& out) override
    {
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
    // "CL" | 2 | u16 name length | name | chop edits. Version 1 (Chop Lab 2.0) was "CL" | 1 | name.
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
        engine_.restoreSampleByName(std::string(reinterpret_cast<const char*>(d + at), len));
        engine_.loadEdits(d + at + len, n - at - len);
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

    void syncAll() { for (int i = 0; i < chop::kNumParams; ++i) engine_.setParam(i, get(i)); }

    static constexpr int kMaxEvents = 1024;
    chop::Engine engine_;
    chop::MidiIn midiBuf_[kMaxEvents];
};

MPC_PLUGIN_ENTRY(ChopLab)
