/* SPDX-License-Identifier: Apache-2.0 */
#include <string.h>
#include "app/raw_dcs.h"
#include "driver/eeprom.h"
#include "misc.h"

/* Plain 133: 16-byte name allocation, ten display bytes + six extension bytes.
 * CRC covers the serialized channel record and extension header/payload. This
 * is accidental-corruption detection, not authentication or atomic storage.
 */
static uint16_t recordCRC(const uint8_t record[22])
{
    uint16_t crc = 0xffffu;
    for (uint8_t i = 0; i < 20u; ++i) {
        crc ^= (uint16_t)record[i] << 8;
        for (uint8_t b = 0; b < 8u; ++b)
            crc = (crc << 1) ^ ((crc & 0x8000u) ? 0x1021u : 0u);
    }
    return crc;
}

__attribute__((noinline)) void RAW_LoadChannel(uint8_t channel, VFO_Info_t *vfo)
{
    vfo->RawCode = 0;
    vfo->RawFrequency = 0;
    if (!IS_MR_CHANNEL(channel))
        return;
    uint8_t record[22], *const ext = record + 16;
    EEPROM_ReadBuffer(0x0f5au + channel * 16u, ext, 6);
    if (vfo->freq_config_TX.CodeType != CODE_TYPE_RAW_DIGITAL) {
        if (ext[0] == 0xd4u || ext[0] == 0xd5u)
            vfo->freq_config_TX.CodeType = CODE_TYPE_RAW_DIGITAL;
        return; /* Torn removal / damaged type must not silently send carrier. */
    }
    EEPROM_ReadBuffer(channel * 16u, record, 16);
    const uint32_t word = ext[1] | ((uint32_t)ext[2] << 8) | ((uint32_t)ext[3] << 16);
    const bool wide = ext[0] == 0xd5u;
    const uint32_t code = word | (wide ? 0x1000000u : 0u);
    if ((ext[0] == 0xd4u || wide) && DCS_LearnKey(code) &&
        recordCRC(record) == (uint16_t)(ext[4] | (ext[5] << 8))) {
        vfo->RawCode = code;
        vfo->RawFrequency = vfo->freq_config_RX.Frequency;
    }
    /* A RAW-typed record with invalid extension remains RAW but cannot TX. */
}

__attribute__((noinline)) bool RAW_SaveChannel(uint8_t channel, const VFO_Info_t *vfo)
{
    if (!IS_MR_CHANNEL(channel))
        return false;
    uint8_t page[8], record[22] = {0}, *const ext = record + 16;
    const uint16_t address = 0x0f58u + channel * 16u;
    EEPROM_ReadBuffer(address, page, sizeof(page));
    if (vfo->freq_config_TX.CodeType == CODE_TYPE_RAW_DIGITAL) {
        const uint32_t word = vfo->RawCode & 0xffffffu;
        const bool wide = (vfo->RawCode & 0x1000000u) != 0;
        if (!DCS_LearnKey(vfo->RawCode) ||
            vfo->RawFrequency != vfo->freq_config_RX.Frequency)
            return false;
        ext[0] = wide ? 0xd5u : 0xd4u;
        ext[1] = word;
        ext[2] = word >> 8;
        ext[3] = word >> 16;
        EEPROM_ReadBuffer(channel * 16u, record, 16);
        const uint16_t crc = recordCRC(record);
        ext[4] = crc;
        ext[5] = crc >> 8;
    } else if (page[2] != 0xd4u && page[2] != 0xd5u) {
        return true; /* Ordinary channel: no extension, no extra write. */
    }
    memcpy(page + 2, ext, 6);
    EEPROM_WriteBuffer(address, page, sizeof(page));
    uint8_t check[8];
    EEPROM_ReadBuffer(address, check, sizeof(check));
    return memcmp(page, check, sizeof(page)) == 0;
}
