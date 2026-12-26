/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app/raw_dcs.h"
#include "app/dtmf.h"
#include "audio.h"
#include "driver/bk4819.h"
#include "functions.h"
#include "helper/battery.h"
#include "misc.h"
#include "settings.h"
#include "ui/ui.h"

EEPROM_Config_t gEeprom;
FUNCTION_Type_t gCurrentFunction;
GUI_DisplayType_t gScreenToDisplay;
GUI_DisplayType_t gRequestDisplayScreen;
DTMF_ReplyState_t gDTMF_ReplyState;
DTMF_CallState_t gDTMF_CallState;
DTMF_CallMode_t gDTMF_CallMode;
bool gDTMF_IsTx, gSetting_ScrambleEnable, gSetting_KILLED;
uint8_t gDTMF_TxStopCountdown_500ms;
const uint8_t DTMF_txstop_countdown_500ms = 6;
uint8_t gBatteryDisplayLevel = 4;
volatile uint8_t gSerialConfigCountDown_500ms;
bool gPttIsPressed, gEnableSpeaker, gFlagPrepareTX, gUpdateDisplay;
bool gCssBackgroundScan;
int8_t gScanStateDir;
bool gRxVfoIsActive, gDualWatchActive;
uint8_t gUpdateStatus, gRTTECountdown_10ms;
uint8_t gKeyInputCountdown;
volatile bool gTxTimeoutReached, gScheduleDualWatch;
volatile uint16_t gTxTimerCountdown_500ms, gDualWatchCountdown_10ms;
volatile uint8_t gVFOStateResumeCountdown_500ms;
const uint16_t dual_watch_count_after_tx_10ms = 100;
const uint8_t vfo_state_resume_countdown_500ms = 4;
const char gSubMenu_TOT[11][7] = {{0}};
const uint16_t CTCSS_Options[50] = {0};
const freq_band_table_t frequencyBandTable[BAND_N_ELEM] = {0};
static bool frequencyAllowed = true;
static unsigned starts, rawCalls, paOn, prepare;
volatile GPIO_Bank_t gTestGpioC;

void BK4819_SetFilterBandwidth(BK4819_FilterBandwidth_t w, bool weak) { (void)w; (void)weak; }
void BK4819_SetFrequency(uint32_t f) { assert(f == 43350000); }
void BK4819_SetCompander(unsigned int m) { assert(!m); }
void BK4819_PrepareTransmit(void) { ++prepare; }
bool BK4819_SetCDCSSRawWord(uint32_t w, bool wide)
{ assert(prepare && !paOn && wide); assert(w == (gDcsLearn.active ?
    (gDcsLearn.lockedKey & 0xffffffu) : 0x1637a5)); ++rawCalls; return true; }
void BK4819_ToggleGpioOut(BK4819_GPIO_PIN_t pin, bool on)
{ if (pin == BK4819_GPIO1_PIN29_PA_ENABLE && on) { assert(rawCalls); ++paOn; } }
void BK4819_SetupPowerAmplifier(uint8_t p, uint32_t f) { (void)p; (void)f; }
void BK4819_PickRXFilterPathBasedOnFrequency(uint32_t f) { assert(f == 43350000); }
void SYSTEM_DelayMs(uint32_t t) { (void)t; }
void BK4819_ExitSubAu(void) { assert(!gRawTransmitting); }
void BK4819_SetCTCSSFrequency(uint32_t f) { (void)f; assert(!gRawTransmitting); }
void BK4819_SetCDCSSCodeWord(uint32_t w) { (void)w; assert(!gRawTransmitting); }
uint32_t DCS_GetGolayCodeWord(DCS_CodeType_t t, uint8_t i) { (void)t; (void)i; assert(0); return 0; }
int32_t TX_freq_check(uint32_t f) { (void)f; return frequencyAllowed ? 0 : -1; }
void AUDIO_PlayBeep(BEEP_Type_t b) { (void)b; }
void FUNCTION_Select(FUNCTION_Type_t f)
{ assert(f == FUNCTION_TRANSMIT || f == FUNCTION_FOREGROUND);
    if (f == FUNCTION_TRANSMIT) ++starts;
    gCurrentFunction = f; }
void FUNCTION_Init(void) {}
uint16_t BK4819_ReadRegister(BK4819_REGISTER_t r) { (void)r; return 0; }
void BK4819_WriteRegister(BK4819_REGISTER_t r, uint16_t v) { (void)r; (void)v; }
void BK4819_SetupSquelch(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint8_t f)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; }
void BK4819_SetTailDetection(uint32_t f) { (void)f; }
void BK4819_DisableScramble(void) {}
void BK4819_EnableScramble(uint8_t s) { (void)s; }
void BK4819_DisableVox(void) {}
void BK4819_EnableDTMF(void) {}
void BK4819_SetAGC(bool a) { (void)a; }
void BK4819_InitAGC(bool a) { (void)a; }
FREQUENCY_Band_t FREQUENCY_GetBand(uint32_t f) { (void)f; return BAND6_400MHz; }
void EEPROM_ReadBuffer(uint32_t a, void *p, uint8_t n)
{ if (n == 3 && gDcsLearn.active) assert(a == 0x1ed0 + BAND6_400MHz * 16); memset(p, 7, n); }
uint8_t FREQUENCY_CalculateOutputPower(uint8_t l, uint8_t m, uint8_t h,
    int32_t lo, int32_t mi, int32_t hi, int32_t f)
{ (void)lo; (void)mi; (void)hi; (void)f; assert(l == 7 && m == 7 && h == 7); return 7; }

static void reset(bool learn)
{
    memset(&gEeprom, 0, sizeof(gEeprom));
    gTxVfo = gRxVfo = gCurrentVfo = &gEeprom.VfoInfo[0];
    gTxVfo->pRX = &gTxVfo->freq_config_RX;
    gTxVfo->pTX = &gTxVfo->freq_config_TX;
    gTxVfo->pRX->Frequency = gTxVfo->pTX->Frequency = 43350000;
    gTxVfo->OUTPUT_POWER = OUTPUT_POWER_HIGH;
    gTxVfo->freq_config_TX.CodeType = CODE_TYPE_RAW_DIGITAL;
    gTxVfo->RawCode = 0x11637a5;
    gTxVfo->RawFrequency = 43350000;
    gScreenToDisplay = learn ? DISPLAY_SCANNER : DISPLAY_MAIN;
    DCS_LearnClear(&gDcsLearn);
    if (learn) {
        DCS_LearnReset(&gDcsLearn, 43350000, 0);
        for (unsigned i = 0; i < 5; ++i) assert(DCS_LearnObserve(&gDcsLearn, 0x4163, 0x7a5));
        assert(DCS_LearnLock(&gDcsLearn));
    }
    gRawTransmitting = false;
    gRawBlock = NULL;
    gPttIsPressed = true;
    gCurrentFunction = FUNCTION_FOREGROUND;
    gBatteryDisplayLevel = 4;
    gSerialConfigCountDown_500ms = 0;
    gScanStateDir = 0;
    gCssBackgroundScan = false;
    gSetting_KILLED = false;
    frequencyAllowed = true;
    starts = rawCalls = paOn = prepare = 0;
    gTxTimerCountdown_500ms = 0;
}
static void blocked(const char *why)
{
    RAW_ManualPTT(true);
    assert(!starts && !gRawTransmitting && !gTxTimerCountdown_500ms);
    assert(gRawBlock && !strcmp(gRawBlock, why));
}
int main(void)
{
    reset(true); frequencyAllowed = false; blocked("FREQ/MODE");
    reset(true); gBatteryDisplayLevel = 0; blocked("BAT LOW");
    reset(true); gBatteryDisplayLevel = 7; blocked("BAT HIGH");
    reset(true); gSerialConfigCountDown_500ms = 1; blocked("SERIAL");
    reset(true); gTxVfo->BUSY_CHANNEL_LOCK = 1; gCurrentFunction = FUNCTION_RECEIVE; blocked("BUSY");
    reset(true); gPttIsPressed = false; blocked("MANUAL PTT");
    reset(true); gSetting_KILLED = true; blocked("DISABLED");
    reset(false); gScanStateDir = 1; blocked("SCANNING");
    reset(false); gCssBackgroundScan = true; blocked("SCANNING");
    reset(true); gEeprom.DUAL_WATCH = 1; blocked("DUAL WATCH");
    reset(true); gEeprom.CROSS_BAND_RX_TX = 1; blocked("CROSSBAND");
    reset(true); gTxVfo->FrequencyReverse = 1; blocked("REVERSE");
    reset(true); gTxVfo->TX_OFFSET_FREQUENCY_DIRECTION = 1; blocked("OFFSET");
    reset(true); gTxVfo->pTX->Frequency++; blocked("OFFSET");
    reset(true); gTxVfo->SCRAMBLING_TYPE = 1; blocked("SCR/COMP");
    reset(true); gTxVfo->Compander = 1; blocked("SCR/COMP");
    reset(true); gTxVfo->Modulation = MODULATION_AM; blocked("FREQ/MODE");
    reset(true); gDcsLearn.locked = false; blocked("LOCK FIRST");
    reset(true); gDcsLearn.frequency++; blocked("FREQ/VFO");
    reset(true); gDcsLearn.lockedKey ^= 1; blocked("RAW DATA");
    reset(false); gTxVfo->RawCode = 0; blocked("RAW DATA");
    reset(false); gTxVfo->RawCode |= 0x2000000u; blocked("RAW DATA");
    reset(false); gTxVfo->freq_config_RX.CodeType = CODE_TYPE_DIGITAL; blocked("RAW DATA");
    reset(false); gTxVfo->CHANNEL_SAVE = 200; blocked("RAW DATA");
    reset(false); gTxVfo->RawFrequency++; blocked("RAW DATA");
    reset(false); gScreenToDisplay = DISPLAY_MENU; blocked("MAIN SCREEN");
    reset(false); RADIO_PrepareTX(); assert(!starts && !strcmp(gRawBlock, "MANUAL PTT"));
    reset(true); RAW_ManualPTT(true);
    assert(starts == 1 && gRawTransmitting && gTxTimerCountdown_500ms == 20);
    assert(gTxVfo->OUTPUT_POWER == OUTPUT_POWER_HIGH && gTxVfo->TXP_CalculatedSetting == 7);
    RADIO_SetTxParameters();
    assert(rawCalls == 1 && paOn == 1);
    RAW_ManualPTT(false);
    assert(!gRawTransmitting && gCurrentFunction == FUNCTION_FOREGROUND);
    assert(!gTxTimerCountdown_500ms && !gRTTECountdown_10ms && !gFlagPrepareTX);
    reset(false); RAW_ManualPTT(true);
    assert(starts == 1 && gRawTransmitting && gTxTimerCountdown_500ms == 60);
    RADIO_SetTxParameters();
    assert(rawCalls == 1 && paOn == 1);
    RAW_StopTx();
    assert(!gRawTransmitting && gCurrentFunction == FUNCTION_FOREGROUND);
    reset(false); gTxVfo->freq_config_TX.CodeType = CODE_TYPE_DIGITAL;
    gPttIsPressed = false; RADIO_PrepareTX();
    assert(starts == 1 && !gRawTransmitting); /* Ordinary 133 semantics retained. */
    puts("PASS: real 133 radio + RAW guards: stock restrictions retained, manual-only learner/saved channels,");
    puts("      unchanged ordinary TX, LOW/10s learning, saved-channel stock TOT/power, RAW load before PA.");
}
