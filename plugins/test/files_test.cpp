// files_test.cpp - reading WAV and MP3, whole and in parts, damaged ones included, listing drives, and saving chops.
// FULL=folder names a tiny drive (mount -t tmpfs -o size=1m) to fill up; RO=folder a read-only one.
//   sh make_media.sh /tmp/cl_media; g++ -std=c++17 -O1 -g -fsanitize=address,undefined -I../engine files_test.cpp -lpthread -o files_test && ./files_test /tmp/cl_media
#include "chop_engine.h"
#include <filesystem>
using namespace chop;
static int bad = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); bad += !ok; }
static double pitchAt(const Sample& s, double sec)   // from zero crossings over 0.4 s
{
    const size_t a = (size_t)(sec * s.sr), n = (size_t)(0.4 * s.sr); int c = 0; size_t first = 0, last = 0;
    for (size_t i = a + 1; i < a + n && i < s.L.size(); ++i) if (s.L[i - 1] < 0 && s.L[i] >= 0) { if (!c) first = i; last = i; ++c; }
    return c > 1 ? (c - 1) * s.sr / (double)(last - first) : 0;
}
int main(int argc, char** argv)
{
    const std::string media = argc > 1 ? argv[1] : "/tmp/cl_media", dir = media + "/SSD/Beats/Old Loops/";
    for (const char* f : {"Long Take.wav", "Long Song.mp3", "Long VBR.mp3", "No Header.MP3"})
        for (double from : {0.0, 16.0, 100.0, 140.0}) {
            Sample s; const auto t0 = std::chrono::steady_clock::now(); const bool ok = files::load(dir + f, s, from);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            // seconds change pitch on the whole second: measure in the middle of one
            const double hz = ok ? pitchAt(s, 3.3) : 0, want = 200 + 10 * (from + 3), len = s.frames() / s.sr;
            char b[200]; std::snprintf(b, sizeof b, "%s from %.0f s: %.2f s of %.2f, %.1f Hz (%.0f), %.0f ms", f, from, len, s.total, hz, want, ms);
            check(ok && std::fabs(hz - want) < 0.6 && std::fabs(s.total - 150) < 0.15 && std::fabs(len - std::min(32.0, 150 - from)) < 0.15 && std::fabs(s.from - from) < 1e-3, b);
            double l = 0, r = 0; for (size_t i = 0; i < s.frames(); ++i) { l += s.L[i] * s.L[i]; r += s.R[i] * s.R[i]; }
            if (from == 0) check(std::fabs(std::sqrt(r / l) - 0.6) < 0.02, "left and right are kept apart");
        }
    { Sample a, b; files::load(dir + "Long Take.wav", a, 64); files::load(dir + "Long Song.mp3", b, 64);   // the same moment in both
      double best = -1; int at = 0; for (int d = -1200; d <= 1200; ++d) { double c = 0, x = 0, y = 0; for (int i = 44000; i < 52000; ++i) { const double p = a.L[(size_t)i], q = b.L[(size_t)(i + d)]; c += p * q; x += p * p; y += q * q; } c /= std::sqrt(x * y); if (c > best) { best = c; at = d; } }
      check(best > 0.99 && std::abs(at) < 60, "an MP3 part lines up with the WAV: " + std::to_string(at) + " frames, likeness " + std::to_string(best)); }
    { Sample s; check(files::load(dir + "Björk mono.mp3", s) && s.sr == 22050 && s.L == s.R && std::fabs(s.frames() / s.sr - 6) < 0.1, "a mono 22 kHz MP3 with accents in its name"); }
    { Sample s; check(files::load(dir + "Björk mono.mp3", s, 500) && s.from == 0, "a short file always starts at the start"); }
    for (const char* f : {"Broken.mp3", "Empty.mp3", "Broken.wav", "nothing.wav"}) { Sample s; const bool ok = files::load(dir + f, s); check(!ok || s.frames() >= 16, std::string(f) + (ok ? " gave some sound" : " is refused")); }
    // damaged copies: cut short and with bytes changed
    for (const char* f : {"Björk mono.mp3", "Long VBR.mp3", "../../My Song_[ProjectData]/Pool Kick.wav"}) {
        std::vector<char> d; { std::FILE* i = std::fopen((dir + f).c_str(), "rb"); char b[4096]; size_t n; while (d.size() < 400000 && (n = std::fread(b, 1, sizeof b, i)) > 0) d.insert(d.end(), b, b + n); std::fclose(i); }
        const std::string tmp = media + "/damaged" + (std::strstr(f, ".wav") ? ".wav" : ".mp3"); int ok = 0; uint32_t rng = 7;
        for (int k = 0; k < 150; ++k) {
            auto c = d; c.resize(k % 3 ? c.size() : hash32(++rng) % c.size());
            for (int j = 0; j < 1 + k % 40 && !c.empty(); ++j) c[hash32(++rng) % (j % 2 ? c.size() : std::min<size_t>(c.size(), 300))] = (char)hash32(++rng);
            std::FILE* o = std::fopen(tmp.c_str(), "wb"); std::fwrite(c.data(), 1, c.size(), o); std::fclose(o);
            Sample s; ok += files::load(tmp, s, k % 2 ? 40 : 0);
        }
        std::remove(tmp.c_str()); check(true, "150 damaged copies of " + std::string(f) + " did no harm (" + std::to_string(ok) + " still played)");
    }
    std::string names; for (const auto& e : files::drives(media)) names += e.name + ", "; check(names == "Internal drive, SD CARD, SSD, ", "drives: " + names);
    std::vector<files::Entry> v; check(files::list(media + "/SSD", v, true) && v.size() == 3 && v[0].name == "Beats", "folders first, system folders left out");
    v.clear(); files::list(dir.substr(0, dir.size() - 1), v, true); names.clear(); for (const auto& e : v) names += e.name + ", "; std::printf("     %s\n", names.c_str());
    check(names.find("hidden") == std::string::npos && names.find("notes") == std::string::npos && names.find("No Header.MP3") != std::string::npos, "only samples are listed");
    v.clear(); check(!files::list(media + "/gone", v, true) && v.empty(), "a folder that is gone says so");
    // saving chops
    { namespace fs = std::filesystem; const std::string out = media + "/out"; fs::remove_all(out); fs::create_directories(out);
      Sample s; files::load(dir + "../../My Song_[ProjectData]/Pool Kick.wav", s); s.name = " AC/DC: \"Live\"? "; const uint32_t n = (uint32_t)s.frames();
      const std::vector<uint32_t> a{0, 1001, 1003, 50000, 150000}, b{1001, 1003, 50000, 150000, n}; std::string folder; int count = 0;
      const auto save = [&](const std::string& to) { return files::saveChops(to, s, a, b, padName, folder, count); };
      check(save(out) == files::Saved::ok && count == 4 && folder == out + "/AC_DC_ _Live__ chops", "saves the chops, skips one too short to sound: " + folder);
      bool same = true; for (int i : {0, 2, 3, 4}) { Sample c; same &= files::load(folder + "/AC_DC_ _Live__ " + padName(i) + ".wav", c) && c.sr == s.sr && c.L == std::vector<float>(s.L.begin() + a[i], s.L.begin() + b[i]) && c.R == std::vector<float>(s.R.begin() + a[i], s.R.begin() + b[i]); }
      check(same, "24-bit chops come back exactly as they were, left and right");
      s.R = s.L; check(save(out) == files::Saved::ok && folder == out + "/AC_DC_ _Live__ chops 2" && fs::file_size(folder + "/AC_DC_ _Live__ A01.wav") == 44 + 1001 * 3 + 1, "again: a second folder; mono sound gives mono files of an even size");
      s.L[5] = 3.f; s.L[6] = -3.f; s.L[7] = 1.f; save(out); Sample c; files::load(folder + "/AC_DC_ _Live__ A01.wav", c); check(c.L[5] > 0.999f && c.L[6] == -1.f && c.L[7] > 0.999f, "too loud is cut off, not wrapped round");
      s.name = std::string(59, 'x') + "\xC3\xB6\xC3\xB6"; save(out); check(fs::path(folder).filename() == std::string(59, 'x') + " chops", "a long name is cut between letters");
      s.name = "..."; save(out); check(fs::path(folder).filename() == "Sample chops", "a name of dots"); s.name = "Kick";
      check(save(media + "/gone") == files::Saved::noFolder, "a drive that was pulled out");
      if (const char* full = std::getenv("FULL")) { check(save(full) == files::Saved::full && fs::is_empty(full), "a full drive says so, and nothing is left on it"); }
      if (const char* ro = std::getenv("RO")) check(save(ro) == files::Saved::noWrite, "a read-only drive says so");
      fs::remove_all(out); }
    std::printf("%s\n", bad ? "FAILED" : "all passed"); return bad != 0;
}
