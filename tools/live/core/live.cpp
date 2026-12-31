// ares' Nintendo 64 without its window: a cartridge goes in, a slice of time runs, and the page looks at what is in memory
// afterwards. Everything that notes what happens is in live.hpp, and in ares itself (ares.patch).
#include <n64/n64.hpp>
#include <emscripten.h>
#define API extern "C" EMSCRIPTEN_KEEPALIVE

namespace ares::Nintendo64 {
u32 Live::runs[Words], Live::cycles[Words], Live::codeMiss[Words], Live::dataMiss[Words], Live::codeHits[512], Live::dataHits[512];
Live::Event Live::event[Events]; u32 Live::events, Live::stop, Live::total[16], Live::pads[4], Live::calls, Live::opened, Live::back[8][2]; Live::Call Live::call[1024], Live::open[8]; u8 Live::mark[Words]; s64 Live::begun, Live::spent;
auto Live::time() -> u32 { return (spent + cpu.clock - begun) >> 3; }
auto Live::add(Kind kind, u32 place, u32 now, u32 was) -> void {
  event[events++ & Events - 1] = {now, was, u32(cpu.ipu.pc) & 0x7fffff, kind | place << 3 | std::min(time(), 0xfffffu) << 12};
}
auto Live::marked(u32 at) -> void {
  auto& r = cpu.ipu.r;
  if(mark[at] & 128) for(u32 i = opened; i--;) if(back[i][0] == at && back[i][1] == r[29].u32) {
    auto& c = call[calls++ & 1023]; c = open[i]; c.took = u32((spent + cpu.clock) >> 1) - c.took; c.got = r[2].u32; opened = i; break;
  }
  if(u32 which = mark[at] & 127; which && opened < 8) {
    open[opened] = {time(), u32((spent + cpu.clock) >> 1), which, r[4].u32, 0}; u32 to = r[31].u32 >> 2 & Words - 1; mark[to] |= 128; back[opened][0] = to; back[opened++][1] = r[29].u32;
  }
}
}
using namespace ares; using namespace ares::Nintendo64;

static std::shared_ptr<vfs::directory> systemPak, cartPak, nonePak;
struct Host : ares::Platform {
  auto pak(Node::Object n) -> std::shared_ptr<vfs::directory> override {
    if(n->name() == "Nintendo 64") return systemPak;
    if(n->name().find("Cartridge")) return cartPak;
    return nonePak;
  }
} host;
static Node::System root;
static float sound[2 * 8192]; static u32 sounds; static u32 picture[640 * 576]; static u8 text[1 << 16]; static u32 texts;
auto liveSound(double l, double r) -> void { if(sounds < 8192) sound[sounds * 2] = l, sound[sounds++ * 2 + 1] = r; }
auto liveText(char c) -> void { if(texts < sizeof text) text[texts++] = c; }

API u8* live_alloc(u32 size) { return (u8*)malloc(size); }
// The boot ROM isn't here: this does its work, loads the cartridge's own loader and starts it.
API int live_load(const u8* rom, u32 size, int pal) {
  ares::platform = &host;
  if(root) { cartridgeSlot.port->disconnect(); root->unload(); root.reset(); }
  systemPak = std::make_shared<vfs::directory>(); nonePak = std::make_shared<vfs::directory>(); cartPak = std::make_shared<vfs::directory>();
  cartPak->append("program.rom", std::span<const u8>{rom, size}); cartPak->append("save.ram", 32_KiB);
  cartPak->setAttribute("title", "game"); cartPak->setAttribute("region", pal ? "PAL" : "NTSC"); cartPak->setAttribute("cic", pal ? "CIC-NUS-7101" : "CIC-NUS-6102");
  option("Deterministic Entropy", "true");
  if(!ares::Nintendo64::load(root, pal ? "[Nintendo] Nintendo 64 (PAL)" : "[Nintendo] Nintendo 64 (NTSC)")) return 0;
  cartridgeSlot.port->allocate(); cartridgeSlot.port->connect(); controllerPort1.port->allocate("Gamepad"); controllerPort2.port->allocate("Gamepad");
  root->power(false);
  memcpy(rsp.dmem.data + 0x40, rom + 0x40, 0xfc0);
  pif.state = PIF::WaitTerminateBoot; pif.io.romLockout = 1; pif.intram.bootTimeout = 6 * 187500000; pif.joyInit();
  cpu.setControlRegister(12, 0x34000000); cpu.setControlRegister(16, 0x7006e463);
  auto& r = cpu.ipu.r; r[11].u64 = 0xffff'ffff'a400'0040ull; r[29].u64 = 0xffff'ffff'a400'1ff0ull; r[31].u64 = 0xffff'ffff'a400'1550ull;
  r[19].u64 = 0; r[20].u64 = pal ? 0 : 1; r[21].u64 = 0; r[22].u64 = 0x3f; r[23].u64 = 0;
  cpu.pipeline.setPc(0xffff'ffff'a400'0040ull);
  Live::spent = Live::opened = 0; memset(Live::mark, 0, sizeof Live::mark); return 1;
}
// Runs for `cycles` (0: no limit) or until the picture is over; stops after `misses` cache misses (0: never). 1: a picture is over.
API int live_run(u32 cycles, u32 misses) {
  sounds = texts = 0; Live::events = Live::calls = 0; Live::begun = Live::spent; Live::stop = misses;
  return cpu.live(cycles);
}
// Ranges are pairs of word numbers: from, up to. Clears what was counted there, and what isn't counted by address.
API void live_clear(const u32* ranges, u32 n) {
  for(u32 i = 0; i < n; i++) { u32 at = ranges[i * 2], size = (ranges[i * 2 + 1] - at) * 4; for(u32* p : {Live::runs, Live::cycles, Live::codeMiss, Live::dataMiss}) memset(p + at, 0, size); }
  memset(Live::codeHits, 0, sizeof Live::codeHits); memset(Live::dataHits, 0, sizeof Live::dataHits); memset(Live::total, 0, sizeof Live::total);
}
// for each range: cycles, instructions run, misses of the code cache, of the data cache, words that ran at all
API void live_sums(const u32* ranges, u32 n, u32* to) {
  for(u32 i = 0; i < n; i++, to += 5) {
    u32 c = 0, r = 0, m = 0, d = 0, t = 0, end = ranges[i * 2 + 1];
    for(u32 k = ranges[i * 2]; k < end; k++) c += Live::cycles[k], r += Live::runs[k], m += Live::codeMiss[k], d += Live::dataMiss[k], t += Live::runs[k] != 0;
    to[0] = c, to[1] = r, to[2] = m, to[3] = d, to[4] = t;
  }
}
API void live_cycles(const u32* ranges, u32 n, u32* to) {
  for(u32 i = 0; i < n; i++) { u32 c = 0, end = ranges[i * 2 + 1]; for(u32 k = ranges[i * 2]; k < end; k++) c += Live::cycles[k]; to[i] = c; }
}
API void live_pad(int port, u32 buttons) { Live::pads[port & 3] = buttons; }
API void live_mark(u32 pc, int which) { Live::mark[pc >> 2 & Live::Words - 1] = which; }
// where the page finds things
API u32 live_at(int what) {
  static u32 tags[2][512]; static u32 regs[80];
  switch(what) {
  case 0: return (u32)rdram.ram.data;       //words of the host's byte order
  case 1: return (u32)Live::runs; case 2: return (u32)Live::cycles; case 3: return (u32)Live::codeMiss; case 4: return (u32)Live::dataMiss;
  case 5: return (u32)Live::codeHits; case 6: return (u32)Live::dataHits; case 7: return (u32)Live::event; case 8: return Live::events;
  case 9: return (u32)Live::total;
  case 10: for(u32 i = 0; i < 512; i++) { auto& l = cpu.icache.lines[i]; tags[0][i] = l.valid() ? (l.tagKey & ~0xfff | l.index) : ~0u; } return (u32)tags[0];
  case 11: for(u32 i = 0; i < 512; i++) { auto& l = cpu.dcache.lines[i]; tags[1][i] = l.valid() ? (l.tagKey & ~0xfff | l.index | (l.dirty ? 1 : 0)) : ~0u; } return (u32)tags[1];
  case 12: return (u32)sound; case 13: return sounds; case 14: return (u32)text; case 15: return texts;
  case 16: for(u32 i = 0; i < 32; i++) regs[i] = cpu.ipu.r[i].u32; regs[32] = cpu.ipu.pc; return (u32)regs;
  case 17: return (u32)Live::call; case 18: return Live::calls; case 19: return ai.dac.frequency;
  case 21: return u32((Live::spent + cpu.clock) >> 1);         //the time in processor cycles
  case 20: return u32(cpu.ipu.pc) & 0x7fffff;
  }
  return 0;
}
// memory as the processor sees it: what the data cache holds counts
API u32 live_peek(u32 a) { return cpu.readDebug<Word>(s32(a | 0x80000000)); }
API void live_copy(u32 a, u32* to, u32 words) { for(u32 i = 0; i < words; i++) to[i] = cpu.readDebug<Word>(s32((a + i * 4) | 0x80000000)); }
// what the TV shows, without its filters; width | height << 16
API u32 live_picture() {
  auto& v = vi.io; u32 w = v.width, h = 240; if(!w || w > 640 || v.colorDepth < 2) return 0;
  for(u32 y = 0; y < h; y++) for(u32 x = 0; x < w; x++) {
    u32 a = v.dramAddress + (y * w + x) * (v.colorDepth == 3 ? 4 : 2), c;
    if(v.colorDepth == 3) { u32 d = rdram.ram.read<Word>(a, RBusDevice::VI_DMA); c = d >> 24 | (d >> 16 & 255) << 8 | (d >> 8 & 255) << 16; }
    else { u32 d = rdram.ram.read<Half>(a, RBusDevice::VI_DMA), r = d >> 11, g = d >> 6 & 31, b = d >> 1 & 31; c = (r << 3 | r >> 2) | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2) << 16; }
    picture[y * w + x] = c | 0xff000000;
  }
  return w | h << 16;
}
API u32 live_picture_at() { return (u32)picture; }
API const char* live_disassemble(u32 pc, u32 word) {
  static string s; cpu.disassembler.showColors = 0; cpu.disassembler.showValues = 0; s = cpu.disassembler.disassemble(pc, word); return s.data();
}
