/* SPDX-License-Identifier: Apache-2.0 */
/* LEARN1B's tested grouping/thresholds; no standard-code lookup or transforms. */
#include "app/dcs_learn.h"
DCS_Learn_t gDcsLearn;

uint32_t DCS_LearnKey(uint32_t code)
{
    const bool is24bit = (code & 0x1000000u) != 0;
    uint32_t word = code & 0xffffffu;
    const uint8_t width = is24bit ? 24u : 23u;
    const uint32_t mask = is24bit ? 0xffffffu : 0x7fffffu;
    if ((code & ~(mask | 0x1000000u)) || !word || word == mask)
        return 0;
    uint32_t best = word;
    for (uint8_t i = 1; i < width; ++i) {
        word = (word >> 1) | ((word & 1u) << (width - 1u));
        if (word < best)
            best = word;
    }
    return best | (is24bit ? 0x1000000u : 0u);
}

void DCS_LearnClear(DCS_Learn_t *learn) { *learn = (DCS_Learn_t){0}; }
void DCS_LearnReset(DCS_Learn_t *learn, uint32_t frequency, uint8_t vfo)
{
    *learn = (DCS_Learn_t){.frequency = frequency, .vfo = vfo,
        .active = true, .bestAge10ms = 9999u};
}
void DCS_LearnTick(DCS_Learn_t *learn)
{
    if (!learn->active || learn->locked)
        return;
    if (learn->bestAge10ms < 9999u)
        ++learn->bestAge10ms;
    if (learn->window10ms < DCS_LEARN_WINDOW_10MS)
        ++learn->window10ms;
}
bool DCS_LearnObserve(DCS_Learn_t *learn, uint16_t reg69, uint16_t reg6a)
{
    if (!learn->active || learn->locked)
        return false;
    if (reg69 & 0x8000u)
        return learn->window10ms >= DCS_LEARN_WINDOW_10MS;
    const uint32_t key = DCS_LearnKey(((uint32_t)(reg69 & 0xfffu) << 12) |
        (reg6a & 0xfffu) | ((uint32_t)(reg69 & 0x4000u) << 10));
    learn->history[learn->next] = key;
    learn->next = (learn->next + 1u) % DCS_LEARN_HISTORY;
    if (learn->used < DCS_LEARN_HISTORY)
        ++learn->used;
    const uint32_t previousBest = learn->bestKey;
    learn->bestKey = 0;
    learn->hits = 0;
    learn->runnerHits = 0;
    for (uint8_t i = 0; i < learn->used; ++i) {
        const uint32_t candidate = learn->history[i];
        if (!candidate)
            continue;
        /* Re-counting a non-leading group is harmless (max, not addition).
         * Only skip the current leader, so repeats cannot become runner-up.
         */
        if (candidate == learn->bestKey)
            continue;
        uint8_t hits = 0;
        for (uint8_t j = 0; j < learn->used; ++j)
            if (learn->history[j] == candidate)
                ++hits;
        if (hits > learn->hits) {
            learn->runnerHits = learn->hits;
            learn->bestKey = candidate;
            learn->hits = hits;
        } else if (hits > learn->runnerHits) {
            learn->runnerHits = hits;
        }
    }
    if (key && key == learn->bestKey)
        learn->bestAge10ms = 0;
    else if (previousBest != learn->bestKey)
        learn->bestAge10ms = 9999u;
    return true;
}
bool DCS_LearnCanLock(const DCS_Learn_t *learn)
{
    /* Repeatability only, not protocol validation. Invalid samples count too. */
    return learn->active && !learn->locked && learn->bestKey &&
        learn->used >= 5u && learn->hits >= 3u &&
        (uint16_t)learn->hits * 5u >= (uint16_t)learn->used * 3u &&
        learn->hits > learn->runnerHits &&
        learn->bestAge10ms <= DCS_LEARN_LOCK_AGE_10MS;
}
bool DCS_LearnLock(DCS_Learn_t *learn)
{
    if (!DCS_LearnCanLock(learn))
        return false;
    learn->lockedKey = learn->bestKey;
    learn->locked = true;
    return true;
}
