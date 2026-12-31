// What the patched ares (ares.patch) writes down while it runs. The page reads all of it straight from memory.
// Addresses are physical ones in RDRAM.
struct Live {
  enum : u32 { Words = 0x800000 / 4, Events = 1 << 17 };
  enum Kind : u32 { CodeMiss, DataMiss, DataMissDirty, CodeDrop, DataDrop, DataWrite };  //Dirty: what was there had to be written back first; Drop, Write: by the program (CACHE)
  struct Event { u32 now, was, pc, what; };       //was: ~0 if the place was empty; what: kind | place << 3 | time << 12, in steps of 4 processor cycles since live_run() began
  static u32 runs[Words], cycles[Words];           //by instruction, since the page cleared them
  static u32 codeMiss[Words], dataMiss[Words];     //by instruction
  static u32 codeHits[512], dataHits[512];         //by place in the cache
  static Event event[Events]; static u32 events, stop;
  static u32 total[16];                            //see live.cpp
  static u32 pads[4];
  static s64 begun, spent;                         //in half cycles
  static auto time() -> u32;
  static auto add(Kind kind, u32 place, u32 now, u32 was) -> void;
  // calls of some functions: when, for how long, which, what they were asked for and gave back
  struct Call { u32 at, took, which, asked, got; }; static Call call[1024], open[8]; static u32 calls, opened;
  static u8 mark[Words];                           //1 to 3: such a function begins here; 128: one comes back to here
  static u32 back[8][2];
  static auto marked(u32 at) -> void;
};
