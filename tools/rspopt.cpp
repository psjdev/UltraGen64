// Reorders straight-line RSP code so that it stalls less and issues more pairs.
// usage: rspopt IN.bin OUT.bin SECONDS THREADS VPOOL SPOOL   (big-endian instruction words, no branches)
// VPOOL and SPOOL are masks of vector and scalar registers that hold nothing at the region's start and
// end; values in them move to other registers of the pool as it suits. A single-lane load starts
// a new value unless the register was last written by one too; a single-byte load never does.
// The cost model is the one ares uses, which was checked against consoles by its authors:
// one scalar and one vector instruction a cycle, vector results after 4 cycles, loads after 3,
// and a store-type instruction (also mfc2) must not come two cycles after a load.
// Loads and stores with the zero register as base are ordered by address; with any other base
// they are taken to touch tables and buffers that don't overlap.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <bitset>
#include <random>
#include <thread>
#include <mutex>
#include <chrono>
typedef uint32_t u32; typedef uint8_t u8;
enum { MAXN = 1000, ACC = 0, VCC = 1, VCO = 2, VCE = 3 };
struct Op {
    u32 w; bool vec, load, store; u32 ruse, rdef; bool bypass; u32 vuse, vdef;
    u8 vlu[32], vld[32];            // lanes used and defined
    int fuse, fdef;                 // bit per ACC, VCC, VCO, VCE
    bool nzvco;                     // leaves VCO in a state someone may want
    int mem, maddr, msize;          // 1 load, 2 store with zero base; 0 none/other
    int web[2][32];                 // [scalar, vector][register]: which pool value it is, or -1; a use
    int wdef[2];                    // the pool value it writes, or -1
    int dsh[2], drg[2];             // where the written register stands in the word
};
static std::vector<Op> op; static int N;
static std::vector<int> succ[MAXN]; static int npred0[MAXN];
static std::vector<int> webuse[4][MAXN];        // the uses of a def
static int webof[4][MAXN];                      // the def an op uses, or -1
static std::bitset<MAXN> need[4][MAXN];         // must be issued before this def opens its web
static int height0[MAXN];
static u32 pool[2]; static std::vector<int> webops[2];   // number of operations on each pool value
static std::vector<int> webreg[2];
static u8 lanes(int e) { return e < 8 ? 0xff : 1 << (e & 7); }
static Op dec(u32 w) {
    Op o; memset(&o, 0, sizeof o); o.w = w; int c = w >> 26, rs = w >> 21 & 31, rt = w >> 16 & 31, rd = w >> 11 & 31, sa = w >> 6 & 31, f = w & 63; int imm = (int16_t)w;
    auto V = [&](int r, u8 l) { o.vuse |= 1u << r; o.vlu[r] |= l; }; auto D = [&](int r, u8 l) { o.vdef |= 1u << r; o.vld[r] |= l; };
    if (c == 0) {
        if (f == 8 || f == 9 || f == 13) { fprintf(stderr, "branch in the region: %08x\n", w); exit(1); }
        o.ruse = 1u << rt | (f >= 4 ? 1u << rs : 0); o.rdef = 1u << rd; o.bypass = true;
    } else if (c < 8) { fprintf(stderr, "branch in the region: %08x\n", w); exit(1); }
    else if (c < 16) { o.ruse = c == 15 ? 0 : 1u << rs; o.rdef = 1u << rt; o.bypass = true; }
    else if (c == 18) {
        if (rs & 16) {
            o.vec = true; int e = rs & 15; o.fdef = 1;
            if (f < 16) { V(rd, 255); V(rt, lanes(e)); D(sa, 255); if (f >= 8) o.fuse = 1; }
            else if (f == 29) { D(sa, 255); o.fuse = 1; o.fdef = 0; }
            else if (f < 0x20) { V(rd, 255); V(rt, lanes(e)); D(sa, 255); if (f == 16 || f == 17) o.fuse |= 4; o.fdef |= 4; o.nzvco = f == 20 || f == 21; }
            else if (f < 0x24) { V(rd, 255); V(rt, lanes(e)); D(sa, 255); o.fuse |= 4; o.fdef |= 6; }
            else if (f < 0x27) { V(rd, 255); V(rt, lanes(e)); D(sa, 255); o.fuse |= f == 0x24 ? 14 : 0; o.fdef |= 14; o.nzvco = f == 0x25; }
            else if (f == 0x27) { V(rd, 255); V(rt, lanes(e)); D(sa, 255); o.fuse |= 2; o.fdef |= 4; }
            else if (f < 0x2e) { V(rd, 255); V(rt, lanes(e)); D(sa, 255); }
            else if (f == 0x33) { V(rt, 255); D(sa, 1 << (rd & 7)); }
            else if (f == 0x37) o.fdef = 0;
            else { fprintf(stderr, "vector op %02x not handled\n", f); exit(1); }
        } else if (rs == 0) { o.load = o.store = true; o.rdef = 1u << rt; V(rd, 1 << (w >> 8 & 7) | (w >> 7 & 1 ? 1 << ((w >> 8) + 1 & 7) : 0)); }
        else if (rs == 4) { o.load = o.store = true; o.ruse = 1u << rt; D(rd, 1 << (w >> 8 & 7)); }
        else if (rs == 2) { o.load = o.store = true; o.rdef = 1u << rt; o.fuse = (rd & 3) == 0 ? 4 : (rd & 3) == 1 ? 2 : 8; }
        else { fprintf(stderr, "cop2 %08x not handled\n", w); exit(1); }
    } else if (c >= 0x20 && c < 0x2c) {
        int st = c >= 0x28; o.ruse = 1u << rs | (st ? 1u << rt : 0); if (!st) o.rdef = 1u << rt; o.load = !st; o.store = st;
        if (rs == 0) { o.mem = st ? 2 : 1; o.maddr = imm; o.msize = (c & 3) == 3 ? 4 : (c & 3) + 1; }
        if (st && rs) o.mem = 3;
    } else if (c == 0x32 || c == 0x3a) {
        int st = c == 0x3a, k = rd, e = w >> 7 & 15; static const int sz[12] = { 1, 2, 4, 8, 16, 16, 8, 8, 16, 16, 16, 16 }; o.ruse = 1u << rs; o.load = !st; o.store = st;
        int off = (int)(w & 127) << 25 >> 25; u8 l = 255; if (k < 4) { l = 0; for (int b = e; b < e + sz[k] && b < 16; b++) l |= 1 << (b >> 1); } else if (k == 5 && !st) l = 0x7f;       // (the rest of an unaligned one: goes on with the value that LQV began)
        if (k == 11) { fprintf(stderr, "transpose not handled\n"); exit(1); }
        if (st) V(rt, l); else D(rt, l);
        if (rs == 0) { o.mem = st ? 2 : 1; o.maddr = off * sz[k]; o.msize = sz[k]; } else if (st) o.mem = 3;
    } else { fprintf(stderr, "%08x not handled\n", w); exit(1); }
    o.rdef &= ~1u; o.ruse &= ~1u; return o;
}
// operand places of a word: shift, vector?, written?
struct Opd { int sh; bool v, d; };
static std::vector<Opd> opds(const Op &o) {
    u32 w = o.w; int c = w >> 26, rs = w >> 21 & 31, f = w & 63; std::vector<Opd> r;
    auto S = [&](int sh, bool d) { r.push_back({ sh, false, d }); }; auto V = [&](int sh, bool d) { r.push_back({ sh, true, d }); };
    if (c == 0) { if (f >= 4) S(21, 0); S(16, 0); S(11, 1); }
    else if (c < 16) { if (c != 15) S(21, 0); S(16, 1); }
    else if (c == 18 && rs & 16) { if (f == 0x37) return r; if (f == 0x33) { V(16, 0); V(6, 1); } else { if (f != 29) { V(11, 0); V(16, 0); } V(6, 1); } }
    else if (c == 18) { if (rs == 0) { V(11, 0); S(16, 1); } else if (rs == 4) { S(16, 0); V(11, 1); } else S(16, 1); }
    else if (c < 0x28) { S(21, 0); S(16, 1); } else if (c < 0x2c) { S(21, 0); S(16, 0); }
    else if (c == 0x32) { S(21, 0); V(16, 1); } else { S(21, 0); V(16, 0); }
    return r;
}
static void webs() {
    for (int k = 0; k < 2; k++) {
        int cur[32]; bool part[32] = {}; for (int &x : cur) x = -1; webops[k].clear(); webreg[k].clear();
        for (auto &o : op) {
            for (int r = 0; r < 32; r++) o.web[k][r] = -1; o.wdef[k] = -1; u32 use = k ? o.vuse : o.ruse, def = k ? o.vdef : o.rdef; int touched = -1;
            for (int r = 0; r < 32; r++) if (use >> r & 1 && pool[k] >> r & 1) { if (cur[r] < 0) { fprintf(stderr, "pool register %d (%s) is read before it is written: %08x\n", r, k ? "vector" : "scalar", o.w); exit(1); } o.web[k][r] = cur[r]; webops[k][cur[r]]++; }
            for (int r = 0; r < 32; r++) if (def >> r & 1 && pool[k] >> r & 1) {
                bool p = k && o.vld[r] != 255; if (!(p && (part[r] || (o.w >> 26 == 0x32 && (!(o.w >> 11 & 31) || (o.w >> 11 & 31) == 5) && cur[r] >= 0) || (o.w >> 26 == 18 && cur[r] >= 0)))) { cur[r] = webops[k].size(); webops[k].push_back(0); webreg[k].push_back(r); }
                part[r] = p; if (use >> r & 1 && o.web[k][r] == cur[r]) ; else webops[k][cur[r]]++; o.wdef[k] = cur[r];
            }
        }
    }
}
static u32 remap(int i, const std::vector<int> *phys) {
    const Op &o = op[i]; u32 w = o.w;
    for (auto &d : opds(o)) { int r = o.w >> d.sh & 31, k = d.v; if (!(pool[k] >> r & 1) || (!k && !r)) continue; int b = d.d ? o.wdef[k] : o.web[k][r]; w = (w & ~(31u << d.sh)) | (u32)phys[k][b] << d.sh; }
    return w;
}
static std::bitset<MAXN> anc[MAXN];
static void graph() {
    std::vector<std::vector<bool>> E(N, std::vector<bool>(N));
    for (int j = 0; j < N; j++) for (int i = 0; i < j; i++) {
        Op &a = op[i], &b = op[j]; u32 np = ~pool[0], nv = ~pool[1]; bool d = (a.rdef & (b.ruse | b.rdef) & np) || (a.ruse & b.rdef & np);
        for (int k = 0; k < 2 && !d; k++) {
            if (a.wdef[k] >= 0) { for (int r = 0; r < 32; r++) if (b.web[k][r] == a.wdef[k] && (!k || a.vld[webreg[k][a.wdef[k]]] & b.vlu[r])) d = true; if (b.wdef[k] == a.wdef[k] && (!k || a.vld[webreg[k][a.wdef[k]]] & b.vld[webreg[k][a.wdef[k]]])) d = true; }
            if (b.wdef[k] >= 0) for (int r = 0; r < 32; r++) if (a.web[k][r] == b.wdef[k] && (!k || a.vlu[r] & b.vld[r])) d = true;
        }
        for (u32 m = (a.vdef & (b.vuse | b.vdef) | a.vuse & b.vdef) & nv; m && !d; m &= m - 1) { int r = __builtin_ctz(m); if (a.vld[r] & (b.vlu[r] | b.vld[r]) || a.vlu[r] & b.vld[r]) d = true; }
        if (a.mem && b.mem && (a.mem | b.mem) == 2 | (a.mem ^ b.mem) == 3) if ((a.mem == 2 || b.mem == 2) && a.mem < 3 && b.mem < 3 && a.maddr < b.maddr + b.msize && b.maddr < a.maddr + a.msize) d = true;
        if (d) E[i][j] = true;
    }
    for (int f = 0; f < 4; f++) {
        int cur = -1; std::vector<int> uses;
        for (int j = 0; j < N; j++) {
            webof[f][j] = -1; int own = cur;
            if (op[j].fuse >> f & 1 && cur >= 0) { webof[f][j] = cur; webuse[f][cur].push_back(j); E[cur][j] = true; }
            if (op[j].fdef >> f & 1) {
                if (own >= 0 && webof[f][j] == own) for (int u : webuse[f][own]) if (u != j) E[u][j] = true;
                cur = f == VCO && !op[j].nzvco ? -1 : j;
            }
        }
    }
    for (int j = 0; j < N; j++) { npred0[j] = 0; for (int i = 0; i < j; i++) if (E[i][j]) { succ[i].push_back(j); npred0[j]++; anc[j] |= anc[i]; anc[j][i] = 1; } }
    for (int f = 0; f < 4; f++) for (int d = 0; d < N; d++) for (int u : webuse[f][d]) for (int k = 0; k < N; k++)
        if (anc[u][k] && k != d && op[k].fdef >> f & 1 && !anc[d][k] && webof[f][k] != d) need[f][d][k] = 1;
    for (int i = N; i--;) { int h = 0; for (int s : succ[i]) { int l = 1; auto fl = [&](int k) { const Op &a = op[i], &b = op[s]; if (a.wdef[k] >= 0) { for (int r = 0; r < 32; r++) if (b.web[k][r] == a.wdef[k]) return true; return false; } return ((k ? a.vdef & b.vuse : a.rdef & b.ruse) & ~pool[k]) != 0; };
        if (fl(1)) l = 4; else if (!op[i].bypass && fl(0)) l = 3; h = std::max(h, height0[s] + l); } height0[i] = h; }
}
struct St { struct S { bool load; u32 r, v; } p[3]; };
struct Sim {
    St s; int clk; Sim() { memset(&s, 0, sizeof s); clk = 0; }
    static int stalls(const St &s, u32 ruse, u32 vuse, bool store) {
        int k = 0; if (ruse & s.p[0].r) k = 2; else if (ruse & s.p[1].r) k = 1;
        int v = 0; if (vuse & s.p[0].v) v = 3; else if (vuse & s.p[1].v) v = 2; else if (vuse & s.p[2].v) v = 1;
        // ares stalls for scalars, then for vectors with what is left
        if (v > k) k = v;
        if (store) for (;;) { bool l = k == 0 ? s.p[1].load : k == 1 ? s.p[0].load : false; if (!l) break; k++; }
        return k;
    }
    void step(int k, bool load, u32 r, u32 v) { for (int i = 0; i < k; i++) { s.p[2] = s.p[1]; s.p[1] = s.p[0]; s.p[0] = {}; } s.p[2] = s.p[1]; s.p[1] = s.p[0]; s.p[0] = { load, r, v }; clk += k + 1; }
};
static bool dual(const Op &a, const Op &b) { return a.vec != b.vec && !(a.vdef & (b.vuse | b.vdef)) && !((a.fdef & 14) & ((b.fuse | b.fdef) & 14)); }
static int cost(const std::vector<u32> &o) {
    Sim m; static thread_local std::vector<Op> d; d.clear(); for (u32 w : o) d.push_back(dec(w));
    for (int i = 0; i < N;) {
        const Op &a = d[i]; u32 ru = a.ruse, vu = a.vuse, rd = a.bypass ? 0 : a.rdef, vd = a.vdef; bool l = a.load, s = a.store; i++;
        if (i < N && dual(a, d[i])) { const Op &b = d[i]; ru |= b.ruse; vu |= b.vuse; rd |= b.bypass ? 0 : b.rdef; vd |= b.vdef; l |= b.load; s |= b.store; i++; }
        m.step(Sim::stalls(m.s, ru, vu, s), l, rd, vd);
    }
    return m.clk;
}
struct Phys { u32 ru, rd, vu, vd; };
static int sched(const std::vector<float> &pr, std::vector<int> &out, std::vector<int> *phys, int limit) {
    int np[MAXN]; memcpy(np, npred0, sizeof(int) * N); static thread_local std::vector<int> ready; ready.clear(); std::bitset<MAXN> done; int open[4] = { -1, -1, -1, -1 }, left[4] = {};
    for (int i = 0; i < N; i++) if (!np[i]) ready.push_back(i);
    out.clear(); Sim m; static thread_local std::vector<int> wl[2]; int nf[2]; u32 fr[2] = { pool[0], pool[1] };
    for (int k = 0; k < 2; k++) { wl[k] = webops[k]; phys[k].assign(webops[k].size(), -1); nf[k] = __builtin_popcount(pool[k]); }
    // physical registers; a value about to begin has none yet, which costs nothing
    auto ph = [&](int i) {
        const Op &o = op[i]; Phys p = { o.ruse & ~pool[0], o.bypass ? 0 : o.rdef & ~pool[0], o.vuse & ~pool[1], o.vdef & ~pool[1] };
        for (u32 q = o.ruse & pool[0]; q; q &= q - 1) p.ru |= 1u << phys[0][o.web[0][__builtin_ctz(q)]];
        for (u32 q = o.vuse & pool[1]; q; q &= q - 1) p.vu |= 1u << phys[1][o.web[1][__builtin_ctz(q)]];
        if (o.wdef[0] >= 0 && !o.bypass && phys[0][o.wdef[0]] >= 0) p.rd |= 1u << phys[0][o.wdef[0]];
        if (o.wdef[1] >= 0 && phys[1][o.wdef[1]] >= 0) p.vd |= 1u << phys[1][o.wdef[1]];
        return p;
    };
    auto ok = [&](int i) {
        const Op &o = op[i];
        for (int k = 0; k < 2; k++) if (o.wdef[k] >= 0 && phys[k][o.wdef[k]] < 0 && !fr[k]) {
            // full: only if one of its sources ends here
            bool e = false; for (u32 q = (k ? o.vuse : o.ruse) & pool[k]; q; q &= q - 1) if (wl[k][o.web[k][__builtin_ctz(q)]] == 1) e = true; if (!e) return false;
        }
        for (int f = 0; f < 4; f++) {
            if (open[f] >= 0) {
                bool mine = webof[f][i] == open[f];
                if (o.fdef >> f & 1 && !(mine && left[f] == 1)) return false;
                if (o.fuse >> f & 1 && !mine) return false;
            }
            if (o.fdef >> f & 1 && !webuse[f][i].empty() && (need[f][i] & ~done).any()) return false;
        }
        return true;
    };
    auto take = [&](int k0) {
        int i = ready[k0]; ready[k0] = ready.back(); ready.pop_back(); out.push_back(i); done[i] = 1; const Op &o = op[i];
        for (int k = 0; k < 2; k++) {
            int seen[4], ns = 0;
            for (u32 q = (k ? o.vuse : o.ruse) & pool[k]; q; q &= q - 1) { int b = o.web[k][__builtin_ctz(q)]; bool dup = false; for (int z = 0; z < ns; z++) dup |= seen[z] == b; if (dup) continue; seen[ns++] = b; if (!--wl[k][b]) fr[k] |= 1u << phys[k][b]; }
            int b = o.wdef[k]; if (b >= 0) {
                if (phys[k][b] < 0) {   // the register that has been free longest would be best; any that is not in flight will do
                    u32 fl = k ? m.s.p[0].v | m.s.p[1].v | m.s.p[2].v : m.s.p[0].r | m.s.p[1].r, c = fr[k] & ~fl; if (!c) c = fr[k]; int r = __builtin_ctz(c); phys[k][b] = r; fr[k] &= ~(1u << r);
                }
                bool dup = false; for (int z = 0; z < ns; z++) dup |= seen[z] == b; if (!dup && !--wl[k][b]) fr[k] |= 1u << phys[k][b];
            }
        }
        for (int f = 0; f < 4; f++) {
            if (o.fuse >> f & 1 && webof[f][i] == open[f] && open[f] >= 0 && !--left[f]) open[f] = -1;
            if (o.fdef >> f & 1 && !webuse[f][i].empty()) { open[f] = i; left[f] = webuse[f][i].size(); }
        }
        for (int s : succ[i]) if (!--np[s]) ready.push_back(s);
        return i;
    };
    while ((int)out.size() < N) {
        if (m.clk > limit) return 1 << 20;
        float bs = -1e9; int bk = -1, st = 0; bool tight = __builtin_popcount(fr[1]) < 3;
        for (int k = 0; k < (int)ready.size(); k++) {
            int i = ready[k]; if (!ok(i)) continue; const Op &o = op[i]; Phys p = ph(i); int q = Sim::stalls(m.s, p.ru, p.vu, o.store); float s = pr[i] - 6.f * q;
            if (tight) { if (o.wdef[1] >= 0 && phys[1][o.wdef[1]] < 0) s -= 8; for (u32 u = o.vuse & pool[1]; u; u &= u - 1) if (wl[1][o.web[1][__builtin_ctz(u)]] == 1) s += 8; }
            if (s > bs) bs = s, bk = k, st = q;
        }
        if (bk < 0) return 1 << 20;
        Phys pa = ph(ready[bk]); int i = take(bk); const Op &a = op[i]; Phys p2 = ph(i); u32 rd = p2.rd, vd = p2.vd; bool l = a.load; bs = -1e9; bk = -1;
        for (int k = 0; k < (int)ready.size(); k++) {
            int j = ready[k]; const Op &b = op[j]; if (a.vec == b.vec || (a.fdef & 14) & ((b.fuse | b.fdef) & 14) || !ok(j)) continue; Phys p = ph(j); if (vd & (p.vu | p.vd)) continue;
            if (b.wdef[1] >= 0 && phys[1][b.wdef[1]] < 0 && !(fr[1] & ~vd)) continue;
            if (Sim::stalls(m.s, pa.ru | p.ru, pa.vu | p.vu, a.store | b.store) > st) continue; if (pr[j] > bs) bs = pr[j], bk = k;
        }
        if (bk >= 0) { int j = take(bk); Phys p = ph(j); rd |= p.rd; vd |= p.vd; l |= op[j].load; }
        m.step(st, l, rd, vd);
    }
    return m.clk;
}
int main(int c, char **v) {
    FILE *f = fopen(v[1], "rb"); u8 b[4]; int total = 0; while (fread(b, 1, 4, f) == 4) { total++; u32 w = b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; if (w) op.push_back(dec(w)); } fclose(f);
    pool[1] = strtoul(v[5], 0, 0); pool[0] = strtoul(v[6], 0, 0) & ~1u;
    N = op.size(); webs(); graph(); std::vector<u32> best(N); for (int i = 0; i < N; i++) best[i] = op[i].w; int start = cost(best), bc = start, nv = 0; for (auto &o : op) nv += o.vec;
    std::mutex mu; double secs = atof(v[3]); int T = atoi(v[4]); auto t0 = std::chrono::steady_clock::now(); std::vector<std::thread> th; long iters = 0; int crit = 0; for (int i = 0; i < N; i++) crit = std::max(crit, height0[i] + 1);
    auto now = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    for (int t = 0; t < T; t++) th.emplace_back([&, t] {
        std::mt19937 g(t + 1); std::normal_distribution<float> nd(0, 1); std::vector<float> p(N), q; std::vector<int> o, ph[2]; std::vector<u32> w(N); int round = 0; long n = 0;
        auto keep = [&](int pc) { std::lock_guard<std::mutex> l(mu); if (pc >= bc) return; for (int i = 0; i < N; i++) w[i] = remap(o[i], ph); int k = cost(w); if (k < bc) bc = k, best = w; };
        while (now() < secs) {
            for (int i = 0; i < N; i++) p[i] = height0[i] + nd(g) * (round % 4) - (round / 4 % 3) * .02f * i; int pc = sched(p, o, ph, 1 << 19); if (pc < 1 << 20) keep(pc);
            for (int fail = 0; fail < 6000; n++) {
                q = p; int k = 1 + g() % 4; while (k--) q[g() % N] += nd(g) * 8; int qc = sched(q, o, ph, pc);
                if (qc < pc) fail = 0; else fail++;
                if (qc <= pc) { p = q; pc = qc; if (pc < 1 << 20) keep(pc); }
                if (!(n & 63) && now() > secs) break;
            }
            round++;
        }
        std::lock_guard<std::mutex> l(mu); iters += n;
    });
    for (auto &t : th) t.join();
    fprintf(stderr, "%s: %d instructions (%d vector), critical path %d; %d cycles before, %d after (%ld tries)\n", v[1], N, nv, crit, start, bc, iters);
    f = fopen(v[2], "wb"); for (int i = 0; i < total; i++) { u32 w = i < N ? best[i] : 0; u8 b[4] = { u8(w >> 24), u8(w >> 16), u8(w >> 8), u8(w) }; fwrite(b, 1, 4, f); } fclose(f);
}
