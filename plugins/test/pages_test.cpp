// pages_test.cpp - drives Chop Lab's MPC touch pages the way an MPC's screen does: every tap arrives as two presses, and every
// value the plugin reports is written straight back.
//   g++ -std=c++17 -O1 -g -fsanitize=address,undefined -I../mpc/framework -I../engine pages_test.cpp -lpthread -ldl -o pages_test
//   sh make_media.sh /tmp/cl_media; MEDIA=/tmp/cl_media ./pages_test [older chop-lab.so]     an older build must sound the same, and its projects must load
// SHOTS=folder writes what the plugin shows at each stage as params files for ../mpc/skin/preview.py.
#include <algorithm>
#include <array>
#include <dlfcn.h>
#include <set>
#include "mpc_plugin.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>
#include <filesystem>
#define private public
#include "../mpc/ChopLab.cpp"
#undef private
using namespace view;

static VstTimeInfo now;
static std::atomic<int> reports[kTotal], total{0};
static VstIntPtr host(AEffect* e, VstInt32 op, VstInt32 i, VstIntPtr, void*, float v)
{
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime) return (VstIntPtr)&now;
    if (op == audioMasterAutomate && i >= 0 && i < kTotal) { ++reports[i]; ++total; e->setParameter(e, i, v); }
    return 0;
}
static int bad = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); std::fflush(stdout); bad += !ok; }
static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

struct Out { std::vector<float> l, r; double loud() const { double s = 0; for (float x : l) s += x * x; return std::sqrt(s / std::max<size_t>(1, l.size())); } };
static Out play(AEffect* e, double beats, bool rolling, bool real = false)
{
    Out o; float l[256], r[256]; float* io[2] = {l, r}; const int blocks = std::max(1, (int)(beats * 60.0 / now.tempo * 44100.0 / 256.0));
    for (int b = 0; b < blocks; ++b) {
        now.flags = kVstTempoValid | kVstPpqPosValid | (rolling ? kVstTransportPlaying : 0);
        e->processReplacing(e, io, io, 256);
        if (rolling) now.ppqPos += 256.0 / 44100.0 * now.tempo / 60.0;
        o.l.insert(o.l.end(), l, l + 256); o.r.insert(o.r.end(), r, r + 256);
        if (real) std::this_thread::sleep_for(std::chrono::microseconds(5800));
    }
    return o;
}
static AEffect* start(AEffect* e)
{
    e->dispatcher(e, effOpen, 0, 0, nullptr, 0); e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100);
    e->dispatcher(e, effSetBlockSize, 0, 256, nullptr, 0); e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0); return e;
}
static std::string text(AEffect* e, int i) { char s[64] = {}; e->dispatcher(e, effGetParamDisplay, i, 0, s, 0); return s; }
static void note(AEffect* e, int n, int v)
{
    VstMidiEvent m{}; m.type = kVstMidiType; m.byteSize = sizeof m; m.midiData[0] = (char)0x90; m.midiData[1] = (char)n; m.midiData[2] = (char)v;
    VstEvents ev{}; ev.numEvents = 1; ev.events[0] = (VstEvent*)&m; e->dispatcher(e, effProcessEvents, 0, 0, &ev, 0);
}
static ChopLab& in(AEffect* e) { return *static_cast<ChopLab*>(static_cast<mpc::Plugin*>(e->object)); }
static void settle(AEffect* e, int ms = 420) { for (int i = 0; i < ms / 60; ++i) { play(e, 0.02, false); wait(60); } }
static void press(AEffect* e, int i, int k) { e->setParameter(e, i, in(e).param(i).toNormalised((float)k)); e->setParameter(e, i, 0); }
static void tap(AEffect* e, int what, int k, int gap = 90) { press(e, vTap + what, k); wait(gap); press(e, vTap + what, k); settle(e); }
static std::vector<int> chops(AEffect* e) { std::vector<int> v; for (int i = 0; i < 16; ++i) v.push_back(in(e).getInt(vChop + i)); return v; }
static std::string row(const std::vector<int>& v) { std::string s; for (int x : v) s += std::to_string(x) + " "; return s; }
static void put(AEffect* e, int i, float plain) { e->setParameter(e, i, in(e).param(i).toNormalised(plain)); settle(e); }
static std::vector<uint8_t> save(AEffect* e) { void* c = nullptr; const VstIntPtr n = e->dispatcher(e, effGetChunk, 0, 0, &c, 0); return {(uint8_t*)c, (uint8_t*)c + n}; }
static void load(AEffect* e, std::vector<uint8_t> c) { e->dispatcher(e, effSetChunk, 0, (VstIntPtr)c.size(), c.data(), 0); settle(e, 900); }
static void shot(AEffect* e, const char* name)
{
    const char* dir = std::getenv("SHOTS"); if (!dir) return;
    std::ofstream f(std::string(dir) + "/" + name + ".json"); f << "{\"params\":[";
    for (int i = 0; i < kTotal; ++i) { const auto& p = in(e).param(i); f << (i ? ",\n" : "\n") << "{\"index\":" << i << ",\"name\":\"" << p.name << "\",\"label\":\"" << p.unit << "\",\"display\":\"" << text(e, i) << "\",\"default\":" << e->getParameter(e, i) << "}"; }
    f << "]}";
}

static void loaded(AEffect* e) { settle(e, 300); for (int i = 0; i < 40 && text(e, vPart) == "Loading..."; ++i) settle(e, 120); settle(e, 300); }   // an MP3 takes a moment
static int line(AEffect* e, const std::string& name) { for (int i = 0; i < P::kFiles; ++i) if (text(e, vFile + i) == name) return i + 1; return 0; }
static void open(AEffect* e, const std::string& name) { const int l = line(e, name); check(l > 0, "there is a line " + name); if (l) tap(e, chop::tapFile, l); loaded(e); }
static void go(AEffect* e, int what) { tap(e, chop::tapDo, what); loaded(e); }
static AEffect* fresh(const std::string& media)
{
    AEffect* e = VSTPluginMain(host); in(e).engine_.stop(); in(e).engine_.setMediaFolder(media); in(e).engine_.start(); return start(e);
}
static void browse(AEffect* e, const std::string& media)
{
    ChopLab& d = in(e); chop::Engine& g = d.engine_;
    g.stop(); g.setMediaFolder(media); g.start(); settle(e, 900);
    go(e, chop::doDrives); check(text(e, vWhere) == "Drives" && text(e, vFile) == "Chop Lab Samples" && line(e, "SSD") && line(e, "Internal drive") && !line(e, "NOT IN"), "the drives: " + text(e, vFile + 1) + ", " + text(e, vFile + 2) + ", " + text(e, vFile + 3)); 
    check(d.getInt(vKind) == 2 && d.getInt(vKind + 1) == 3 && d.getInt(vKind + 6) == 0, "with their icons"); shot(e, "drives");
    tap(e, chop::tapFile, 12); check(text(e, vWhere) == "Drives", "an empty line does nothing");
    open(e, "SSD"); check(text(e, vWhere) == "SSD" && text(e, vFile) == "Beats", "a drive opens");
    open(e, "Packs"); go(e, chop::doFilesDown); go(e, chop::doFilesDown); check(text(e, vFile) == "Pack 25" && text(e, vFilePage) == "3 of 3" && text(e, vFile + 6).empty(), "30 folders are three pages");
    go(e, chop::doFilesDown); check(text(e, vFile) == "Pack 25", "and it stops at the last");
    go(e, chop::doFilesUp); open(e, "Pack 20"); check(text(e, vPart) == "No WAV or MP3 files in here", text(e, vPart));
    go(e, chop::doFolderUp); check(text(e, vFile) == "Pack 13", "Folder up returns to the page it was on"); go(e, chop::doFolderUp); go(e, chop::doFolderUp); check(text(e, vWhere) == "Drives", "and up to the drives");
    open(e, "SSD"); open(e, "Beats"); open(e, "Old Loops"); shot(e, "folder"); check(text(e, vWhere) == "SSD / Beats / Old Loops", text(e, vWhere));
    { const std::string deep = media + "/SSD/A rather long folder name/With another long one inside"; std::filesystem::create_directories(deep + "/Third"); go(e, chop::doDrives); open(e, "SSD"); open(e, "A rather long folder name"); open(e, "With another long one insi~"); check(text(e, vWhere) == ".. / With another long one ins~" , text(e, vWhere)); open(e, "Third"); check(text(e, vWhere) == ".. / Third", text(e, vWhere)); go(e, chop::doDrives); open(e, "SSD"); open(e, "Beats"); open(e, "Old Loops"); std::filesystem::remove_all(media + "/SSD/A rather long folder name"); }
    open(e, "Björk mono"); check(text(e, vTitle) == "Björk mono" && text(e, chop::pSample) == "Björk mono" && d.getInt(vFileLit) == line(e, "Björk mono"), "a tap loads an MP3");
    note(e, 36, 110); check(play(e, 0.4, false).loud() > 0.01, "and the pads play it");
    open(e, "Broken"); check(text(e, vTitle) == "Björk mono" && text(e, vPart) == "Can't read Broken", "a broken one changes nothing: " + text(e, vPart));
    open(e, "Long Song"); check(text(e, vPart) == "Playing 0:00 to 0:32 of 2:30", text(e, vPart)); shot(e, "song");
    for (int i = 0; i < 3; ++i) { go(e, chop::doPartNext); settle(e, 500); } check(text(e, vPart) == "Playing 0:48 to 1:20 of 2:30", text(e, vPart));
    put(e, chop::pEditChop, 3); tap(e, chop::tapDo, chop::doNudge + 6); const std::string moved = text(e, chop::pChopStart); const auto project = save(e);
    for (int i = 0; i < 9; ++i) { go(e, chop::doPartNext); settle(e, 300); } check(text(e, vPart) == "Playing 2:08 to 2:30 of 2:30", "it stops at the end: " + text(e, vPart));
    check(text(e, chop::pChopStart) != moved, "moved chops belong to their part");
    for (int i = 0; i < 9; ++i) { go(e, chop::doPartBack); settle(e, 300); } check(text(e, vPart) == "Playing 0:00 to 0:32 of 2:30", "and at the start");
    // saving the chops
    go(e, chop::doDrives); go(e, chop::doSaveChops); check(text(e, vPart) == "First open a folder to save in", text(e, vPart));
    { namespace fs = std::filesystem; const fs::path to = fs::path(media) / "SSD" / "Packs", made = to / "Long Song chops"; fs::remove_all(made);
      open(e, "SSD"); open(e, "Packs"); put(e, chop::pChopMode, 1); tap(e, chop::tapDo, chop::doSaveChops, 40); loaded(e);
      const auto count = [](const fs::path& p) { return fs::exists(p) ? std::distance(fs::directory_iterator(p), fs::directory_iterator()) : 0; };
      check(text(e, vPart) == "Saved 32 chops" && count(made) == 32 && !fs::exists(to / "Long Song chops 2"), "one tap saves the 32 chops once: " + text(e, vPart)); shot(e, "saved");
      check(text(e, vTitle) == "Long Song" && line(e, "Long Song chops") == 1, "the new folder is on show");
      open(e, "Long Song chops"); open(e, "Long Song A02"); check(text(e, vTitle) == "Long Song A02", "a saved chop loads again");
      go(e, chop::doDrives); fs::remove_all(made); open(e, "SSD"); open(e, "Beats"); open(e, "Old Loops"); open(e, "Long Song"); put(e, chop::pChopMode, 0); }
    // the list the Sample knob steps through
    go(e, chop::doDrives); open(e, "Chop Lab Samples"); check(line(e, "Demo Loop 92") == 1 && line(e, "Card Loop") && line(e, "Long Song") && line(e, "Björk mono"), "the list has the folder on the card, and what was picked elsewhere"); shot(e, "list");
    put(e, chop::pSample, 0); settle(e, 500); check(text(e, vTitle) == "Demo Loop 92", "the knob still picks"); put(e, chop::pSample, (float)line(e, "Card Loop") - 1); settle(e, 700); check(text(e, vTitle) == "Card Loop", "from the list");
    // projects
    { AEffect* n = fresh(media); load(n, project); settle(n, 2500); check(text(n, vTitle) == "Long Song" && text(n, vPart) == "Playing 0:48 to 1:20 of 2:30" && text(n, chop::pChopStart) == moved, "a project opens on the same part of the same file: " + text(n, vTitle) + ", " + text(n, vPart)); n->dispatcher(n, effClose, 0, 0, nullptr, 0); }
    namespace fs = std::filesystem; const fs::path ssd = fs::path(media) / "SSD", away = fs::path(media).parent_path() / "cl_away";
    { fs::rename(ssd, fs::path(media) / "SSD 2"); AEffect* n = fresh(media); load(n, project); settle(n, 2500); check(text(n, vTitle) == "Long Song", "also when the drive has another name"); n->dispatcher(n, effClose, 0, 0, nullptr, 0); fs::rename(fs::path(media) / "SSD 2", ssd); }
    { fs::rename(ssd, away); AEffect* n = fresh(media); load(n, project); settle(n, 2500); check(text(n, vTitle) == "Can't find Long Song", "without the drive it says so: " + text(n, vTitle) + " - " + text(n, vPart)); shot(n, "lost");
      note(n, 36, 110); check(play(n, 0.4, false).loud() < 1e-6, "and stays silent"); check(save(n) .size() == project.size(), "saving then keeps the file's place"); const auto again = save(n);
      fs::rename(away, ssd); settle(n, 5000); check(text(n, vTitle) == "Long Song" && text(n, chop::pChopStart) == moved, "plugged in later, it is found"); note(n, 36, 110); check(play(n, 0.4, false).loud() > 0.01, "and plays");
      load(n, again); settle(n, 2500); check(text(n, vTitle) == "Long Song" && text(n, chop::pChopStart) == moved, "and the project saved without it works");
      n->dispatcher(n, effClose, 0, 0, nullptr, 0); }
    tap(e, chop::tapFile, 1); settle(e, 900);
}

int main(int argc, char** argv)
{
    now.tempo = 92; now.sampleRate = 44100;
    AEffect* e = start(VSTPluginMain(host)); ChopLab& d = in(e);
    check(e->numParams == kTotal, "parameters: " + std::to_string(e->numParams));
    wait(400); check(reports[vTint] + reports[vStep] == 0, "nothing is reported before the first audio block");
    settle(e, 900); shot(e, "start");

    // ---- the picture
    check(row(chops(e)) == "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 ", "a new instance shows Straight: " + row(chops(e)));
    int nums = 0, loud = 0; for (int c = 0; c < P::kCols; ++c) { nums += d.getInt(vNum + c) > 0; loud += d.getInt(vBar + c) > 0; }
    check(nums == 16 && loud > 32, "16 chop numbers over a drawn loop");
    check(text(e, vFlipName) == "Straight" && text(e, vChops) == "16 chops" && d.getInt(vFlipLit) == 1 && d.getInt(vCutLit) == 1, "words: " + text(e, vTitle) + ", " + text(e, vTempo) + ", " + text(e, vKey));
    total = 0; settle(e, 600); check(total == 0, "nothing is reported while nothing changes");

    // ---- steps
    tap(e, chop::tapWave, 9); check(text(e, vPicked) == "Chop 3" && d.getInt(vSelPad) == 3, "a tap on the loop picks the chop there");
    press(e, vTap + chop::tapWave, 9); check(play(e, 0.4, false).loud() > 0.01, "and plays it"); settle(e, 900);
    tap(e, chop::tapStep, 1); check(chops(e)[0] == 3 && d.getInt(vMark) & 8, "Place puts it on step 1, once per tap: " + row(chops(e)));
    check(text(e, vFlipName) == "Straight, changed", text(e, vFlipName));
    tap(e, chop::tapStep, 1); check(chops(e)[0] == 0, "a second tap clears the step");
    tap(e, chop::tapStep, 1, 40); tap(e, chop::tapStep, 5, 140);
    check(chops(e)[0] == 3 && chops(e)[4] == 3, "fast and slow double presses count once");
    put(e, vTool, chop::toolRepeat); tap(e, chop::tapStep, 5); check((d.getInt(vMark + 4) & 3) == 1, "Repeat: twice");
    put(e, vTool, chop::toolPitch); tap(e, chop::tapStep, 5); check(d.getInt(vPitch + 4) == 31, "Pitch: up 7");
    put(e, vTool, chop::toolReverse); tap(e, chop::tapStep, 5); check(d.getInt(vMark + 4) & 4, "Backwards");
    put(e, vTool, chop::toolPlace); shot(e, "hand"); const auto edited = chops(e); const auto project = save(e);
    tap(e, chop::tapDo, chop::doBack); check(!(d.getInt(vMark + 4) & 4), "Back undoes the last one"); 
    tap(e, chop::tapDo, chop::doNewFlip); const auto f1 = chops(e); tap(e, chop::tapDo, chop::doNewFlip); const auto f2 = chops(e);
    check(f1 != f2 && text(e, vFlipName) == "Your own flip", "New flip twice: " + row(f1) + "/ " + row(f2)); shot(e, "newflip");
    tap(e, chop::tapDo, chop::doBack); check(chops(e) == f1, "Back brings the first back");
    tap(e, chop::tapDo, chop::doClear); check(row(chops(e)) == "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 ", "Clear empties the steps");
    { e->setParameter(e, chop::pPlayFlip, 1); play(e, 0.1, false); check(play(e, 2, false).loud() < 1e-4, "an empty flip is silent"); e->setParameter(e, chop::pPlayFlip, 0); }
    tap(e, chop::tapFlip, 2); check(d.getInt(vFlipLit) == 2 && chops(e)[0] == 16, "Reverse style: " + row(chops(e)));

    // ---- playing
    e->setParameter(e, chop::pPlayFlip, 1); std::set<int> steps, spots; { Out o; for (int i = 0; i < 30; ++i) { o = play(e, 0.17, false, true); steps.insert(d.getInt(vStep)); spots.insert(d.getInt(vSpot)); } check(o.loud() > 0.005, "Play works with the MPC stopped"); }
    check(steps.size() >= 16 && spots.size() > 20, "the marker visits " + std::to_string(steps.size()) + " steps and " + std::to_string(spots.size()) + " places"); shot(e, "playing");
    now.ppqPos = 0; play(e, 1, true); check(d.getBool(chop::pPlayFlip), "it stays on when the MPC starts"); play(e, 0.2, false); settle(e);
    check(!d.getBool(chop::pPlayFlip) && d.getInt(vStep) == 0, "and goes out when the MPC stops"); settle(e, 900);
    put(e, chop::pWithMpc, 1); check(play(e, 1, false).loud() < 1e-4, "With MPC is silent while stopped"); now.ppqPos = 0; check(play(e, 4, true).loud() > 0.01, "and plays with the MPC"); play(e, 0.1, false); settle(e, 900); put(e, chop::pWithMpc, 0);

    // ---- recipes
    tap(e, chop::tapPack, 3); check(d.getInt(vPackLit) == 3 && d.getInt(vRowLit) == 0, "a pack opens: " + text(e, vRowName) + " / " + text(e, vRowTags)); shot(e, "recipes");
    tap(e, chop::tapDo, chop::doRowsDown); const std::string name = text(e, vRowName + 1); tap(e, chop::tapRow, 2);
    check(d.getInt(vRowLit) == 2 && text(e, vFlipName) == name && d.getInt(chop::pRecipe) == 7, "a recipe line plays that recipe: " + name); shot(e, "recipe");
    { bool like = true; const auto c = chops(e); for (int i = 0; i < 16; ++i) { const int cell = d.getInt(vCell + 8 + i / 2), v = i % 2 ? cell % 7 : cell / 7; like &= v == (c[i] ? 1 + (c[i] - 1) % 6 : 0); } check(like, "its little steps match the FLIP page"); }
    tap(e, chop::tapDo, chop::doSurprise); check(d.getInt(chop::pRecipe) > 0 && d.getInt(vPackLit) == 3, "Surprise me stays in the pack: " + text(e, vFlipName));
    tap(e, chop::tapDo, chop::doBack); check(d.getInt(chop::pRecipe) == 7, "Back returns to the recipe");
    tap(e, chop::tapDo, chop::doSurpriseAll); check(d.getInt(chop::pRecipe) > 0, "Any pack: " + text(e, chop::pRecipePack) + ", " + text(e, vFlipName));
    tap(e, chop::tapDo, chop::doRecipeOff); check(d.getInt(chop::pRecipe) == 0 && text(e, vFlipName) == "Reverse", "No recipe goes back to the style");

    // ---- chops
    tap(e, chop::tapCut, 2); check(text(e, vChops) == "32 chops" && d.getInt(vCutLit) == 2, "32 chops"); shot(e, "32");
    tap(e, chop::tapCut, 4); check(d.getInt(vCutLit) == 4, "hits: " + text(e, vChops)); shot(e, "hits");
    tap(e, chop::tapCut, 1); tap(e, chop::tapPad, 5); check(text(e, vPicked) == "Chop 5" && d.getInt(vSelPad) == 5, "a pad tap picks its chop");
    const std::string was = text(e, chop::pChopStart); tap(e, chop::tapDo, chop::doNudge + 6); check(text(e, chop::pChopStart) != was, "+50 ms: " + was + " to " + text(e, chop::pChopStart));
    tap(e, chop::tapDo, chop::doNudge + 1); check(text(e, chop::pChopStart) == was, "-50 ms goes back: " + text(e, chop::pChopStart));
    tap(e, chop::tapDo, chop::doNudge + 7); shot(e, "nudged");
    const std::string bpm = text(e, vTempo); tap(e, chop::tapDo, chop::doDoubleBpm); check(text(e, vTempo) != bpm, "double tempo: " + text(e, vTempo)); tap(e, chop::tapDo, chop::doHalfBpm); check(text(e, vTempo) == bpm, "half tempo: " + text(e, vTempo));
    note(e, 38, 100); play(e, 0.1, false); settle(e); check(d.getInt(vSelPad) == 3 && text(e, vPicked) == "Chop 3", "hitting an MPC pad picks its chop");

    // ---- samples: the pretend drives of make_media.sh, in MEDIA
    if (const char* m = std::getenv("MEDIA")) browse(e, m);

    // ---- projects
    load(e, project); check(chops(e) == edited && (d.getInt(vMark + 4) & 15) == 13 && d.getInt(vPitch + 4) == 31, "a project brings the steps back: " + row(chops(e)));
    check(save(e).size() == project.size(), "and saves the same size again");
    if (argc > 1) {
        void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL); auto entry = lib ? (AEffect * (*)(audioMasterCallback)) dlsym(lib, "VSTPluginMain") : nullptr;
        check(entry != nullptr, "loads the older build"); if (!entry) return 1;
        const struct { int flip, recipe, cut; float pitch; } tries[] = {{0, 0, 0, 0}, {3, 0, 1, 3}, {7, 0, 3, 0}, {0, 0, 4, -5}, {2, 7, 0, 0}, {5, 42, 0, 2}};
        for (const auto& t : tries) {
            AEffect* o = start(entry([](AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) -> VstIntPtr { return op == audioMasterVersion ? 2400 : op == audioMasterGetTime ? (VstIntPtr)&now : 0; }));
            wait(300); o->setParameter(o, chop::pFlip, t.flip / 7.f); o->setParameter(o, chop::pRecipe, t.recipe / 100.f); o->setParameter(o, chop::pChopMode, t.cut / 6.f); o->setParameter(o, chop::pPitch, (t.pitch + 24) / 48);
            for (int i = 0; i < 6; ++i) { play(o, 0.02, false); wait(60); }
            load(e, save(o)); Out a, b; note(o, 24, 100); now.ppqPos = 0; a = play(o, 8, true); note(e, 24, 100); now.ppqPos = 0; b = play(e, 8, true);
            check(a.l == b.l && a.r == b.r && (a.loud() > 0.005 || !(t.flip || t.recipe)), "an older project sounds the same: flip " + std::to_string(t.flip) + ", recipe " + std::to_string(t.recipe) + ", level " + std::to_string(a.loud()));
            note(e, 24, 0); play(e, 0.1, false); load(o, save(e)); o->dispatcher(o, effClose, 0, 0, nullptr, 0);
        }
    }
    e->dispatcher(e, effClose, 0, 0, nullptr, 0);
    std::printf("\n%s\n", bad ? "FAILED" : "all passed"); return bad != 0;
}
