/* SPDX-License-Identifier: Apache-2.0 */
/* Host-only CPU stand-in. Firmware uses the upstream CMSIS header. */
#ifndef TEST_HOST_ARMCM0_H
#define TEST_HOST_ARMCM0_H
#include <assert.h>
static inline void NVIC_SystemReset(void) { assert(!"unexpected CPU reset"); }
static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}
#endif
