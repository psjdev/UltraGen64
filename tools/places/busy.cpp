// busy UNITS RECORDING...: how much code each recorded scene keeps busy, and how much depends on where it happens to lie
// UNITS and recordings as for search.cpp. A line of code (32 bytes) is busy when it is visited at least OFTEN (40) times a picture; the
// instruction cache holds 512. "misses" is a picture's, with the game's translated code at 16 different spots behind
// jit_hot_end: the best, the average and the worst. 40 cycles each. LIST=1: the functions that miss most over all scenes.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>
typedef unsigned u32;
struct Unit { std::string name; u32 at, size; double busy, visits, missed; };
int main(int argc, char **argv) {
    enum { PLACES = 512, SPOTS = 16 }; int often = getenv("OFTEN") ? atoi(getenv("OFTEN")) : 40, pictures = 3;
    std::vector<Unit> units; char name[200]; u32 a, size, top = 0, window = PLACES; FILE *f = argc > 2 ? fopen(argv[1], "r") : 0; if (!f) { fprintf(stderr, "busy UNITS RECORDING...\n"); return 1; }
    while (fscanf(f, "%199s %x %u", name, &a, &size) == 3) { a &= 0x1fffffff; std::string n = name + (name[0] == '!'); units.push_back({ n, a, size, 0, 0, 0 }); top = std::max(top, (a + size) >> 5); if (n == "jit_hot_end") window = (a >> 5) % PLACES; }
    fclose(f); std::sort(units.begin(), units.end(), [](const Unit &x, const Unit &y) { return x.at < y.at; });
    double all[6] = { 0 }, games_missed = 0, others_missed = 0; printf("%7s %7s %7s %7s %7s %7s\n", "ours", "game's", "best", "average", "worst", "swing");
    for (int i = 2; i < argc; i++) {
        std::vector<u32> v; u32 buf[4096]; size_t n; f = fopen(argv[i], "rb"); if (!f) { perror(argv[i]); return 1; }
        while ((n = fread(buf, 4, 4096, f))) for (size_t k = 0; k < n; k++) if (v.empty() || v.back() != buf[k]) v.push_back(buf[k]);
        fclose(f); std::unordered_map<u32, int> count; for (u32 l : v) count[l]++;
        double ours = 0, games = 0;
        for (auto &c : count) if (c.second >= often * pictures) {
            if (c.first > top) { games += 32; continue; }
            ours += 32; auto u = std::upper_bound(units.begin(), units.end(), (c.first << 5) + 31, [](u32 x, const Unit &y) { return x < y.at; }); if (u != units.begin() && (--u)->at + u->size > (c.first << 5)) u->busy += 32, u->visits += c.second;
        }
        double best = 1e18, worst = 0, sum = 0; std::unordered_map<u32, int> missed;
        for (int s = 0; s < SPOTS; s++) {
            u32 held[PLACES] = { 0 }; long misses = 0;
            for (u32 l : v) { u32 p = l % PLACES; if (l > top && p >= window) p = window + (p - window + (PLACES - window) * s / SPOTS) % (PLACES - window); if (held[p] != l) held[p] = l, misses++, missed[l > top ? top + 1 : l]++; }
            double m = double(misses) / pictures; best = std::min(best, m); worst = std::max(worst, m); sum += m;
        }
        for (auto &c : missed) {
            if (c.first > top) { games_missed += double(c.second) / SPOTS / pictures; continue; }
            auto u = std::upper_bound(units.begin(), units.end(), (c.first << 5) + 31, [](u32 x, const Unit &y) { return x < y.at; }); if (u != units.begin() && (--u)->at + u->size > (c.first << 5)) u->missed += double(c.second) / SPOTS / pictures; else others_missed += double(c.second) / SPOTS / pictures;
        }
        double r[6] = { ours, games, best, sum / SPOTS, worst, worst - best }; for (int k = 0; k < 6; k++) all[k] += r[k];
        if (!getenv("LIST")) { const char *s = argv[i]; for (const char *p = s; *p; p++) if (*p == '/') s = p + 1; for (double x : r) printf("%7.0f ", x); printf("%s\n", s); }
    }
    for (double x : all) printf("%7.0f ", x / (argc - 2)); printf("average of %d scenes\n", argc - 2);
    if (getenv("LIST")) {
        std::sort(units.begin(), units.end(), [](const Unit &x, const Unit &y) { return x.missed > y.missed; }); printf("%6.0f misses a picture in the game's code, %.0f in the libraries\n", games_missed / (argc - 2), others_missed / (argc - 2));
        for (int k = 0; k < 50 && k < (int)units.size(); k++) printf("%6.0f misses a picture, %5.0f busy bytes, %6u in all, %7.0f visits  %s\n", units[k].missed / (argc - 2), units[k].busy / (argc - 2), units[k].size, units[k].visits / (argc - 2) / pictures, units[k].name.c_str());
    }
}
