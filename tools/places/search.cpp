// search UNITS OUT SECONDS RECORDING...: looks for the places in the instruction cache at which functions push each other out least
// UNITS comes from units.py, for the build that was recorded. A recording is what ares writes with N64_LINES: the lines of code
// (32 bytes) in the order they ran. The cache is 16 KB with one place for each line, so a miss is a visit after another line's at
// that place. Each function in turn is taken out and put where that costs least, which is counted exactly for all 512 places;
// then a few are moved at random and it goes on from there. START=OUT begins with places found before; with SECONDS 0 it only
// counts those. CAP: how many visits of each recording to use. SHAKE: how many times each is used (4), with the translated code from
// jit_hot_end on at another place each time: where it lies is chance, and a function that is called from it must do with any.
// RISK: what a visit to a place behind jit_hot_end counts on top, in misses (0.25). The game's busiest code is moved there while it runs
// (jit_pack()), and one function that is called on every line cost OutRunners a fifth of a picture there.
// Learn from many games, and check with some that weren't used: with 26 the result was worthless for others, with 90 it wasn't.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
typedef unsigned u32;
typedef long long s64;
enum { PLACES = 512, LEAST = 200 };         // functions with fewer visits stay where they are

struct Unit { std::string name; u32 at, size; bool fixed; std::vector<int> offset, line; int place; s64 visits; };
struct Visit { u32 time; int line; };
static std::vector<Unit> units;
static std::vector<std::vector<u32>> times;     // when each line is visited
static int window = PLACES; static double risk;      // from this place on lies the busiest translated code: what a visit there costs on top
static std::vector<Visit> at[PLACES];           // who visits each place, in order

static s64 misses(const std::vector<Visit> &v) { s64 n = 0; int last = -1; for (auto &x : v) if (x.line != last) n++, last = x.line; return n; }
static s64 all_misses() { s64 n = 0; for (auto &v : at) n += misses(v); return n; }

// how many misses it adds when a line with these visits comes to a place with those
static s64 added(const std::vector<u32> &mine, const std::vector<Visit> &there) {
    s64 n = 0; size_t i = 0, j = 0, ni = mine.size(), nj = there.size();
    while (i < ni) {
        if (nj - j > 8 * (ni - i) + 16) {       // few against many: in growing steps, then by halves
            size_t step = 1, k = j;
            while (k < nj && there[k].time < mine[i]) { j = k + 1; k += step; step *= 2; }
            size_t hi = std::min(k, nj);
            while (j < hi) { size_t m = (j + hi) / 2; if (there[m].time < mine[i]) j = m + 1; else hi = m; }
        } else while (j < nj && there[j].time < mine[i]) j++;
        n++; if (j && j < nj && there[j - 1].line == there[j].line) n++;        // the one that was there has to come back
        if (j == nj) break;
        while (i < ni && mine[i] < there[j].time) i++;
    }
    return n;
}
static void take_out(const Unit &u) {
    for (size_t k = 0; k < u.line.size(); k++) {
        auto &v = at[(u.place + u.offset[k]) % PLACES]; int l = u.line[k];
        v.erase(std::remove_if(v.begin(), v.end(), [l](const Visit &x) { return x.line == l; }), v.end());
    }
}
static bool earlier(const Visit &a, const Visit &b) { return a.time < b.time; }
static void put_in(const Unit &u) {
    for (size_t k = 0; k < u.line.size(); k++) {
        auto &v = at[(u.place + u.offset[k]) % PLACES]; size_t was = v.size();
        for (u32 t : times[u.line[k]]) v.push_back({ t, u.line[k] });
        std::inplace_merge(v.begin(), v.begin() + was, v.end(), earlier);
    }
}
static std::vector<s64> cost_of_places(const Unit &u) {
    int nt = u.visits > 2000 ? std::max(1u, std::thread::hardware_concurrency()) : 1, jobs = u.line.size() * 32;
    std::vector<std::vector<s64>> sum(nt, std::vector<s64>(PLACES)); std::atomic<int> next(0); std::vector<std::thread> threads;
    auto work = [&](int w) {
        for (int job; (job = next++) < jobs; ) for (int b = 0; b < 16; b++) {
            int k = job / 32, p = job % 32 * 16 + b; sum[w][(p - u.offset[k]) & (PLACES - 1)] += added(times[u.line[k]], at[p]);
        }
    };
    for (int w = 1; w < nt; w++) threads.emplace_back(work, w);
    work(0); for (auto &t : threads) t.join();
    for (int w = 1; w < nt; w++) for (int p = 0; p < PLACES; p++) sum[0][p] += sum[w][p];
    for (size_t k = 0; k < u.line.size(); k++) for (int p = window; p < PLACES; p++) sum[0][(p - u.offset[k]) & (PLACES - 1)] += s64(risk * times[u.line[k]].size());
    return sum[0];
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "search UNITS OUT SECONDS RECORDING...\n"); return 1; }
    setbuf(stdout, 0); double seconds = atof(argv[3]); size_t cap = getenv("CAP") ? atol(getenv("CAP")) : ~(size_t)0;
    FILE *f = fopen(argv[1], "r"); char name[200]; u32 a, size; int place;
    if (!f) { perror(argv[1]); return 1; }
    while (fscanf(f, "%199s %x %u", name, &a, &size) == 3) { a &= 0x1fffffff; bool fixed = name[0] == '!'; units.push_back({ name + fixed, a, size, fixed, {}, {}, int(a >> 5) % PLACES, 0 }); }
    fclose(f);

    std::unordered_map<u32, int> owner, known;      // a line that two functions share goes to the one with more of it
    auto share = [](const Unit &u, u32 l) { return std::min(u.at + u.size, (l + 1) << 5) - std::max(u.at, l << 5); };
    for (size_t i = 0; i < units.size(); i++) for (u32 l = units[i].at >> 5; l <= (units[i].at + units[i].size - 1) >> 5; l++) {
        auto o = owner.find(l); if (o == owner.end() || share(units[i], l) > share(units[o->second], l)) owner[l] = i;
    }
    u32 top = 0; for (auto &u : units) top = std::max(top, (u.at + u.size) >> 5);          // translated code lies behind all functions
    std::vector<u32> number; std::vector<bool> moves; u32 now = 0; int files = argc - 4;
    int turns = getenv("SHAKE") ? atoi(getenv("SHAKE")) : 4, from = PLACES;
    for (auto &u : units) if (u.name == "jit_hot_end") from = window = u.place;
    risk = getenv("RISK") ? atof(getenv("RISK")) : .25;
    for (int i = 4; i < argc; i++) for (int turn = 0; turn < turns; turn++) {
        f = fopen(argv[i], "rb"); if (!f) { perror(argv[i]); return 1; }
        u32 l, last = ~0u; size_t n = 0;
        while (n < cap && fread(&l, 4, 1, f) == 1) {
            if (l == last) continue;
            last = l; if (l % PLACES >= (u32)from && l > top) l = (l - l % PLACES + from + (l % PLACES - from + (PLACES - from) * turn / turns) % (PLACES - from)) | (u32)turn << 28;
            n++; auto [k, is_new] = known.try_emplace(l, (int)number.size());
            if (is_new) {
                number.push_back(l); times.emplace_back(); auto o = owner.find(l); bool m = o != owner.end() && !units[o->second].fixed; moves.push_back(m);
                if (m) { Unit &u = units[o->second]; u.line.push_back(k->second); u.offset.push_back(l - (u.at >> 5)); }
            }
            times[k->second].push_back(now++);
        }
        fclose(f);
    }
    if (getenv("START") && (f = fopen(getenv("START"), "r"))) {
        char rest[200]; while (fscanf(f, "%199s %d%199[^\n]", name, &place, rest) >= 2) for (auto &u : units) if (u.name == name) u.place = place;
        fclose(f);
    }
    for (size_t l = 0; l < number.size(); l++) if (!moves[l]) for (u32 t : times[l]) at[number[l] % PLACES].push_back({ t, (int)l });
    std::vector<int> order;
    for (size_t i = 0; i < units.size(); i++) {
        Unit &u = units[i]; for (size_t k = 0; k < u.line.size(); k++) { u.visits += times[u.line[k]].size(); for (u32 t : times[u.line[k]]) at[(u.place + u.offset[k]) % PLACES].push_back({ t, u.line[k] }); }
        if (u.visits > LEAST) order.push_back(i);
    }
    for (auto &v : at) std::sort(v.begin(), v.end(), earlier);
    s64 count = all_misses(), best = count, risky = 0;
    for (auto &u : units) if (u.visits > LEAST) for (size_t k = 0; k < u.line.size(); k++) if ((u.place + u.offset[k]) % PLACES >= window) risky += s64(risk * times[u.line[k]].size());
    best = count += risky; double each = files * turns;
    printf("%d recordings, %d times each, %u visits, %zu functions to move: %.0f misses a recording, %.0f of them only a risk\n", files, turns, now, order.size(), count / each, risky / each);
    if (seconds <= 0) return 0;

    std::vector<int> found; for (auto &u : units) found.push_back(u.place);
    auto start = std::chrono::steady_clock::now(); auto passed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
    std::mt19937 random(1); auto below = [&](size_t n) { return size_t(random() % n); };
    auto move = [&](Unit &u, bool anywhere) {
        take_out(u); auto cost = cost_of_places(u); int was = u.place, to = was;
        if (anywhere) { std::vector<int> by(PLACES); std::iota(by.begin(), by.end(), 0); std::sort(by.begin(), by.end(), [&](int x, int y) { return cost[x] < cost[y]; }); to = by[below(200)]; }
        else for (int p = 0; p < PLACES; p++) if (cost[p] < cost[to]) to = p;
        u.place = to; put_in(u); count += cost[to] - cost[was];
    };
    std::sort(order.begin(), order.end(), [](int x, int y) { return units[x].visits > units[y].visits; });
    for (int round = 0; passed() < seconds; round++) {
        std::vector<int> turn = order;
        if (round) { for (int k = 2 + below(4); k; k--) move(units[order[std::min(below(order.size()), below(order.size()))]], true); std::shuffle(turn.begin(), turn.end(), random); }
        size_t enough = round ? turn.size() / 2 : turn.size(), idle = 0;
        for (size_t z = 0; idle < enough && passed() < seconds; z = (z + 1) % turn.size()) { s64 was = count; move(units[turn[z]], false); idle = count < was - was / 20000 ? 0 : idle + 1; }
        if (count < best) {
            best = count; for (size_t i = 0; i < units.size(); i++) found[i] = units[i].place;
            f = fopen(argv[2], "w"); if (!f) { perror(argv[2]); return 1; }
            for (int i : order) fprintf(f, "%s %d %u %u %lld\n", units[i].name.c_str(), found[i], units[i].at & 31, units[i].size, units[i].visits / turns);
            fclose(f); printf("%5.0f s: %.0f\n", passed(), best / each);
        } else {
            for (size_t i = 0; i < units.size(); i++) if (units[i].place != found[i]) { take_out(units[i]); units[i].place = found[i]; put_in(units[i]); }
            count = best;
        }
    }
}
