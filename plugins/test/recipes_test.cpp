// Checks cookRecipe() against the app's own cook():  node recipes_ref.mjs > ref.txt && ./recipes_test ref.txt
#include "chop_engine.h"
#include <fstream>
#include <iostream>
#include <sstream>
int main(int, char** argv)
{
    std::ifstream f(argv[1]); std::string line; long rows = 0, bad = 0;
    static const char* cuts[8] = {"16", "32", "trans", "time4", "time2", "time1", "time0.5", "time0.25"};
    while (std::getline(f, line)) {
        std::istringstream is(line); int n, mn, i, speed, swing, lock; std::string name, cut, rev;
        is >> n >> mn >> i >> name >> cut >> speed >> swing >> lock;
        const auto& r = chop::recipes::kAll[i]; chop::Cooked c; chop::cookRecipe(r, n, mn != 0, c);
        std::string nm = chop::recipeName(i / 100, i % 100 + 1); for (auto& x : nm) if (x == ' ') x = '_';
        bool ok = nm == name && cut == cuts[r.cut] && c.speed == speed && std::lround(c.swing * 100) + 50 == swing && r.lock == lock;
        for (int* a : {c.step, c.pitch, c.ratchet}) for (int k = 0; k < 16; ++k) { int v; is >> v; ok = ok && v == a[k]; }
        is >> rev; for (int k = 0; k < n; ++k) ok = ok && (rev[(size_t)k] == '1') == (c.rev[(size_t)k] != 0);
        if (!ok && bad++ < 5) std::cout << "MISMATCH " << line << "\n";
        ++rows;
    }
    std::cout << rows << " results compared, " << bad << " different\n";
    return bad || rows != 2100 * 12 ? 1 : 0;
}
