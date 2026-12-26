/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app/raw_dcs.h"
#include "driver/eeprom.h"
#include "misc.h"
#include "settings.h"

static uint8_t memory[8192];
static unsigned int writes;
static bool drop;
static int writesLeft = -1;
const char *gRawBlock;
ChannelAttributes_t gMR_ChannelAttributes[207];

void EEPROM_ReadBuffer(uint32_t a, void *p, uint8_t n)
{ assert(a + n <= sizeof(memory)); memcpy(p, memory + a, n); }
void EEPROM_WriteBuffer(uint32_t a, const void *p, uint8_t n)
{
    assert(a + n <= sizeof(memory));
    if (!drop && writesLeft != 0) memcpy(memory + a, p, n);
    if (writesLeft > 0) --writesLeft;
    ++writes;
}
bool RADIO_CheckValidChannel(uint16_t c, bool scan, uint8_t list)
{ (void)scan; (void)list; return c < 200 && gMR_ChannelAttributes[c].band < 7; }

static VFO_Info_t make(void)
{
    VFO_Info_t v = {0};
    v.freq_config_RX.Frequency = 43350000;
    v.freq_config_TX.Frequency = 43350000;
    v.freq_config_TX.CodeType = CODE_TYPE_RAW_DIGITAL;
    v.RawCode = 0x11637a5;
    v.RawFrequency = 43350000;
    v.Band = 5;
    return v;
}
int main(void)
{
    memset(memory, 0xff, sizeof(memory));
    memset(gMR_ChannelAttributes, 0xff, sizeof(gMR_ChannelAttributes));
    VFO_Info_t v = make();
    SETTINGS_SaveChannelName(199, "TENCHARS10");
    uint8_t before[8192];
    memcpy(before, memory, sizeof(memory));
    SETTINGS_SaveChannel(199, 0, &v, 2);
    assert(!memcmp(memory + 0x0f50 + 199 * 16, "TENCHARS10", 10));
    for (unsigned i = 0; i < sizeof(memory); ++i)
        if (memory[i] != before[i])
            assert((i >= 199 * 16 && i < 200 * 16) ||
                (i >= 0x0d60 + 199 && i < 0x0d60 + 200) ||
                (i >= 0x0f5a + 199 * 16 && i < 0x0f60 + 199 * 16));
    VFO_Info_t loaded = make();
    loaded.RawCode = 0;
    RAW_LoadChannel(199, &loaded);
    assert(loaded.RawCode == v.RawCode && loaded.RawFrequency == 43350000);
    SETTINGS_SaveChannelName(199, "RENAMED");
    RAW_LoadChannel(199, &loaded);
    assert(loaded.RawCode == v.RawCode);
    for (unsigned i = 0; i < 22; ++i) {
        const unsigned addr = i < 16 ? 199 * 16 + i : 0x0f5a + 199 * 16 + i - 16;
        for (unsigned bit = 0; bit < 8; ++bit) {
            memory[addr] ^= 1u << bit;
            loaded.freq_config_TX.CodeType = memory[199 * 16 + 10] >> 4;
            RAW_LoadChannel(199, &loaded);
            assert(!loaded.RawCode);
            memory[addr] ^= 1u << bit;
        }
    }
    loaded.freq_config_TX.CodeType = CODE_TYPE_RAW_DIGITAL;
    RAW_LoadChannel(199, &loaded);
    assert(loaded.RawCode);
    SETTINGS_SaveChannel(0, 0, &loaded, 2); /* Copy keeps code, separate name. */
    RAW_LoadChannel(0, &loaded);
    assert(loaded.RawCode == v.RawCode);
    v.OUTPUT_POWER = 2;
    SETTINGS_SaveChannel(199, 0, &v, 1);
    RAW_LoadChannel(199, &loaded);
    assert(loaded.RawCode == v.RawCode);
    v.freq_config_TX.CodeType = CODE_TYPE_OFF;
    SETTINGS_SaveChannel(199, 0, &v, 1);
    assert(!(memory[199 * 16 + 10] >> 4));
    for (unsigned i = 0; i < 6; ++i) assert(!memory[0x0f5a + 199 * 16 + i]);
    v = make();
    SETTINGS_SaveChannel(199, 0, &v, 2);
    SETTINGS_UpdateChannel(199, NULL, false);
    for (unsigned i = 0; i < 16; ++i) assert(!memory[0x0f50 + 199 * 16 + i]);
    unsigned prev = writes;
    SETTINGS_SaveChannel(200, 0, &v, 2);
    assert(writes == prev); /* No RAW data in VFO storage / adjacent settings. */
    assert(!RAW_SaveChannel(200, &v));
    drop = true;
    assert(!RAW_SaveChannel(199, &v));
    drop = false;
    v = make();
    SETTINGS_SaveChannel(199, 0, &v, 2);
    uint8_t snapshot[8192];
    memcpy(snapshot, memory, sizeof(memory));
    /* Existing RAW -> changed RAW: old/new or rejected; no mixed-code use. */
    for (int cut = 0; cut <= 4; ++cut) {
        memcpy(memory, snapshot, sizeof(memory));
        VFO_Info_t changed = v;
        changed.RawFrequency = changed.freq_config_RX.Frequency = 43360000;
        changed.RawCode = 0x1f4a2c6;
        writesLeft = cut;
        SETTINGS_SaveChannel(199, 0, &changed, 2);
        writesLeft = -1;
        loaded = make();
        memcpy(&loaded.freq_config_RX.Frequency, memory + 199 * 16, 4);
        loaded.freq_config_TX.CodeType = memory[199 * 16 + 10] >> 4;
        RAW_LoadChannel(199, &loaded);
        if (loaded.RawCode) {
            assert((loaded.RawCode == v.RawCode && loaded.RawFrequency == v.RawFrequency) ||
                (loaded.RawCode == changed.RawCode && loaded.RawFrequency == changed.RawFrequency));
        }
    }
    memcpy(memory, snapshot, sizeof(memory));
    v.freq_config_TX.CodeType = CODE_TYPE_OFF;
    writesLeft = 2; /* Main record updated, old RAW extension remains. */
    SETTINGS_SaveChannel(199, 0, &v, 2);
    writesLeft = -1;
    loaded = make();
    loaded.freq_config_TX.CodeType = memory[199 * 16 + 10] >> 4;
    RAW_LoadChannel(199, &loaded);
    assert(loaded.freq_config_TX.CodeType == CODE_TYPE_RAW_DIGITAL && !loaded.RawCode);
    puts("PASS: actual settings + RAW storage: reboot read, 10-char name retention, copy, edit/removal, delete,");
    puts("      176 single-bit corruptions, interrupted existing-RAW updates/removal, page readback and boundaries.");
}
