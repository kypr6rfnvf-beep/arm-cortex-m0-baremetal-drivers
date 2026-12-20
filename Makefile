BSP     := BSP/NUC100BSP/Library
DEVICE  := $(BSP)/Device/Nuvoton/NUC100Series
BUILD   := build

# Select an example by name (make EXAMPLE=BasicMacros), or pass SOURCE=path/to/file.c.
EXAMPLE    ?= LedBlinking
SOURCE     ?= examples/$(EXAMPLE).c
# Add helper/driver files with EXTRA_SRCS="rtos.c $(BSP)/StdDriver/src/gpio.c".
EXTRA_SRCS ?=

SRCS    := $(SOURCE) $(EXTRA_SRCS)
PROGRAM := $(basename $(notdir $(SOURCE)))

# Map every .c path to a flat object path inside $(BUILD)/
OBJS := $(addprefix $(BUILD)/, $(notdir $(SRCS:.c=.o)))
DEPS := $(OBJS:.o=.d) $(BUILD)/system.d $(BUILD)/startup_support.d
VPATH := $(sort $(dir $(SRCS)))

ELF := $(BUILD)/$(PROGRAM).elf
BIN := $(BUILD)/$(PROGRAM).bin
HEX := $(BUILD)/$(PROGRAM).hex

CC      := /usr/bin/clang
LD      := arm-none-eabi-ld
OBJCOPY := arm-none-eabi-objcopy
SIZE    := arm-none-eabi-size
OPENOCD := openocd

TARGET_FLAGS  := --target=arm-none-eabi -mcpu=cortex-m0 -mthumb
COMMON_FLAGS  := $(TARGET_FLAGS) -ffreestanding -ffunction-sections -fdata-sections -g
INCLUDE_FLAGS := \
	-I. \
	-Iinclude \
	-I$(DEVICE)/Include \
	-I$(BSP)/CMSIS/Include \
	-I$(BSP)/StdDriver/inc

# -MMD -MP automatically generates .d dependency files for all included .h headers
CFLAGS  := $(COMMON_FLAGS) -std=c11 -O0 -Wall -Wextra -MMD -MP $(INCLUDE_FLAGS)

# Pull in libgcc so 32-bit/64-bit integer division and shifts work on Cortex-M0
LIBGCC  := $(shell arm-none-eabi-gcc -mcpu=cortex-m0 -mthumb -print-libgcc-file-name)
LDFLAGS := --gc-sections -T $(BUILD)/NUC100.ld -Map=$(BUILD)/$(PROGRAM).map

.PHONY: all flash size clean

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

size: $(ELF)
	$(SIZE) --format=berkeley $<

flash: $(BIN) size
	$(OPENOCD) -f interface/nulink.cfg -f target/numicro.cfg \
		-c "adapter speed 400" \
		-c "init" \
		-c "reset halt" \
		-c "flash write_image erase $(BIN) 0x00000000 bin" \
		-c "reset halt" \
		-c "verify_image $(BIN) 0x00000000 bin" \
		-c "reset run" \
		-c "shutdown"

clean:
	rm -rf $(BUILD)

-include $(DEPS)