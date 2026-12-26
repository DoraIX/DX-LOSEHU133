/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include "app/dcs_learn.h"

static uint32_t keyFor(uint32_t word, bool wide)
{ return DCS_LearnKey(word | (wide ? 0x1000000u : 0u)); }

static void observe(DCS_Learn_t *l, uint32_t w, bool wide)
{
    assert(DCS_LearnObserve(l, (w >> 12) | (wide ? 0x4000 : 0), w & 0xfff));
}
static void reference(const DCS_Learn_t *l)
{
    uint8_t top = 0, runner = 0;
    uint32_t best = 0;
    for (unsigned i = 0; i < l->used; ++i) {
        const uint32_t key = l->history[i];
        if (!key) continue;
        bool first = true;
        unsigned count = 0;
        for (unsigned j = 0; j < l->used; ++j) {
            count += l->history[j] == key;
            if (j < i && l->history[j] == key) first = false;
        }
        if (!first) continue;
        if (count > top) { runner = top; top = count; best = key; }
        else if (count > runner) runner = count;
    }
    assert(top == l->hits && runner == l->runnerHits && best == l->bestKey);
}
int main(void)
{
    DCS_Learn_t l;
    assert(!keyFor(0, true));
    assert(!keyFor(0xffffff, true));
    assert(!keyFor(0x800001, false));
    assert(!DCS_LearnKey(0x2000001));
    assert(keyFor(0xf4a2c6, true) == keyFor(0x9458de, true));
    assert(keyFor(0x1b029b, true) != keyFor(0x9458de, true));
    for (unsigned wide = 0; wide < 2; ++wide) {
        const unsigned width = wide ? 24 : 23;
        uint32_t w = 0x1637a5;
        const uint32_t key = keyFor(w, wide);
        for (unsigned i = 0; i < width; ++i) {
            assert(keyFor(w, wide) == key);
            w = (w >> 1) | ((w & 1) << (width - 1));
        }
        DCS_LearnReset(&l, 43350000, 0);
        for (unsigned i = 0; i < 4; ++i) observe(&l, w, wide);
        assert(!DCS_LearnCanLock(&l));
        observe(&l, w, wide);
        assert(DCS_LearnCanLock(&l));
        for (unsigned i = 0; i <= 1000; ++i) DCS_LearnTick(&l);
        assert(!DCS_LearnCanLock(&l));
        observe(&l, w, wide);
        assert(DCS_LearnLock(&l));
        assert(((l.lockedKey & 0x1000000u) != 0) == (bool)wide);
        const uint32_t locked = l.lockedKey;
        assert(!DCS_LearnObserve(&l, 0x4001, 1));
        DCS_LearnTick(&l);
        assert(l.lockedKey == locked);
    }
    DCS_LearnReset(&l, 43350000, 1);
    observe(&l, 0x1637a5, true);
    observe(&l, 0x1637a5, true);
    observe(&l, 0x1637a5, true);
    observe(&l, 0, true);
    observe(&l, 0, true);
    assert(DCS_LearnCanLock(&l));
    observe(&l, 0, true);
    assert(!DCS_LearnCanLock(&l));
    for (unsigned i = 0; i < 32; ++i) observe(&l, 0x1b029b, true);
    assert(l.used == 32 && l.hits == 32 && DCS_LearnCanLock(&l));
    DCS_LearnClear(&l);
    assert(!l.active && !l.locked && !l.bestKey);
    DCS_LearnReset(&l, 43350000, 0);
    for (unsigned i = 0; i < 500; ++i) DCS_LearnTick(&l);
    assert(DCS_LearnObserve(&l, 0x8000, 0));
    assert(!l.used);
    DCS_LearnReset(&l, 43350000, 0);
    uint32_t random = 0x5b3a491;
    const uint32_t words[] = {0, 0xffffff, 0x1637a5, 0x1b029b, 0x9458de, 0xf4a2c6};
    for (unsigned i = 0; i < 10000; ++i) {
        random = random * 1664525u + 1013904223u;
        observe(&l, words[(random >> 16) % 6], (random & 0x100) != 0);
        reference(&l);
    }
    puts("PASS: LEARN1B-equivalent 23/24-bit rotation groups, rolling thresholds, freshness, invalids and frozen lock.");
}
