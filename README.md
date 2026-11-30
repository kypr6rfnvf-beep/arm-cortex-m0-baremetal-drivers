# arm-cortex-m0-baremetal-drivers

Bare-metal C firmware, custom linker scripts, register-level peripheral drivers (GPIO, UART, Timers, PDMA), and a preemptive PendSV/SysTick RTOS kernel built from scratch for the **Nuvoton NuMaker-NUC140VE3CN (ARM Cortex-M0)**.

## Hardware & Toolchain
* **Target MCU:** Nuvoton NUC140VE3CN (ARM Cortex-M0 @ up to 50 MHz, 128 KB Flash, 16 KB SRAM)
* **Compiler & Linker:** `clang` (`--target=arm-none-eabi -mcpu=cortex-m0`) & `arm-none-eabi-ld`
* **Binary Utilities:** `arm-none-eabi-objcopy`
* **Debugger / Flasher:** OpenOCD + Nu-Link (`interface/nulink.cfg`, `target/numicro.cfg`)
* **Build System:** GNU Make

## Startup & Memory Initialization
* `BSP/NUC100BSP/Library/Device/Nuvoton/NUC100Series/Source/GCC/startup_NUC100Series.S` defines the interrupt vector table, `Reset_Handler`, `.data` relocation from Flash to SRAM, and `.bss` zero-initialization[cite: 9].
* `startup/startup_support.c` provides a weak `ProcessHardFault` hook for fault debugging and trap handling[cite: 9].
* `include/bit_ops.h` provides atomic-style bit-masking macros (`SET_BIT`, `CLEAR_BIT`, `TOGGLE_BIT`, `READ_BIT`) for direct MMIO register manipulation.

## Repository Structure
```text
├── BSP/NUC100BSP/     # Vendor CMSIS & NUC100Series device register headers
├── startup/           # Fault hooks (startup_support.c) & custom startup extensions
├── include/           # Bit-manipulation macros (bit_ops.h) & driver headers
├── drivers/           # Register-level GPIO, Clock (CLK), UART, Timer, & PDMA drivers
├── rtos/              # Preemptive SysTick & PendSV context-switching kernel
├── examples/          # Verification tests & standalone hardware demos (LedBlinking, BasicMacros)
└── Makefile           # Out-of-tree build rules (.elf, .bin, .hex)
```

## Build and Flash

Run the following commands from the repository root. The build requires GNU Make,
Clang with the `arm-none-eabi` target, the `arm-none-eabi` binutils/GCC toolchain,
and OpenOCD for flashing.

Build the default `LedBlinking` example:

```sh
make
```

This creates `build/LedBlinking.elf`, `.bin`, and `.hex`, then prints the firmware
size. To build a different example, select it by name:

```sh
make EXAMPLE=BasicMacros
```

The output files are then named `build/BasicMacros.elf`, `.bin`, and `.hex`.
You can also select a source file directly with `make SOURCE=path/to/file.c`.

To clean generated build artifacts:

```sh
make clean
```

Connect the Nu-Link debugger and flash the default example with:

```sh
make flash
```

To build and flash another example:

```sh
make flash EXAMPLE=BasicMacros
```

The `flash` target builds the selected firmware if needed, writes it to address
`0x00000000`, verifies it, and resets the MCU using OpenOCD's Nu-Link configuration.
