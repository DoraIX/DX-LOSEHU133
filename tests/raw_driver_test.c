/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include "driver/bk4819.h"

static unsigned writes;
static struct { BK4819_REGISTER_t reg; uint16_t value; } trace[5];
void BK4819_WriteRegister(BK4819_REGISTER_t reg, uint16_t value)
{
    assert(writes < 5);
    trace[writes].reg = reg;
    trace[writes++].value = value;
}
static void check(uint32_t word, bool wide)
{
    writes = 0;
    assert(BK4819_SetCDCSSRawWord(word, wide));
    assert(writes == 5);
    assert(trace[0].reg == BK4819_REG_51 && !trace[0].value);
    assert(trace[1].reg == BK4819_REG_07 && trace[1].value == 2775);
    assert(trace[2].reg == BK4819_REG_08 && trace[2].value == (word & 0xfff));
    assert(trace[3].reg == BK4819_REG_08 && trace[3].value == (0x8000 | (word >> 12)));
    assert(trace[4].reg == BK4819_REG_51 && trace[4].value == (wide ? 0x8833 : 0x8033));
}
int main(void)
{
    check(0xf4a2c6, true);
    check(0x1637a5, true);
    check(0x123456, false);
    writes = 0;
    assert(!BK4819_SetCDCSSRawWord(0, false));
    assert(!BK4819_SetCDCSSRawWord(0xffffff, true));
    assert(!BK4819_SetCDCSSRawWord(0x7fffff, false));
    assert(!BK4819_SetCDCSSRawWord(0xf4a2c6, false));
    assert(!BK4819_SetCDCSSRawWord(0x1000000, true));
    assert(!writes);
    puts("PASS: exact RAW disable/load/enable sequence, explicit 23/24 bits and invalid-input no-write.");
}
