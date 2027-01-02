export N64_INST ?= /opt/rdk
BUILD_DIR = build
N64_INST ?= /opt/rdk
include $(N64_INST)/include/n64.mk
N64_CFLAGS += -O2 -Wno-error -Wno-unused-function -Wno-missing-braces
# the functions of every frame lie together, so that they don't push each other out of the instruction cache
N64_LDFLAGS := $(subst -Tn64.ld,-T$(BUILD_DIR)/gen.ld,$(N64_LDFLAGS))
$(shell tools/order.sh $(BUILD_DIR)/gen.ld $(N64_LIBDIR)/n64.ld)
CORE = src/m68k.c src/pages.c src/jit.c src/jit_entry.S src/cold.S src/crash_entry.S src/irq.S src/memset.S
# the version that the screen after a crash shows (src/crash.c): RELEASE=v0.2.5 names one that has no tag yet (tools/release.py)
$(shell V='$(RELEASE)'; [ "$$V" ] || V=$$(git describe --tags --always --dirty 2>/dev/null || echo unknown); printf '#define VERSION "%.24s"\n' "$$V" > $(BUILD_DIR)/version.new; cmp -s $(BUILD_DIR)/version.new $(BUILD_DIR)/version.h && rm $(BUILD_DIR)/version.new || mv $(BUILD_DIR)/version.new $(BUILD_DIR)/version.h)
$(BUILD_DIR)/src/crash.o: N64_CFLAGS += -I$(BUILD_DIR) -Os -G0 -fno-merge-constants -fno-function-sections -fno-data-sections

$(BUILD_DIR)/src/report.o $(BUILD_DIR)/src/replay.o: N64_CFLAGS += -I$(BUILD_DIR)

all: ultragen64.z64
tests: t_jit.z64 t_jit1.z64 t_jit2.z64 t_jit3.z64 t_jit4.z64

$(BUILD_DIR)/t_jit.elf: $(BUILD_DIR)/tests/t_jit.o $(CORE:src/%.c=$(BUILD_DIR)/src/%.o)
$(BUILD_DIR)/t_jit.elf: $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(CORE)))
RCP = $(BUILD_DIR)/src/rcp.o $(BUILD_DIR)/src/rsp_fm.o $(BUILD_DIR)/src/draw.o $(BUILD_DIR)/src/rsp_vdp.o $(BUILD_DIR)/src/rsp_plan.o $(BUILD_DIR)/src/rsp_colors.o $(BUILD_DIR)/src/rsp_cols.o $(BUILD_DIR)/src/rsp_sprites.o $(BUILD_DIR)/src/rsp_gather.o
KEEP = 5 6 7 8 9 10 11 12 13 14 15 24 25
$(BUILD_DIR)/src/fast.o: N64_CFLAGS += $(patsubst %,'-fcall-saved-$$%',$(KEEP)) $(patsubst %,'-ffixed-$$%',13 14 15 16 17 18 19 20 21 22 23 24 25) -fno-shrink-wrap-separate -fno-optimize-sibling-calls
MACHINE = src/ports.S src/fast.c src/bulk.c src/lines.c src/z80.c src/z80jit.c src/z80_entry.S src/vdp.c src/mid.c src/md.c src/wait.c src/cart.c src/copies.c src/svp.c src/svpjit.c src/sound.c src/fmref.c src/render_ref.c $(CORE)
$(BUILD_DIR)/t_md.elf: $(BUILD_DIR)/tests/t_md.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(MACHINE))) $(RCP)
$(BUILD_DIR)/t_mdp.elf: $(BUILD_DIR)/tests/t_mdp.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(MACHINE))) $(RCP)
$(BUILD_DIR)/t_mdl.elf: $(BUILD_DIR)/tests/t_mdl.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(MACHINE))) $(RCP)
# crash.o, copies.o, svp.o, svpjit.o and replay.o come behind the libraries: before them, what they need from them would change the order of their functions,
# and their variables would push the others to new places in the data cache
CRASH = $(BUILD_DIR)/crash.made
$(CRASH): $(BUILD_DIR)/src/crash.o $(BUILD_DIR)/src/copies.o $(BUILD_DIR)/src/svp.o $(BUILD_DIR)/src/svpjit.o $(BUILD_DIR)/src/replay.o ; touch $@
ultragen64.z64 report.z64 genprof.z64 crashtest.z64 debug.z64: N64_LDFLAGS += $(BUILD_DIR)/src/crash.o $(BUILD_DIR)/src/copies.o $(BUILD_DIR)/src/svp.o $(BUILD_DIR)/src/svpjit.o $(BUILD_DIR)/src/replay.o $(patsubst %,--wrap joypad_%,poll is_connected get_buttons_held get_inputs) --wrap __onCriticalException --wrap __onSyscallException
$(BUILD_DIR)/ultragen64.elf: $(BUILD_DIR)/src/main.o  $(patsubst %,$(BUILD_DIR)/%.o,$(filter-out src/fmref src/render_ref src/copies src/svp src/svpjit,$(basename $(MACHINE)))) $(RCP) $(CRASH)
$(BUILD_DIR)/genprof.elf: $(BUILD_DIR)/src/prof.o  $(patsubst %,$(BUILD_DIR)/%.o,$(filter-out src/fmref src/render_ref src/copies src/svp src/svpjit,$(basename $(MACHINE)))) $(RCP) $(CRASH)
$(BUILD_DIR)/report.elf: $(BUILD_DIR)/src/report.o  $(patsubst %,$(BUILD_DIR)/%.o,$(filter-out src/fmref src/render_ref src/copies src/svp src/svpjit,$(basename $(MACHINE)))) $(RCP) $(CRASH)
$(BUILD_DIR)/crashtest.elf: $(BUILD_DIR)/src/crashtest.o  $(patsubst %,$(BUILD_DIR)/%.o,$(filter-out src/fmref src/render_ref src/copies src/svp src/svpjit,$(basename $(MACHINE)))) $(RCP) $(CRASH)
# with meters on the screen, see src/debug.c: some files are built again for it, and it stands around some functions of the others
DEBUGGED = main lines z80jit jit jit_entry
WRAPPED = z80_sync bus_irq_ack jit_pack rcp_picture snd_frame_end rcp_init dp_done
$(BUILD_DIR)/debug/src/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS) -DDEBUG $(if $(filter-out main,$*),-DSPIKE) -o $@ $<
$(BUILD_DIR)/debug/src/%.o: src/%.S
	@mkdir -p $(dir $@)
	$(CC) -c $(ASFLAGS) -Wa,--defsym,DEBUG=1 -o $@ $<
$(BUILD_DIR)/debug.elf: $(patsubst %,$(BUILD_DIR)/%.o,$(foreach f,src/main $(filter-out src/fmref src/render_ref src/copies src/svp src/svpjit,$(basename $(MACHINE))),$(if $(filter $(DEBUGGED),$(notdir $f)),debug/)$f)) $(RCP) $(BUILD_DIR)/src/debug.o $(CRASH)
$(BUILD_DIR)/debug.elf: LDFLAGS += $(patsubst %,--wrap=%,$(WRAPPED))
debug.z64: N64_ROM_TITLE = "UltraGen64 debug"
debug.z64: N64_ROM_SAVETYPE = sram256k
report.z64: N64_ROM_TITLE = "UltraGen64 report"
crashtest.z64: N64_ROM_TITLE = "UltraGen64 crash test"
genprof.z64: N64_ROM_TITLE = "UltraGen64"
ultragen64.z64: N64_ROM_TITLE = "UltraGen64"
ultragen64.z64: N64_ROM_SAVETYPE = sram256k
$(BUILD_DIR)/t_draw.elf: $(BUILD_DIR)/tests/t_draw.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(MACHINE))) $(RCP)
t_draw.z64: N64_ROM_TITLE = "Draw test"
$(BUILD_DIR)/t_rspfm.elf: $(BUILD_DIR)/tests/t_rspfm.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(MACHINE))) $(RCP)
t_rspfm.z64: N64_ROM_TITLE = "FM test"
$(BUILD_DIR)/t_ports.elf: $(BUILD_DIR)/tests/t_ports.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(MACHINE))) $(RCP)
t_ports.z64: N64_ROM_TITLE = "Sound ports"
$(BUILD_DIR)/t_zjit.elf $(BUILD_DIR)/t_zwait.elf: $(BUILD_DIR)/%.elf: $(BUILD_DIR)/tests/%.o $(BUILD_DIR)/src/z80.o $(BUILD_DIR)/src/z80jit.o $(BUILD_DIR)/src/z80_entry.o
t_zjit.z64: N64_ROM_TITLE = "Z80 JIT"
$(BUILD_DIR)/t_tr.elf: $(BUILD_DIR)/tests/t_tr.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(MACHINE))) $(RCP)
t_md.z64 t_mdl.z64 t_mdp.z64: N64_ROM_TITLE = "MD test"
t_jit%.z64: N64_ROM_TITLE = "JIT test"

clean:
	rm -rf $(BUILD_DIR) *.z64
-include $(shell find $(BUILD_DIR) -name '*.d' 2>/dev/null)
.PHONY: all tests clean
$(BUILD_DIR)/t_jit1.elf $(BUILD_DIR)/t_jit2.elf $(BUILD_DIR)/t_jit3.elf $(BUILD_DIR)/t_jit4.elf: $(BUILD_DIR)/%.elf: $(BUILD_DIR)/tests/%.o $(patsubst %,$(BUILD_DIR)/%.o,$(basename $(CORE)))
$(BUILD_DIR)/t_zjit_1.elf $(BUILD_DIR)/t_zjit_2.elf $(BUILD_DIR)/t_zjit_3.elf: $(BUILD_DIR)/%.elf: $(BUILD_DIR)/tests/%.o $(BUILD_DIR)/src/z80.o $(BUILD_DIR)/src/z80jit.o $(BUILD_DIR)/src/z80_entry.o
