/* SPDX-License-Identifier: Apache-2.0 */
/* Actual APP key routing, stock scanner/storage/radio/functions and SysTick.
 * Only hardware, unrelated UI/menu actions and external protocol handlers are
 * stand-ins. No FUNCTION_Select or radio stub is used in this test.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app/action.h"
#include "app/app.h"
#include "app/chFrScanner.h"
#include "app/dtmf.h"
#include "app/fm.h"
#include "app/generic.h"
#include "app/raw_dcs.h"
#include "app/scanner.h"
#include "audio.h"
#include "driver/backlight.h"
#include "driver/bk1080.h"
#include "driver/bk4819.h"
#include "driver/eeprom.h"
#include "driver/keyboard.h"
#include "driver/st7565.h"
#include "driver/uart.h"
#include "functions.h"
#include "helper/battery.h"
#include "misc.h"
#include "settings.h"
#include "ui/inputbox.h"
#include "ui/menu.h"
#include "ui/ui.h"

void TEST_ProcessKey(KEY_Code_t key, bool pressed, bool held);
void TEST_CheckKeys(void);
void SystickHandler(void);

volatile GPIO_Bank_t gTestGpioC;
GUI_DisplayType_t gScreenToDisplay, gRequestDisplayScreen = DISPLAY_INVALID;
BEEP_Type_t gBeepToPlay;
DTMF_ReplyState_t gDTMF_ReplyState;
DTMF_CallState_t gDTMF_CallState;
DTMF_CallMode_t gDTMF_CallMode;
bool gDTMF_IsTx, gDTMF_InputMode;
uint8_t gDTMF_TxStopCountdown_500ms, gDTMF_auto_reset_time_500ms;
uint8_t gDTMF_InputBox_Index, gDTMF_RX_live_timeout, gDTMF_RX_index;
uint8_t gDTMF_DecodeRingCountdown_500ms;
char gDTMF_RX_live[20], gInputBox[8];
uint8_t gInputBoxIndex, gBatteryDisplayLevel = 4;
bool gWasFKeyPressed, gLowBattery, gLowBatteryConfirmed;
bool gRxIdleMode, gFmRadioMode;
volatile int8_t gFM_ScanState;
volatile uint16_t gPowerSave_10ms, gFmPlayCountdown_10ms;
uint16_t gFM_RestoreCountdown_10ms;
uint8_t gFmRadioCountdown_500ms;
int8_t gScanStateDir;
bool gScanPauseMode;
const char gSubMenu_TOT[11][7] = {{0}}, gSubMenu_SCRAMBLER[11][7] = {{0}};
const char *const gSubMenu_PTT_ID[5] = {0};
const uint16_t CTCSS_Options[50] = {0};
const uint16_t gStepFrequencyTable[STEP_N_ELEM] = {[STEP_12_5kHz] = 1250};
const freq_band_table_t frequencyBandTable[BAND_N_ELEM] = {
    [BAND6_400MHz] = {40000000, 47000000},
};

static uint8_t memory[8192];
static uint16_t r69 = 0x8000, r6a;
static KEY_Code_t hardwareKey = KEY_INVALID;
KEY_Code_t gKeyReading0 = KEY_INVALID, gKeyReading1 = KEY_INVALID;
uint16_t gDebounceCounter;
uint16_t gFM_Channels[20];
static unsigned writes, txPrepare, rawLoads, paStarts, tails, replies, tones, actions, mainKeys;
static bool pa, red, backlight = true, frequencyAllowed = true;

void EEPROM_ReadBuffer(uint32_t a, void *p, uint8_t n)
{ assert(a + n <= sizeof(memory)); memcpy(p, memory + a, n); }
void EEPROM_WriteBuffer(uint32_t a, const void *p, uint8_t n)
{ assert(a + n <= sizeof(memory)); memcpy(memory + a, p, n); ++writes; }
FREQUENCY_Band_t FREQUENCY_GetBand(uint32_t f) { (void)f; return BAND6_400MHz; }
uint32_t FREQUENCY_RoundToStep(uint32_t f, uint16_t s) { return f / s * s; }
uint8_t FREQUENCY_CalculateOutputPower(uint8_t l, uint8_t m, uint8_t h,
    int32_t lo, int32_t mi, int32_t hi, int32_t f)
{ (void)m; (void)h; (void)lo; (void)mi; (void)hi; (void)f; return l; }
int32_t TX_freq_check(uint32_t f) { (void)f; return frequencyAllowed ? 0 : -1; }
void SYSTEM_DelayMs(uint32_t t) { (void)t; }
void BK4819_SetFrequency(uint32_t f) { assert(f == 43350000 || f == 43400000); }
void BK4819_SetFilterBandwidth(BK4819_FilterBandwidth_t b, bool w) { (void)b; (void)w; }
void BK4819_SetCompander(unsigned int m) { (void)m; }
void BK4819_PrepareTransmit(void) { assert(!pa); ++txPrepare; }
bool BK4819_SetCDCSSRawWord(uint32_t w, bool wide)
{
    assert(!pa && wide && txPrepare);
    assert(w == ((gDcsLearn.active ? gDcsLearn.lockedKey : gCurrentVfo->RawCode) & 0xffffffu));
    ++rawLoads;
    return true;
}
void BK4819_ToggleGpioOut(BK4819_GPIO_PIN_t p, bool on)
{
    if (p == BK4819_GPIO1_PIN29_PA_ENABLE) {
        if (on) { if (gRawTransmitting) assert(rawLoads); ++paStarts; }
        pa = on;
    }
    if (p == BK4819_GPIO5_PIN1_RED) red = on;
}
void BK4819_SetupPowerAmplifier(uint8_t p, uint32_t f)
{ (void)f; if (!p) pa = false; }
void BK4819_PickRXFilterPathBasedOnFrequency(uint32_t f) { (void)f; }
uint16_t BK4819_ReadRegister(BK4819_REGISTER_t r)
{ return r == BK4819_REG_69 ? r69 : r == BK4819_REG_6A ? r6a : 0; }
void BK4819_WriteRegister(BK4819_REGISTER_t r, uint16_t v) { (void)r; (void)v; }
void BK4819_SetupSquelch(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint8_t f)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; }
void BK4819_SetTailDetection(uint32_t f) { (void)f; }
void BK4819_SetAF(BK4819_AF_Type_t a) { (void)a; }
void BK4819_SetRegValue(RegisterSpec s, uint16_t v) { (void)s; (void)v; }
uint8_t BK4819_GetCTCType(void) { return 0; }
void BK4819_DisableScramble(void) {}
void BK4819_EnableScramble(uint8_t s) { (void)s; }
void BK4819_DisableVox(void) {}
void BK4819_EnableVox(uint16_t a, uint16_t b) { (void)a; (void)b; }
void BK4819_DisableDTMF(void) {}
void BK4819_EnableDTMF(void) {}
void BK4819_SetAGC(bool a) { (void)a; }
void BK4819_InitAGC(bool a) { (void)a; }
void BK4819_Conditional_RX_TurnOn_and_GPIO6_Enable(void) {}
void BK4819_Sleep(void) {}
void BK4819_StopScan(void) {}
void BK4819_SetScanFrequency(uint32_t f) { assert(f == 43350000 || f == 43400000); }
void BK4819_EnableFrequencyScan(void) {}
void BK4819_DisableFrequencyScan(void) {}
void BK4819_Disable(void) {}
bool BK4819_GetFrequencyScanResult(uint32_t *f) { (void)f; return false; }
BK4819_CssScanResult_t BK4819_GetCxCSSScanResult(uint32_t *d, uint16_t *c)
{ (void)d; (void)c; return BK4819_CSS_RESULT_NOT_FOUND; }
void BK4819_ExitSubAu(void) { assert(!gRawTransmitting); }
void BK4819_SetCTCSSFrequency(uint32_t f) { (void)f; assert(!gRawTransmitting); }
void BK4819_SetCDCSSCodeWord(uint32_t w) { (void)w; assert(!gRawTransmitting); }
uint32_t DCS_GetGolayCodeWord(DCS_CodeType_t t, uint8_t i) { (void)t; (void)i; return 1; }
uint8_t DCS_GetCdcssCode(uint32_t w) { (void)w; return 0xff; }
uint8_t DCS_GetCtcssCode(int c) { (void)c; return 0xff; }
void BK4819_PlayRoger(void) { ++tails; }
void BK4819_PlayCDCSSTail(void) { ++tails; }
void BK4819_PlayCTCSSTail(void) { ++tails; }
void BK4819_PlaySingleTone(unsigned int f, unsigned int d, unsigned int l, bool s)
{ (void)f; (void)d; (void)l; (void)s; ++tones; }
void BK4819_TransmitTone(bool b, uint32_t f) { (void)b; (void)f; ++tones; }
void BK4819_PlayDTMFEx(bool b, char c) { (void)b; (void)c; ++tones; }
void BK4819_ExitDTMF_TX(bool b) { (void)b; ++tones; }
void BK4819_Enable_AfDac_DiscMode_TxDsp(void) {}
bool DTMF_Reply(void) { ++replies; return false; }
void DTMF_SendEndOfTransmission(void) { ++tails; }
void DTMF_clear_RX(void) { gDTMF_RX_index = 0; }
void DTMF_clear_input_box(void) { gDTMF_InputMode = false; gDTMF_InputBox_Index = 0; }
void DTMF_HandleRequest(void) {}
char DTMF_GetCharacter(unsigned int c) { return c <= 9 ? '0' + c : 0xff; }
void AUDIO_PlayBeep(BEEP_Type_t b) { (void)b; }
bool BACKLIGHT_IsOn(void) { return backlight; }
void BACKLIGHT_TurnOn(void) { backlight = true; }
void GUI_DisplayScreen(void) {}
void UI_DisplayStatus(void) {}
void ST7565_FixInterfGlitch(void) {}
void GUI_SelectNextDisplay(GUI_DisplayType_t s) { if (s != DISPLAY_INVALID) gScreenToDisplay = s; }
int UI_MENU_GetCurrentMenuId(void) { return MENU_SQL; }
void MENU_AcceptSetting(void) {}
void MENU_ShowCurrentSetting(void) {}
void MENU_CssScanFound(void) {}
void MENU_ProcessKeys(KEY_Code_t k, bool p, bool h) { (void)k; (void)p; (void)h; }
void MAIN_ProcessKeys(KEY_Code_t k, bool p, bool h)
{ if (k == KEY_PTT) GENERIC_Key_PTT(p); else { (void)h; ++mainKeys; } }
void FM_ProcessKeys(KEY_Code_t k, bool p, bool h) { (void)k; (void)p; (void)h; }
void ACTION_Handle(KEY_Code_t k, bool p, bool h) { (void)k; (void)p; (void)h; ++actions; }
void ACTION_Monitor(void) { gMonitor = !gMonitor; }
void GENERIC_Key_PTT(bool p) { if (p) RADIO_PrepareTX(); else APP_EndTransmission(false); }
void INPUTBOX_Append(KEY_Code_t k) { gInputBox[gInputBoxIndex++] = k; }
KEY_Code_t KEYBOARD_Poll(void) { return hardwareKey; }
void BK1080_Init(uint16_t f, bool on) { (void)f; (void)on; }
void CHFRSCANNER_ContinueScanning(void) {}
void CHFRSCANNER_Found(void) {}
void CHFRSCANNER_Stop(void) { gScanStateDir = SCAN_OFF; }
void FM_Start(void) {}
void FM_Play(void) {}

static void key(KEY_Code_t k)
{ TEST_ProcessKey(k, true, false); TEST_ProcessKey(k, false, false); }
static void ptt(bool down)
{
    if (down) gTestGpioC.DATA &= ~(1u << GPIOC_PIN_PTT);
    else gTestGpioC.DATA |= 1u << GPIOC_PIN_PTT;
    for (unsigned i = 0; i < 3; ++i) TEST_CheckKeys();
}
static void hardware_key(KEY_Code_t k, unsigned ticks)
{
    hardwareKey = k;
    for (unsigned i = 0; i < ticks; ++i) TEST_CheckKeys();
}
static void learn(void)
{
    gScreenToDisplay = DISPLAY_SCANNER;
    SCANNER_Start(true);
    key(KEY_F);
    assert(gDcsLearn.active && !gDcsLearn.locked);
    for (unsigned i = 0; i < 5; ++i) {
        r69 = 0x4163; r6a = 0x7a5; gScanDelay_10ms = 0;
        SCANNER_TimeSlice10ms();
    }
    key(KEY_MENU);
    assert(gDcsLearn.locked && !pa);
}
int main(void)
{
    memset(memory, 0xff, sizeof(memory));
    memset(gMR_ChannelAttributes, 0xff, sizeof(gMR_ChannelAttributes));
    memset(&gEeprom, 0, sizeof(gEeprom));
    gTestGpioC.DATA = 1u << GPIOC_PIN_PTT;
    gEeprom.ScreenChannel[0] = 0; gEeprom.ScreenChannel[1] = 1;
    RADIO_SelectVfos();
    RADIO_InitInfo(gTxVfo, 0, 43350000);
    SETTINGS_SaveChannel(0, 0, gTxVfo, 2);
    RADIO_InitInfo(&gEeprom.VfoInfo[1], 1, 43400000);
    SETTINGS_SaveChannel(1, 1, &gEeprom.VfoInfo[1], 2);
    const unsigned initialWrites = writes;
    learn();
    assert(writes == initialWrites);
    ptt(true);
    assert(pa && red && gRawTransmitting && rawLoads == 1 && gTxTimerCountdown_500ms == 20);
    key(KEY_1); key(KEY_SIDE2);
    assert(!tones && !actions && !replies);
    for (unsigned i = 0; i < 1000; ++i) SystickHandler();
    assert(gTxTimeoutReached);
    APP_Update();
    assert(!pa && !red && !gRawTransmitting && !gTxTimerCountdown_500ms && !tails);
    const unsigned starts = paStarts;
    for (unsigned i = 0; i < 100; ++i) { TEST_CheckKeys(); APP_Update(); }
    assert(paStarts == starts); /* Held PTT must not restart after TOT. */
    ptt(false); ptt(true);
    assert(pa && paStarts == starts + 1);
    ptt(false);
    assert(!pa && !gRawTransmitting && !tails);
    key(KEY_MENU); key(KEY_UP); key(KEY_MENU);
    assert(writes == initialWrites);
    key(KEY_MENU);
    assert(!gDcsLearn.active && gScreenToDisplay == DISPLAY_MAIN);
    assert(gTxVfo->CHANNEL_SAVE == 1 && gTxVfo->RawCode && gTxVfo->RawFrequency == 43350000);
    assert(!gFlagResetVfos && !gFlagReconfigureVfos && gVfoConfigureMode == VFO_CONFIGURE_NONE);
    /* Simulated cold VFO RAM: restore the saved channel from EEPROM only. */
    const uint32_t persistedCode = gTxVfo->RawCode;
    memset(gEeprom.VfoInfo, 0, sizeof(gEeprom.VfoInfo));
    DCS_LearnClear(&gDcsLearn);
    RADIO_ConfigureChannel(0, VFO_CONFIGURE_RELOAD);
    RADIO_ConfigureChannel(1, VFO_CONFIGURE_RELOAD);
    RADIO_SelectVfos();
    assert(!gDcsLearn.active && gTxVfo->RawCode == persistedCode);
    ptt(true);
    assert(pa && gRawTransmitting && gTxTimerCountdown_500ms == 60);
    for (unsigned i = 0; i < 3000; ++i) SystickHandler();
    APP_Update();
    assert(!pa && !red && !gRawTransmitting && !tails);
    const unsigned savedStarts = paStarts;
    for (unsigned i = 0; i < 20; ++i) { TEST_CheckKeys(); APP_Update(); }
    assert(paStarts == savedStarts);
    ptt(false);
    ptt(true); assert(pa && gRawTransmitting && gTxTimerCountdown_500ms == 60);
    gSerialConfigCountDown_500ms = 2;
    APP_Update();
    assert(!pa && !gRawTransmitting && !tails);
    ptt(false);
    gSerialConfigCountDown_500ms = 0;
    /* Saved channels remain manual-only, even with stale VOX events/replies. */
    gEeprom.VOX_SWITCH = true; g_VOX_Lost = true;
    gDTMF_ReplyState = DTMF_REPLY_ANI;
    APP_Update();
    assert(!pa && !gRawTransmitting);
    gDTMF_ReplyState = DTMF_REPLY_NONE;
    gEeprom.VOX_SWITCH = false;
    /* A/B reload cannot carry the other VFO's raw code into a normal channel. */
    gEeprom.TX_VFO = 1;
    RADIO_ConfigureChannel(1, VFO_CONFIGURE_RELOAD);
    RADIO_SelectVfos();
    assert(gCurrentVfo->RawCode && gCurrentVfo->freq_config_TX.CodeType == CODE_TYPE_RAW_DIGITAL);
    gEeprom.TX_VFO = 0;
    gEeprom.ScreenChannel[0] = 0;
    gEeprom.MrChannel[0] = 0;
    RADIO_ConfigureChannel(0, VFO_CONFIGURE_RELOAD);
    RADIO_SelectVfos();
    assert(!gCurrentVfo->RawCode && gCurrentVfo->freq_config_TX.CodeType == CODE_TYPE_OFF);
    ptt(true);
    if (!(pa && !gRawTransmitting && replies == 1))
        fprintf(stderr, "ordinary TX: pa=%u raw=%u replies=%u ptt=%u function=%u screen=%u state=%u\n",
            pa, gRawTransmitting, replies, gPttIsPressed, gCurrentFunction, gScreenToDisplay, VfoState[0]);
    assert(pa && !gRawTransmitting && replies == 1);
    ptt(false); assert(!pa && tails == 2);
    const unsigned baselineActions = actions, baselineWrites = writes, baselineStarts = paStarts;
    gScreenToDisplay = DISPLAY_SCANNER;
    SCANNER_Start(true);
    gEeprom.KEY_LOCK = true;
    hardware_key(KEY_F, 4); hardware_key(KEY_INVALID, 4);
    assert(!gDcsLearn.active && gKeypadLocked);
    gEeprom.KEY_LOCK = false;
    hardware_key(KEY_F, 4); hardware_key(KEY_INVALID, 4);
    assert(gDcsLearn.active);
    key(KEY_SIDE1); key(KEY_SIDE2);
    assert(actions == baselineActions);
    for (unsigned i = 0; i < 5; ++i) {
        r69 = 0x4163; r6a = 0x7a5; gScanDelay_10ms = 0;
        SCANNER_TimeSlice10ms();
    }
    /* A held MENU cannot advance from lock through all save confirmations. */
    hardware_key(KEY_MENU, 100); hardware_key(KEY_INVALID, 4);
    assert(gDcsLearn.locked && writes == baselineWrites && paStarts == baselineStarts);
    key(KEY_MENU); key(KEY_MENU); key(KEY_EXIT);
    assert(gDcsLearn.active && writes == baselineWrites);
    /* Unsaved exit actually runs APP's deferred dual-VFO reload and screen change. */
    key(KEY_EXIT);
    assert(!gDcsLearn.active && gScreenToDisplay == DISPLAY_MAIN && writes == baselineWrites);
    assert(!gVfoConfigureMode && !gFlagResetVfos && !gFlagReconfigureVfos);
    assert(gEeprom.VfoInfo[1].RawCode && !gEeprom.VfoInfo[0].RawCode);
    learn();
    key(KEY_F); /* Return to ordinary scan; both VFOs must be restored first. */
    assert(!gDcsLearn.active && gScreenToDisplay == DISPLAY_SCANNER && gScanSingleFrequency);
    assert(gEeprom.VfoInfo[1].RawCode);
    key(KEY_EXIT);
    assert(gScreenToDisplay == DISPLAY_MAIN && !gTxVfo->RawCode);
    /* Ordinary delayed key-release persistence still uses stock APP bookkeeping. */
    gRequestSaveChannel = 1; gRequestSaveVFO = true; gRequestSaveSettings = true;
    TEST_ProcessKey(KEY_UP, true, true);
    assert(!gRequestSaveChannel && !gRequestSaveSettings && !gRequestSaveVFO);
    assert(writes == baselineWrites);
    TEST_ProcessKey(KEY_UP, false, true);
    assert(writes > baselineWrites);
    puts("PASS: actual APP ProcessKey/CheckKeys + scanner + EEPROM + radio + FUNCTION_Select + SysTick:");
    puts("      manual PTT, PA/LED release, 10s/stock TOT, held-PTT no restart, serial abort, VOX isolation,");
    puts("      key lock, side/DTMF keys, held MENU, save/cancel, A/B, #/EXIT reload and deferred saves.");
}
