// chop_browse.inl - the part of chop::Engine that finds and loads samples. Included inside the class; loader thread only.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
//
// The Sample knob steps through a list of up to 127 files: what is in the "Chop Lab Samples" folders, then the last few files
// picked anywhere else. The FIND page shows that list, the drives, or one folder.

enum Place { atList, atDrives, atFolder };
struct Level { std::string name, path; int top = 0; };       // a folder that was opened, and how far its page was turned

// ---- the list ----
void rescan()
{
    std::vector<std::string> dirs = folders_, seen, list;
    if (scanDrives_) for (const auto& d : files::drives(media_)) dirs.push_back(files::join(d.path, "Chop Lab Samples"));
    for (const auto& dir : dirs) {
        const std::string id = files::identity(dir); if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
        seen.push_back(id); std::vector<files::Entry> in; files::list(dir, in, false);
        for (const auto& e : in) list.push_back(e.path);
    }
    std::stable_sort(list.begin(), list.end(), [](const std::string& a, const std::string& b) { return lower(baseName(a)) < lower(baseName(b)); });
    std::vector<std::string> more; for (const auto& x : extras_) if (std::find(list.begin(), list.end(), x) == list.end()) more.push_back(x);
    if (list.size() + more.size() > 127) list.resize(127 - more.size());
    list.insert(list.end(), more.begin(), more.end());
    std::lock_guard<std::mutex> lk(listMu_); files_ = list;
}
int placeInList(const std::string& path) const   // 1.., 0 = not there
{
    std::lock_guard<std::mutex> lk(listMu_); const auto f = std::find(files_.begin(), files_.end(), path);
    return f == files_.end() ? 0 : (int)(f - files_.begin()) + 1;
}
int addToList(const std::string& path)
{
    if (int at = placeInList(path)) return at;
    extras_.push_back(path); if (extras_.size() > 8) extras_.erase(extras_.begin());
    rescan(); return placeInList(path);
}

// ---- loading ----
std::shared_ptr<Sample> read(const std::string& path, double from) const
{
    auto s = std::make_shared<Sample>(); if (!files::load(path, *s, from)) return nullptr;
    s->path = path; s->name = baseName(path); analyse(*s); return s;
}
void use(const std::shared_ptr<const Sample>& s)
{
    loaded_ = s; std::lock_guard<std::mutex> lk(listMu_); loadedName_ = s->name; loadedPath_ = s->path; loadedFrom_ = s->from;
}
// The Sample parameter moved to "idx", or something here put a sample in next_.
void loadChosen(int idx)
{
    std::shared_ptr<const Sample> s; s.swap(next_);
    if (!s) {
        lost_ = false; rescan(); std::string path;
        { std::lock_guard<std::mutex> lk(listMu_); if (idx > 0 && !files_.empty()) path = files_[std::min<size_t>((size_t)idx - 1, files_.size() - 1)]; }
        if (!path.empty()) { s = read(path, 0); note(s ? "" : "Can't read " + baseName(path)); }
        if (!s) s = demo_;
    }
    use(s);
}
bool pick(const std::string& path, double from)
{
    note("Loading..."); draw();
    auto s = read(path, from); note(s ? "" : "Can't read " + baseName(path)); if (!s) return false;
    lost_ = false; const int at = addToList(path); next_ = s; tellHost(pSample, (float)at); return true;
}
// A file longer than 32 seconds: go to the part before or after, half a part at a time.
void movePart(int by)
{
    const Sample& s = *loaded_; const double len = (double)s.frames() / s.sr; if (s.path.empty() || lost_ || s.total <= kMaxSeconds) return;
    const double to = std::max(0.0, by < 0 ? s.from - kMaxSeconds / 2 : s.from + len < s.total - 0.05 ? s.from + kMaxSeconds / 2 : s.from);
    if (std::fabs(to - s.from) > 0.01) pick(std::string(s.path), to);
}

// ---- projects ----
// A project says which file it had and where. The drive may have another name today, or not be ready yet when the MPC loads
// the project: then the pads stay silent, the name is kept, and it is looked for again every two seconds.
std::string findAgain(const std::string& path) const
{
    if (path.empty() || files::isFile(path)) return path;
    const std::string root = media_ + files::kSlash; if (path.compare(0, root.size(), root)) return "";
    const size_t cut = path.find(files::kSlash, root.size()); if (cut == std::string::npos) return "";
    for (const auto& d : files::drives(media_)) { const std::string p = d.path + path.substr(cut); if (files::isFile(p)) return p; }
    return "";
}
bool findFile(const std::string& name, const std::string& path, double from, int& at)
{
    std::string p = findAgain(path);
    if (p.empty()) { std::lock_guard<std::mutex> lk(listMu_); for (const auto& f : files_) if (baseName(f) == name) { p = f; break; } }
    if (p.empty()) return false;
    auto s = read(p, from); if (!s) return false;
    at = addToList(p); next_ = s; return true;
}
bool restoreFile()   // true when the sample has to be loaded again
{
    std::string name, path; double from;
    { std::lock_guard<std::mutex> lk(listMu_); name.swap(pendingName_); if (!name.empty()) path.swap(pendingPath_); from = pendingFrom_; }
    const auto now = std::chrono::steady_clock::now(); int at = 0;
    if (name.empty()) {
        if (!lost_ || now - lastLook_ < std::chrono::seconds(2)) return false;
        lastLook_ = now; { std::lock_guard<std::mutex> lk(listMu_); name = loadedName_; path = loadedPath_; from = loadedFrom_; }
        rescan(); if (!findFile(name, path, from, at)) return false;
        lost_ = false; tellHost(pSample, (float)at); return true;
    }
    rescan(); lost_ = false; note(""); next_.reset();
    if (!(name == demo_->name && path.empty()) && !findFile(name, path, from, at)) {
        auto s = std::make_shared<Sample>(); s->name = name; s->path = path; s->from = from;
        s->L.assign(88200, 0.f); s->R = s->L; s->onsets.push_back(0); s->onsetStrength.push_back(1.f); measurePeaks(*s);
        next_ = s; lost_ = true; lastLook_ = now;
    }
    publishIndex_.store(at); p_[pSample].store((float)at); return true;
}

// ---- the FIND page ----
int numLines() const { return place_ == atList ? numFiles() + 1 : (int)lines_.size(); }
void note(const std::string& t) { note_ = t; }

void goTo(Place p)
{
    place_ = p; topFile_ = 0; lines_.clear(); unreadable_ = false; note("");
    if (p != atFolder) levels_.clear();
    if (p == atList) rescan();
    if (p == atDrives) { lines_ = files::drives(media_); lines_.insert(lines_.begin(), files::Entry{"Chop Lab Samples", "", true}); }
    if (p == atFolder) unreadable_ = !files::list(levels_.back().path, lines_, true);
}
void openLine(int i)
{
    if (i < 0 || i >= numLines()) return;
    if (place_ == atList) {
        if (i == 0) { lost_ = false; note(""); next_ = demo_; tellHost(pSample, 0.f); return; }
        std::string path; { std::lock_guard<std::mutex> lk(listMu_); path = files_[(size_t)i - 1]; }
        pick(path, 0); return;
    }
    const files::Entry e = lines_[(size_t)i];
    if (!e.folder) { pick(e.path, 0); return; }
    if (e.path.empty()) { goTo(atList); return; }
    if (!levels_.empty()) levels_.back().top = topFile_;
    levels_.push_back({e.name, e.path}); goTo(atFolder);
}
void folderUp()
{
    if (place_ != atFolder || levels_.size() < 2) { goTo(atDrives); return; }
    levels_.pop_back(); goTo(atFolder); topFile_ = levels_.back().top;
    if (topFile_ >= numLines()) topFile_ = 0;
}
void lookAgain()
{
    const int top = topFile_; goTo(place_); topFile_ = top < numLines() ? top : 0;
    if (const int at = placeInList(loaded_->path)) if (!lost_ && at != whole(pSample)) { next_ = loaded_; tellHost(pSample, (float)at); }
}

// The chops as they are cut now, each as a WAV, in a new folder inside the one that is open.
void saveChops(const Snapshot& sn)
{
    if (lost_) { note(""); return; }                    // the page says that the sample is missing
    if (place_ != atFolder) { note("First open a folder to save in"); return; }
    note("Saving..."); draw();
    std::string folder; int count = 0;
    const files::Saved r = files::saveChops(levels_.back().path, *sn.sample, sn.start, sn.end, padName, folder, count);
    if (r == files::Saved::ok) {
        goTo(atFolder);                                  // show the new folder's page
        for (int i = 0; i < numLines(); ++i) if (lines_[(size_t)i].path == folder) topFile_ = i / Picture::kFiles * Picture::kFiles;
    }
    note(r == files::Saved::ok ? "Saved " + std::to_string(count) + (count == 1 ? " chop" : " chops") : r == files::Saved::full ? "Not enough room on this drive"
       : r == files::Saved::noWrite ? "This folder can't be written to" : r == files::Saved::noFolder ? "Can't open this folder" : "Couldn't save the chops");
    dropTaps();                                          // tapping again while it was busy doesn't save twice
}

// The MPC shows at most 31 characters of a value's text.
static std::string clock(double sec) { char b[24]; const int t = (int)(sec + 0.5); std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60); return b; }

void drawFiles(Picture& p)
{
    const int total = numLines(); if (topFile_ >= total) topFile_ = 0;
    for (int f = 0; f < Picture::kFiles && topFile_ + f < total; ++f) {
        const int i = topFile_ + f; std::string name; bool lit;
        if (place_ == atList) { name = i ? sampleName(i) : demo_->name; lit = !lost_ && i == std::min(whole(pSample), total - 1); p.kind[f] = 1; }
        else { const auto& e = lines_[(size_t)i]; name = e.folder ? e.name : baseName(e.name); lit = !e.folder && e.path == loaded_->path; p.kind[f] = !e.folder ? 1 : place_ == atDrives && i ? 3 : 2; }
        p.file[f] = shorten(name, 27); if (lit) p.fileLit = f + 1;
    }
    char b[48]; std::snprintf(b, sizeof b, "%d of %d", topFile_ / Picture::kFiles + 1, std::max(0, total - 1) / Picture::kFiles + 1); p.filePage = b;
    if (place_ == atList) p.where = "Chop Lab Samples";
    else if (place_ == atDrives) p.where = total > 1 ? "Drives" : "No drives found";
    else {
        for (const auto& l : levels_) p.where += (p.where.empty() ? "" : " / ") + l.name;
        const size_t whole = p.where.size();         // the end of a long path says the most
        if (whole > 31) for (size_t cut; p.where.size() > 26 && (cut = p.where.find(" / ")) != std::string::npos;) p.where.erase(0, cut + 3);
        if (p.where.size() < whole) p.where = ".. / " + p.where;
        p.where = shorten(p.where, 31);
    }
    const Sample& s = *loaded_;
    if (!note_.empty()) p.part = shorten(note_, 31);
    else if (lost_) p.part = "Can't find the project's sample";
    else if (unreadable_) p.part = "Can't open this folder";
    else if (!total) p.part = "No WAV or MP3 files in here";
    else if (s.total > kMaxSeconds) p.part = "Playing " + clock(s.from) + " to " + clock(s.from + (double)s.frames() / s.sr) + " of " + clock(s.total);
    else p.part = "WAV and MP3, 32 s at a time";
}

Place place_ = atList; std::vector<Level> levels_; std::vector<files::Entry> lines_; bool unreadable_ = false, lost_ = false, scanDrives_ = false;
std::vector<std::string> extras_; std::shared_ptr<const Sample> next_; std::string note_; std::chrono::steady_clock::time_point lastLook_{};
