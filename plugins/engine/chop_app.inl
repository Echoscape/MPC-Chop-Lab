// chop_app.inl - what an app of its own needs from chop::Engine and a plugin does not (mpc-sample/). Included inside the
// class, only when CHOP_APP is defined: the plugin builds never see it.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
//
// The app draws the loop itself, opens files from its own list, changes single steps and has no host to bounce with.
// Requests are queued by the app and done by the loader thread, like taps.

public:
struct Detail { std::shared_ptr<const Sample> sample; std::vector<uint32_t> start, end; float bpm = 120; bool lost = false; uint32_t version = 0; };
enum class Ask { open, saveChops, saveFlip, stepChop, stepPitch, stepReps, stepTurn };

// open: path, x = seconds in.  saveChops: path = folder.  saveFlip: path = folder, a = bars, x = tempo.
// stepChop: step a plays chop b (-1 = rest).  stepPitch, stepReps: to b.  stepTurn: the other way round.
void ask(Ask what, int a = 0, int b = 0, const std::string& path = "", double x = 0)
{
    std::lock_guard<std::mutex> lk(tapMu_); if (asks_.size() < 256) asks_.push_back({what, a, b, path, x});
}
bool detail(Detail& d) const   // true when it changed
{
    std::lock_guard<std::mutex> lk(picMu_); if (d.version == detail_.version) return false;
    d = detail_; return true;
}
std::string takeReply() { std::lock_guard<std::mutex> lk(picMu_); std::string r; r.swap(reply_); return r; }
int selected() const { return editSel_.load(); }
void select(int chop) { lastPad_.store(std::max(0, chop), std::memory_order_relaxed); }
void hear(int chop) { tapPlay_.store(chop, std::memory_order_release); }

// Opening a saved project: set the parameters, then loadEdits(), then this. ready() is false until the loader has got to it.
void restoreSample(const std::string& name, const std::string& path, double from)
{
    std::lock_guard<std::mutex> lk(listMu_); pendingName_ = name; pendingPath_ = path; pendingFrom_ = from; ready_.store(false);
}
bool ready() const { return ready_.load(); }
void loadedFile(std::string& name, std::string& path, double& from) const { std::lock_guard<std::mutex> lk(listMu_); name = loadedName_; path = loadedPath_; from = loadedFrom_; }

private:
struct AskFor { Ask what; int a, b; std::string path; double x; };
std::vector<AskFor> asks_; Detail detail_; std::string reply_; std::atomic<bool> ready_{true};   // asks_: tapMu_; detail_ and reply_: picMu_

void reply(const std::string& t) { std::lock_guard<std::mutex> lk(picMu_); reply_ = t; }

bool runAsks()   // true when the slices or steps have to be built again
{
    std::vector<AskFor> todo; { std::lock_guard<std::mutex> lk(tapMu_); todo.swap(asks_); }
    bool rebuild = false;
    for (const AskFor& q : todo) {
        const Snapshot& sn = *cur_.load();   // only this thread replaces or frees it
        switch (q.what) {
            case Ask::open: reply(pick(q.path, q.x) ? baseName(q.path) + " is loaded" : "Can't read " + baseName(q.path)); break;
            case Ask::saveChops: {
                if (lost_) { reply("The sample is missing"); break; }
                std::string folder; int count = 0;
                reply(why(files::saveChops(q.path, *sn.sample, sn.start, sn.end, padName, folder, count), std::to_string(count) + " chops saved")); break;
            }
            case Ask::saveFlip: reply(saveFlip(sn, q.path, std::max(1, q.a), q.x)); break;
            default: {
                if (q.a < 0 || q.a > 15) break;
                HandStep h; { std::lock_guard<std::mutex> lk(listMu_); h = hand_[q.a]; }   // not the snapshot: two requests can come together
                if (!h.on) { h.on = true; h.s = shownStep(sn, q.a); }
                if (q.what == Ask::stepChop) { if (q.b < 0) h.s = Step(); else h.s.slice = q.b; }
                else if (h.s.slice < 0) break;
                else if (q.what == Ask::stepPitch) h.s.pitch = std::max(-24, std::min(24, q.b));
                else if (q.what == Ask::stepReps) h.s.reps = std::max(1, std::min(4, q.b));
                else h.s.rev = !h.s.rev;
                { std::lock_guard<std::mutex> lk(listMu_); hand_[q.a] = h; }
                rebuild = true; break;
            }
        }
    }
    return rebuild;
}
static std::string why(files::Saved r, const std::string& good)
{
    return r == files::Saved::ok ? good : r == files::Saved::full ? "The card is full" : r == files::Saved::noWrite ? "The card is locked" : "Couldn't save on the card";
}

// The flip as a WAV that loops cleanly: a second engine plays it twice, and the second time is kept, so the end of the last
// chop rings into the start as it does when it goes round.
std::string saveFlip(const Snapshot& sn, const std::string& dir, int bars, double bpm)
{
    if (lost_) return "The sample is missing";
    if (!sn.recipe.on && !sn.anyHand && whole(pFlip) == 0) return "There is no flip to save";
    constexpr double sr = 44100; constexpr int block = 256; bpm = std::max(20.0, std::min(300.0, bpm));
    auto e = std::make_unique<Engine>(); for (int i = 0; i < kNumParams; ++i) e->setParam(i, param(i));
    e->setParam(pPlayFlip, 0); e->setParam(pWithMpc, 1); e->prepare(sr); e->publish(new Snapshot(sn));
    const size_t n = (size_t)std::llround(bars * 240.0 / bpm * sr); Sample out; out.sr = sr; out.L.resize(n); out.R.resize(n);
    for (size_t at = 0; at < 2 * n;) {
        const int k = (int)std::min<size_t>(block, (at < n ? n : 2 * n) - at); float l[block] = {}, r[block] = {};
        TransportIn t; t.playing = t.tempoValid = t.ppqValid = true; t.bpm = bpm; t.ppq = (double)at / n * bars * 4;
        e->process(l, r, k, nullptr, 0, t);
        if (at >= n) for (int i = 0; i < k; ++i) { out.L[at - n + (size_t)i] = l[i]; out.R[at - n + (size_t)i] = r[i]; }
        at += (size_t)k;
    }
    const std::string name = files::plainName(sn.sample->name) + " flip " + std::to_string((int)std::lround(bpm)) + " BPM";
    for (int k = 1; k < 1000; ++k) {
        const std::string f = files::join(dir, name + (k > 1 ? " " + std::to_string(k) : "") + ".wav"); if (files::isFile(f)) continue;
        const files::Saved r = files::saveWav(f, out, 0, n); if (r != files::Saved::ok) files::removeFile(f);
        return why(r, "Saved: " + baseName(f));
    }
    return "Couldn't save on the card";
}

void showDetail()
{
    const Snapshot& sn = *cur_.load(); std::lock_guard<std::mutex> lk(picMu_);
    detail_.sample = sn.sample; detail_.start = sn.start; detail_.end = sn.end; detail_.bpm = sn.bpm; detail_.lost = lost_; ++detail_.version;
}
void settleProject() { std::lock_guard<std::mutex> lk(listMu_); if (pendingName_.empty()) ready_.store(true); }
