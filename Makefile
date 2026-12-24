BSP     := BSP/NUC100BSP/Library
DEVICE  := $(BSP)/Device/Nuvoton/NUC100Series
BUILD   := build

# Select an example by name (make EXAMPLE=BasicMacros), or pass SOURCE=path/to/file.c.
EXAMPLE    ?= LedBlinking
SOURCE     ?= examples/$(EXAMPLE).c
# Add helper/driver files with EXTRA_SRCS="rtos.c $(BSP)/StdDriver/src/gpio.c".
EXTRA_SRCS ?=
OPT        ?= -O0
SWD_SPEED  ?= 1000

SRCS    := $(SOURCE) $(EXTRA_SRCS)
PROGRAM := $(basename $(notdir $(SOURCE)))

# Map every .c path to a flat object path inside $(BUILD)/
OBJS := $(addprefix $(BUILD)/, $(notdir $(SRCS:.c=.o)))
DEPS := $(OBJS:.o=.d) $(BUILD)/system.d $(BUILD)/startup_support.d
VPATH := $(sort $(dir $(SRCS)))

ELF := $(BUILD)/$(PROGRAM).elf
BIN := $(BUILD)/$(PROGRAM).bin
HEX := $(BUILD)/$(PROGRAM).hex
LST := $(BUILD)/$(PROGRAM).lst

CC      := /usr/bin/clang
LD      := arm-none-eabi-ld
OBJCOPY := arm-none-eabi-objcopy
OBJDUMP := arm-none-eabi-objdump
SIZE    := arm-none-eabi-size
OPENOCD := openocd
NPROC   := $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)

TARGET_FLAGS  := --target=arm-none-eabi -mcpu=cortex-m0 -mthumb
COMMON_FLAGS  := $(TARGET_FLAGS) -ffreestanding -ffunction-sections -fdata-sections -g
INCLUDE_FLAGS := \
	-I. \
	-Iinclude \
	-I$(DEVICE)/Include \
	-I$(BSP)/CMSIS/Include \
	-I$(BSP)/StdDriver/inc

# -MMD -MP automatically generates .d dependency files for all included .h headers
CFLAGS  := $(COMMON_FLAGS) -std=c11 $(OPT) -Wall -Wextra -MMD -MP $(INCLUDE_FLAGS)

# Pull in libgcc so 32-bit/64-bit integer division and shifts work on Cortex-M0
LIBGCC  := $(shell arm-none-eabi-gcc -mcpu=cortex-m0 -mthumb -print-libgcc-file-name)
LDFLAGS := --gc-sections -z noexecstack -T $(BUILD)/NUC100.ld -Map=$(BUILD)/$(PROGRAM).map
OPENOCD_FLAGS := -f interface/nulink.cfg -f target/numicro.cfg -c "adapter speed $(SWD_SPEED)"

ALL_EXAMPLE_SRCS := $(sort $(wildcard examples/*.c))
ALL_C_SRCS       := $(ALL_EXAMPLE_SRCS) $(sort $(wildcard drivers/*.c rtos/*.c startup/*.c)) $(DEVICE)/Source/system_NUC100Series.c

.PHONY: all flash reset debug-server disasm size all-examples compile_commands clean help

all: $(ELF) $(BIN) $(HEX) size

$(BUILD):
	mkdir -p $@

$(BUILD)/NUC100.ld: $(DEVICE)/Source/GCC/gcc_arm.ld | $(BUILD)
	sed '/^GROUP(libgcc.a libc.a libm.a libnosys.a)/d' $< > $@

# Pattern rule: compiles $(SOURCE) and anything in $(EXTRA_SRCS)
$(BUILD)/%.o: %.c | $(BUILD)
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/system.o: $(DEVICE)/Source/system_NUC100Series.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/startup_support.o: startup/startup_support.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/startup.o: $(DEVICE)/Source/GCC/startup_NUC100Series.S | $(BUILD)
	$(CC) $(COMMON_FLAGS) -D__STARTUP_CLEAR_BSS -D__START=main -c $< -o $@

$(ELF): $(OBJS) $(BUILD)/system.o $(BUILD)/startup_support.o $(BUILD)/startup.o $(BUILD)/NUC100.ld
	$(LD) $(LDFLAGS) $(BUILD)/startup.o $(BUILD)/system.o $(BUILD)/startup_support.o $(OBJS) "$(LIBGCC)" -o $@

# Strip SRAM sections (.bss, .heap, .stack) so objcopy does not pad the 512 MB gap to 0x20000000
$(BIN): $(ELF)
	$(OBJCOPY) -O binary -R .bss -R .heap -R .stack -R .stack_dummy $< $@

# Generate .hex as well (useful if flashing via NuMicro ICP Tool in Windows VM on Z:)
$(HEX): $(ELF)
	$(OBJCOPY) -O ihex -R .bss -R .heap -R .stack -R .stack_dummy $< $@

$(LST): $(ELF)
	$(OBJDUMP) -d -S $< > $@

disasm: $(LST)
	@echo "Generated $(LST)"

size: $(ELF)
	$(SIZE) --format=berkeley $<

flash: $(BIN) size
	$(OPENOCD) $(OPENOCD_FLAGS) \
		-c "init" \
		-c "reset halt" \
		-c "flash write_image erase $(BIN) 0x00000000 bin" \
		-c "reset halt" \
		-c "verify_image $(BIN) 0x00000000 bin" \
		-c "reset run" \
		-c "shutdown"

reset:
	$(OPENOCD) $(OPENOCD_FLAGS) -c "init" -c "reset run" -c "shutdown"

debug-server:
	$(OPENOCD) $(OPENOCD_FLAGS)

# Build shared runtime once, then build every example in parallel
all-examples: $(BUILD)/system.o $(BUILD)/startup_support.o $(BUILD)/startup.o $(BUILD)/NUC100.ld
	@printf '%s\n' $(ALL_EXAMPLE_SRCS) | xargs -P $(NPROC) -I {} $(MAKE) --no-print-directory OPT="$(OPT)" SOURCE={} all

compile_commands: compile_commands.json

CDB_CFLAGS := $(filter-out -MMD -MP,$(CFLAGS))

compile_commands.json: Makefile | $(BUILD)
	@rm -rf $(BUILD)/cdb && mkdir -p $(BUILD)/cdb
	@i=0; for src in $(ALL_C_SRCS); do \
		i=$$((i + 1)); \
		$(CC) $(CDB_CFLAGS) -fsyntax-only -MJ $(BUILD)/cdb/$$i.json $$src; \
	done
	@python3 -c 'import glob, json; entries = []; [entries.extend(json.loads("[" + open(p).read().rstrip().rstrip(",") + "]")) for p in sorted(glob.glob("$(BUILD)/cdb/*.json"))]; open("compile_commands.json", "w").write(json.dumps(entries, indent=2) + "\n")'
	@echo "Generated compile_commands.json ($$(wc -l < compile_commands.json) lines)"

help:
	@echo "Targets:"
	@echo "  all              Build .elf, .bin, .hex and print size (default)"
	@echo "  flash            Build and flash via OpenOCD Nu-Link (SWD_SPEED=$(SWD_SPEED) kHz)"
	@echo "  reset            Reset and run target MCU via OpenOCD"
	@echo "  debug-server     Start OpenOCD GDB server on :3333"
	@echo "  disasm           Generate interleaved assembly listing ($(LST))"
	@echo "  all-examples     Build all examples/*.c in parallel ($(NPROC) jobs)"
	@echo "  compile_commands Generate compile_commands.json for IDE/clangd"
	@echo "  clean            Remove $(BUILD)/"
	@echo "Options: EXAMPLE=$(EXAMPLE) | SOURCE=$(SOURCE) | OPT=$(OPT) | SWD_SPEED=$(SWD_SPEED)"

clean:
	rm -rf $(BUILD)

-include $(DEPS)