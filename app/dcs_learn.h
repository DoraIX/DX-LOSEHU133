/* SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_DCS_LEARN_H
#define APP_DCS_LEARN_H
#include <stdbool.h>
#include <stdint.h>

#define DCS_LEARN_HISTORY 32u
#define DCS_LEARN_WINDOW_10MS 500u
#define DCS_LEARN_LOCK_AGE_10MS 1000u
typedef struct {
    uint32_t history[DCS_LEARN_HISTORY];
    uint32_t frequency, bestKey, lockedKey;
    uint16_t bestAge10ms, window10ms;
    uint8_t used, next, hits, runnerHits, vfo;
    bool active, locked;
} DCS_Learn_t;
extern DCS_Learn_t gDcsLearn;
/* Low 24 bits are the word; bit 24 selects 24 rather than 23 bits. */
uint32_t DCS_LearnKey(uint32_t code);
void DCS_LearnClear(DCS_Learn_t *learn);
void DCS_LearnReset(DCS_Learn_t *learn, uint32_t frequency, uint8_t vfo);
void DCS_LearnTick(DCS_Learn_t *learn);
bool DCS_LearnObserve(DCS_Learn_t *learn, uint16_t reg69, uint16_t reg6a);
bool DCS_LearnCanLock(const DCS_Learn_t *learn);
bool DCS_LearnLock(DCS_Learn_t *learn);
#endif
