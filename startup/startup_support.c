#include <stdint.h>

/* Called by the vendor startup's HardFault_Handler. */
__attribute__((weak, noreturn))
void ProcessHardFault(uint32_t exceptionReturn, uint32_t mainStack, uint32_t processStack)
{
    (void)exceptionReturn;
    (void)mainStack;
    (void)processStack;

    for (;;) {
    }
}
