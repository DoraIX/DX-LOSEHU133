/* SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_RAW_DCS_H
#define APP_RAW_DCS_H
#include "app/dcs_learn.h"
#include "driver/keyboard.h"
#include "radio.h"

extern bool gRawTransmitting;
extern const char *gRawBlock;
void RAW_LoadChannel(uint8_t channel, VFO_Info_t *vfo);
bool RAW_SaveChannel(uint8_t channel, const VFO_Info_t *vfo);
const char *RAW_TxBlock(void);
bool RAW_IsTarget(void);
void RAW_ManualPTT(bool pressed);
void RAW_StopTx(void);
void RAW_Start(void);
void RAW_Clear(void);
void RAW_ProcessKeys(KEY_Code_t key, bool pressed, bool held);
void RAW_TimeSlice10ms(void);
void RAW_Display(void);
#endif
