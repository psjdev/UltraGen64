// What the Nintendo 64 needs of the rest of ares, in one piece
#include <ares/ares.hpp>
#include <ares/debug/debug.cpp>
#include <nall/gdb/server.cpp>
#include <ares/node/node.cpp>
#include <ares/memory/fixed-allocator.cpp>
namespace ares { Platform* platform = nullptr; atomic<bool> _runAhead = false;
const string Name="ares", Version="", Copyright="", License="ISC", LicenseURI="", Website="", WebsiteURI=""; const u32 SerializerSignature = 0x31545342; }
#include <nall/memory.cpp>
#include <nall/instruction-set.cpp>
#include <nall/tcptext/tcp-socket.cpp>
#include <nall/tcptext/tcptext-server.cpp>
#include <component/arcade/dip-switches.cpp>
extern "C" void sljit_free_compiler(struct sljit_compiler*) {}  //there is no recompiler here
