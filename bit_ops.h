#ifndef BIT_OPS_H
#define BIT_OPS_H

#include <stdint.h>
#define BIT_SET(REG,POS) ((REG) |= (1UL << (POS)))
#define BIT_CLEAR(REG,POS) ((REG) &= ~(1UL << (POS)))
#define BIT_TOGGLE(REG,POS) ((REG) ^= (1UL << (POS)))
#define BIT_CHECK(REG,POS) (((REG) >> (POS)) & 1UL)

#endif