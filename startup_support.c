#include <stdint.h>

__attribute__((weak, noreturn))
void ProcessHardFault(uint32_t exceptionReturn, uint32_t mainStack, uint32_t processStack)
{
    (void)exceptionReturn;
    (void)mainStack;
    (void)processStack;

    for (;;) {
    }
}
