/* SPDX-License-Identifier: Apache-2.0 */
/* Identical RF configuration to the hardware-tested LEARN1B driver. */
#include "driver/bk4819.h"
bool BK4819_SetCDCSSRawWord(uint32_t codeword, bool is24bit)
{
    const uint32_t mask = is24bit ? 0xffffffu : 0x7fffffu;
    if ((codeword & ~mask) || !codeword || codeword == mask)
        return false;
    BK4819_WriteRegister(BK4819_REG_51, BK4819_REG_51_DISABLE_CxCSS);
    BK4819_WriteRegister(BK4819_REG_07, BK4819_REG_07_MODE_CTC1 | 2775u);
    BK4819_WriteRegister(BK4819_REG_08, codeword & 0xfffu);
    BK4819_WriteRegister(BK4819_REG_08, 0x8000u | ((codeword >> 12) & 0xfffu));
    BK4819_WriteRegister(BK4819_REG_51,
        BK4819_REG_51_ENABLE_CxCSS | BK4819_REG_51_GPIO6_PIN2_NORMAL |
        BK4819_REG_51_TX_CDCSS_POSITIVE | BK4819_REG_51_MODE_CDCSS |
        (is24bit ? BK4819_REG_51_CDCSS_24_BIT : BK4819_REG_51_CDCSS_23_BIT) |
        BK4819_REG_51_AUTO_CDCSS_BW_ENABLE | BK4819_REG_51_AUTO_CTCSS_BW_ENABLE |
        (51u << BK4819_REG_51_SHIFT_CxCSS_TX_GAIN1));
    return true;
}
