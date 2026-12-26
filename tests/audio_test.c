/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include "app/raw_dcs.h"
#include "audio.h"
#include "driver/bk4819.h"
#include "functions.h"
#include "settings.h"

EEPROM_Config_t gEeprom;
FUNCTION_Type_t gCurrentFunction;
bool gRxIdleMode, gEnableSpeaker, gRawTransmitting;
volatile GPIO_Bank_t gTestGpioC;
static unsigned touches;
uint16_t BK4819_ReadRegister(BK4819_REGISTER_t r) { (void)r; ++touches; return 0; }
void BK4819_WriteRegister(BK4819_REGISTER_t r, uint16_t v) { (void)r; (void)v; ++touches; }
void BK4819_PlayTone(uint16_t f, bool g) { (void)f; (void)g; ++touches; }
void BK4819_EnterTxMute(void) { ++touches; }
void BK4819_ExitTxMute(void) { ++touches; }
void BK4819_TurnsOffTones_TurnsOnRX(void) { ++touches; }
void BK4819_RX_TurnOn(void) { ++touches; }
void BK4819_Sleep(void) { ++touches; }
void SYSTEM_DelayMs(uint32_t d) { (void)d; ++touches; }
int main(void)
{
    gEeprom.BEEP_CONTROL = true;
    gCurrentFunction = FUNCTION_FOREGROUND;
    DCS_LearnReset(&gDcsLearn, 43350000, 0);
    AUDIO_PlayBeep(BEEP_500HZ_60MS_DOUBLE_BEEP_OPTIONAL);
    assert(!touches && !gTestGpioC.DATA);
    gDcsLearn.locked = gRawTransmitting = true;
    AUDIO_PlayBeep(BEEP_1KHZ_60MS_OPTIONAL);
    assert(!touches && !gTestGpioC.DATA);
    gRawTransmitting = false;
    AUDIO_PlayBeep(BEEP_1KHZ_60MS_OPTIONAL);
    assert(touches);
    puts("PASS: actual AUDIO_PlayBeep touches no DSP/register/GPIO/delay during learning or RAW TX.");
}
