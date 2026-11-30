# arm-cortex-m0-baremetal-drivers
Bare-metal C firmware, custom linker scripts, register-level drivers (GPIO, UART, Timers, DMA), and a preemptive PendSV/SysTick RTOS kernel built from scratch for the Nuvoton NUC140VE3CN (ARM Cortex-M0).

## Startup

`startup/startup_support.c` provides a weak `ProcessHardFault` hook. The Nuvoton device startup assembly (`BSP/NUC100BSP/Library/Device/Nuvoton/NUC100Series/Source/GCC/startup_NUC100Series.S`) provides the vector table, `Reset_Handler`, and `.data`/`.bss` initialization.
