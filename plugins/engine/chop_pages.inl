// chop_pages.inl - the part of chop::Engine behind the MPC's touch pages. Included inside the class; loader thread only.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE

struct FlipState { int flip = 0, pack = 0, recipe = 0; HandStep hand[16]; };   // what Back returns to

int whole(int param_) const { return (int)std::lround(param(param_)); }
void tellIfNew(int i, float v) { if (std::fabs(param(i) - v) > 1e-4f) tellHost(i, v); }

void setHand(const HandStep* h) { std::lock_guard<std::mutex> lk(listMu_); if (h) std::copy(h, h + 16, hand_); else std::fill(hand_, hand_ + 16, HandStep()); }

FlipState flipNow() const
{
    FlipState f; f.flip = whole(pFlip); f.pack = whole(pRecipePack); f.recipe = whole(pRecipe);
    std::lock_guard<std::mutex> lk(listMu_); std::copy(hand_, hand_ + 16, f.hand); return f;
}
static bool sameStep(const HandStep& a, const HandStep& b)
{
    return a.on == b.on && (!a.on || (a.s.slice == b.s.slice && a.s.pitch == b.s.pitch && a.s.reps == b.s.reps && a.s.rev == b.s.rev));
}
static bool sameSource(const FlipState& a, const FlipState& b) { return a.flip == b.flip && a.recipe == b.recipe && (a.recipe == 0 || a.pack == b.pack); }

// Remembers what Back returns to, and starts clean when another Flip or recipe is chosen. A project load looks like such a
// change until its last part arrives, so the cleaning waits a moment and is dropped when it was a load.
bool watchFlip()
{
    if (stateLoaded_.exchange(false)) { settle_ = 3; cleanSoon_ = false; offRecipe_ = false; past_.clear(); }
    FlipState now = flipNow();
    if (settle_ < 0) settle_ = 1;
    if (settle_ > 0) { --settle_; last_ = now; follow(now); return false; }
    const bool source = !sameSource(now, last_);
    if (source || !std::equal(now.hand, now.hand + 16, last_.hand, sameStep)) {
        const auto t = std::chrono::steady_clock::now();
        if (t - lastFlipMove_ > std::chrono::milliseconds(400)) { past_.push_back(last_); if (past_.size() > 24) past_.erase(past_.begin()); }
        lastFlipMove_ = t;
        if (source) { cleanSoon_ = true; offRecipe_ = offRecipe_ || (now.flip != last_.flip && now.recipe && now.recipe == last_.recipe); follow(now); }
        last_ = now;
    }
    if (!cleanSoon_ || std::chrono::steady_clock::now() - lastFlipMove_ < std::chrono::milliseconds(120)) return false;
    cleanSoon_ = false;
    if (offRecipe_) { offRecipe_ = false; tellHost(pRecipe, 0.f); }
    setHand(nullptr); last_ = flipNow(); return true;
}
void follow(const FlipState& f) { if (f.recipe) { browsePack_ = f.pack; topRow_ = (f.recipe - 1) / Picture::kRows * Picture::kRows; } }

void goBack()
{
    if (past_.empty()) return;
    const FlipState f = past_.back(); past_.pop_back();
    tellIfNew(pFlip, (float)f.flip); tellIfNew(pRecipePack, (float)f.pack); tellIfNew(pRecipe, (float)f.recipe);
    setHand(f.hand); last_ = f; cleanSoon_ = false; offRecipe_ = false; follow(f);
}

void pickChop(int c)
{
    lastPad_.store(c, std::memory_order_relaxed);
    if (param(pEditChop) >= 0.5f) tellHost(pEditChop, (float)(c + 1));
}

// The app's "New flip": bounce, roll, drift or space, picked at random.
void newFlip(int numSlices)
{
    const int n = std::max(1, std::min(32, numSlices)); HandStep h[16];
    const int kind = (int)(dice() % 5); auto chance = [this](int pct) { return (int)(dice() % 100) < pct; };
    for (int i = 0; i < 16; ++i) {
        int c;
        switch (kind) {
            case 0: c = i * 3 + (chance(50) ? 1 : 0); break;
            case 1: c = i % 4 == 0 ? i / 4 : chance(40) ? 1 + (int)(dice() % (uint32_t)std::max(1, n - 1)) : -1; break;
            case 2: c = i % 8 == 0 || i % 8 == 3 || i % 8 == 6 ? i / 2 : -1; break;
            default: c = i % 4 == 3 && chance(45) ? -1 : i % 2 ? i + 1 : i; break;
        }
        h[i].on = true; h[i].s.slice = c < 0 ? -1 : c % n;
    }
    // two or three surprises, so that every flip is a different one
    for (int k = 0; k < 3; ++k) { HandStep& s = h[1 + dice() % 15]; if (s.s.slice >= 0) s.s.slice = (int)(dice() % (uint32_t)n); }
    if (chance(40)) for (int i = 14; i < 16; ++i) if (h[i].s.slice >= 0) h[i].s.reps = 2;
    setHand(h);
}

void nudge(int k)   // -1/16, -50, -10, -1, +1, +10, +50 ms, +1/16
{
    static const double ms[8] = {0, -50, -10, -1, 1, 10, 50, 0};
    const EditRange r = shownRange(); const Snapshot* sn = cur_.load();
    const double by = ms[k] != 0 ? ms[k] * 0.001 : (k ? 15.0 : -15.0) / std::max(20.f, sn->bpm);
    const double to = editedStart(r, param(pChopStart), param(pStartFine)) + by * r.sr;
    tellHost(pChopStart, moveForStart(r, std::max(r.lo, to), param(pStartFine)));
}

bool runTaps()
{
    std::vector<TapAt> todo; { std::lock_guard<std::mutex> lk(tapMu_); todo.swap(taps_); }
    bool rebuild = false;
    for (const TapAt& t : todo) {
        const Snapshot* sn = cur_.load(); const int ns = (int)sn->start.size(), k = t.k - 1;   // only this thread replaces or frees it
        switch (t.what) {
            case tapStep: {
                if (k < 0 || k > 15) break;
                HandStep h; h.on = true; h.s = shownStep(*sn, k); const int sel = std::min(editSel_.load(), ns - 1);
                const int tool = tool_.load();
                if (tool == toolPlace) {
                    const bool same = h.s.slice == sel; h.s = Step(); if (!same) h.s.slice = sel;
                    if (!same && viewStep_.load() == 0) tapPlay_.store(sel);
                }
                else if (h.s.slice < 0) break;
                else if (tool == toolRepeat) h.s.reps = h.s.reps % 4 + 1;
                else if (tool == toolReverse) h.s.rev = !h.s.rev;
                else h.s.pitch = h.s.pitch == 0 ? 7 : h.s.pitch == 7 ? 12 : h.s.pitch == 12 ? -5 : h.s.pitch == -5 ? -12 : 0;
                { std::lock_guard<std::mutex> lk(listMu_); hand_[k] = h; }
                rebuild = true; break;
            }
            case tapWave: {
                const double at = (k + 0.5) / Picture::kCols * (double)sn->sample->frames(); int c = 0;
                while (c + 1 < ns && sn->start[(size_t)c + 1] <= at) ++c;
                pickChop(c); tapPlay_.store(c); break;
            }
            case tapPad: { const int c = (whole(pBank) * 16 + k) % ns; pickChop(c); tapPlay_.store(c); break; }
            case tapFlip: tellIfNew(pFlip, (float)t.k); tellIfNew(pRecipe, 0.f); setHand(nullptr); rebuild = true; break;
            case tapCut: tellIfNew(pChopMode, (float)k); tellIfNew(pRecipe, 0.f); break;
            case tapPack: browsePack_ = std::max(0, std::min(recipes::kNumPacks - 1, k)); topRow_ = 0;
                          if (whole(pRecipe) && whole(pRecipePack) == browsePack_) follow(flipNow());
                          break;
            case tapRow: setRecipe(browsePack_, topRow_ + t.k); setHand(nullptr); rebuild = true; break;
            case tapFile: if (topFile_ + k <= numFiles()) tellHost(pSample, (float)(topFile_ + k)); break;
            case tapDo:
                switch (t.k) {
                    case doNewFlip: newFlip(ns); rebuild = true; break;
                    case doBack: goBack(); rebuild = true; break;
                    case doClear: { HandStep h[16]; for (auto& x : h) x.on = true; setHand(h); rebuild = true; break; }
                    case doSurprise: roll(false, browsePack_); setHand(nullptr); break;
                    case doSurpriseAll: roll(true, browsePack_); setHand(nullptr); break;
                    case doRecipeOff: tellIfNew(pRecipe, 0.f); break;
                    case doRowsUp: topRow_ = (topRow_ + recipes::kPerPack - Picture::kRows) % recipes::kPerPack; break;
                    case doRowsDown: topRow_ = (topRow_ + Picture::kRows) % recipes::kPerPack; break;
                    case doFilesUp: topFile_ = std::max(0, topFile_ - Picture::kFiles); break;
                    case doFilesDown: if (topFile_ + Picture::kFiles <= numFiles()) topFile_ += Picture::kFiles; break;
                    case doRefresh: {
                        rescan(); int at = 0;
                        { std::lock_guard<std::mutex> lk(listMu_); for (size_t i = 0; i < files_.size(); ++i) if (files_[i] == loaded_->path) at = (int)i + 1; }
                        topFile_ = 0; if (at) tellIfNew(pSample, (float)at); break;
                    }
                    case doHalfBpm: case doDoubleBpm: {
                        const float b = sn->bpm * (t.k == doHalfBpm ? 0.5f : 2.f); if (b >= 40.f && b <= 200.f) tellHost(pBpm, b); break;
                    }
                    default: if (t.k >= doNudge && t.k < kNumDos) nudge(t.k - doNudge); break;
                }
                break;
            default: break;
        }
    }
    return rebuild;
}

Step shownStep(const Snapshot& sn, int i) const { return planStep(sn, whole(pFlip), (uint32_t)whole(pFlipSeed), i, viewBar_.load(std::memory_order_relaxed)); }

static int loudest(const Sample& s, double a, double b)   // frames a..b
{
    const double k = Sample::kPeaks / (double)std::max<size_t>(1, s.frames());
    const int i = std::max(0, std::min(Sample::kPeaks - 1, (int)(a * k))), e = std::max(i + 1, std::min(Sample::kPeaks, (int)std::ceil(b * k)));
    int top = 0; for (int x = i; x < e; ++x) top = std::max(top, (int)s.peaks[(size_t)x]); return top;
}
static int height(int loud, int top) { return std::max(0, std::min(top, (int)std::lround(top * std::pow(loud / 255.0, 0.8)))); }

void draw()
{
    const Snapshot& sn = *cur_.load(); const Sample& s = *sn.sample; if (s.peaks.empty()) return;
    Picture p; const int ns = (int)sn.start.size(); const double n = (double)s.frames(), col = n / Picture::kCols;
    const int sel = std::min(editSel_.load(), ns - 1);
    // the loop, tinted by chop
    int chop = 0, lastNum = -9;
    for (int c = 0; c < Picture::kCols; ++c) {
        p.bar[c] = height(loudest(s, c * col, (c + .5) * col), 9) * 10 + height(loudest(s, (c + .5) * col, (c + 1) * col), 9);
        int edge = 0; bool first = false;
        while (chop < ns && sn.start[(size_t)chop] < (c + 1) * col) {
            edge = 1 + std::max(0, std::min(3, (int)((sn.start[(size_t)chop] - c * col) / col * 4)));
            if (c - lastNum >= 2 && !first) { p.num[c] = chop + 1; lastNum = c; first = true; }
            ++chop;
        }
        const int here = std::max(0, chop - 1), lit = here == sel ? 1 : edge && here - 1 == sel ? 2 : 0;
        p.tint[c] = (lit * 6 + here % 6) * 5 + edge;
    }
    // the 16 steps
    const bool recipe = sn.recipe.on; const int flip = whole(pFlip), bank = whole(pBank);
    for (int i = 0; i < 16; ++i) {
        const Step st = shownStep(sn, i); p.pitch[i] = 24; if (sn.hand[i].on) p.mark[i] = 8;
        if (st.slice < 0) continue;
        const size_t k = (size_t)st.slice; p.chop[i] = st.slice + 1; p.pitch[i] = 24 + st.pitch;
        const bool back = st.rev ^ (param(pReverse) >= 0.5f) ^ (k < sn.recipe.rev.size() && sn.recipe.rev[k] != 0);
        p.mark[i] += (st.reps - 1) + (back ? 4 : 0);
        const double a = sn.start[k], len = std::max(1.0, (double)sn.end[k] - a);
        for (int b = 0; b < 8; ++b) {
            double u = (b + .5) / 8 * st.reps; u -= std::floor(u); if (back) u = 1 - u;
            const double half = .5 / 8 * st.reps; const int h = std::max(1, height(loudest(s, a + len * std::max(0.0, u - half), a + len * std::min(1.0, u + half)), 7));
            p.stepBar[i][b / 2] = p.stepBar[i][b / 2] * 8 + h;
        }
    }
    for (int i = 0; i < 16; ++i) { const int c = (bank * 16 + i) % ns; p.pad[i] = c + 1; if (c == sel && !p.selPad) p.selPad = i + 1; }
    p.flipLit = recipe || std::all_of(sn.hand, sn.hand + 16, [](const HandStep& h) { return h.on; }) ? 0 : flip;
    p.cutLit = recipe ? 0 : whole(pChopMode) + 1;
    // words
    char b[48]; p.title = shorten(s.name, 26);
    std::snprintf(b, sizeof b, "%.1f", (double)sn.bpm); p.tempo = b;
    p.key = s.keyRoot < 0 ? "-" : std::string(kNoteNames[s.keyRoot]) + (s.keyMinor ? " min" : " maj");
    std::snprintf(b, sizeof b, "%d chops", ns); p.chops = b;
    p.picked = "Chop " + std::to_string(sel + 1);
    static const char* const flips[8] = {"No flip yet", "Straight", "Reverse", "Shuffle", "Stutter", "Half-time", "Skip", "Random"};
    const long hands = std::count_if(sn.hand, sn.hand + 16, [](const HandStep& h) { return h.on; });
    p.flipName = hands == 16 ? "Your own flip" : (recipe ? recipeName(whole(pRecipePack), whole(pRecipe)) : flips[std::max(0, std::min(7, flip))]) + (hands ? ", changed" : "");
    // recipes: each line shows what the recipe does to this loop
    p.packLit = browsePack_ + 1; const int on = whole(pRecipe);
    if (on && whole(pRecipePack) == browsePack_ && (on - 1) / Picture::kRows * Picture::kRows == topRow_) p.rowLit = (on - 1) % Picture::kRows + 1;
    std::snprintf(b, sizeof b, "|%d|%d|%.2f|%d", browsePack_, topRow_, (double)sn.bpm, listStamp_);
    if (rowsFor_ != b) {
        rowsFor_ = b;
        for (int r = 0; r < Picture::kRows; ++r) {
            const recipes::Recipe& rc = recipes::kAll[browsePack_ * recipes::kPerPack + topRow_ + r];
            Snapshot cut; makeSlices(s, cutForRecipe(rc), sn.bpm, cut); Cooked ck; cookRecipe(rc, (int)cut.start.size(), s.keyMinor, ck);
            for (int i = 0; i < 16; ++i) { const int v = ck.step[i] < 0 ? 0 : 1 + ck.step[i] % 6; if (i % 2) rowCell_[r][i / 2] += v; else rowCell_[r][i / 2] = v * 7; }
        }
    }
    std::memcpy(p.cell, rowCell_, sizeof rowCell_);
    for (int r = 0; r < Picture::kRows; ++r) { p.rowName[r] = recipeName(browsePack_, topRow_ + r + 1); p.rowTags[r] = recipeTags(recipes::kAll[browsePack_ * recipes::kPerPack + topRow_ + r]); }
    std::snprintf(b, sizeof b, "%d-%d", topRow_ + 1, topRow_ + Picture::kRows); p.recipePage = b;
    // samples
    const int total = numFiles() + 1; if (topFile_ >= total) topFile_ = 0;
    for (int f = 0; f < Picture::kFiles && topFile_ + f < total; ++f) p.file[f] = shorten(sampleName(topFile_ + f), 30);
    const int at = whole(pSample) >= total ? total - 1 : whole(pSample); if (at >= topFile_ && at < topFile_ + Picture::kFiles) p.fileLit = at - topFile_ + 1;
    std::snprintf(b, sizeof b, "%d of %d", topFile_ / Picture::kFiles + 1, (total - 1) / Picture::kFiles + 1); p.filePage = b;

    std::lock_guard<std::mutex> lk(picMu_);
    if (!p.same(pic_)) { pic_ = p; ++picVersion_; }
}

static std::string shorten(std::string s, size_t most)   // never through the middle of a letter
{
    if (s.size() <= most) return s;
    s.resize(most - 1); while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
    if (!s.empty() && (unsigned char)s.back() >= 0xC0) s.pop_back();
    return s + "~";
}
int rowCell_[Picture::kRows][Picture::kCells] = {};
