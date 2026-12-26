/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app/raw_dcs.h"
#include "app/scanner.h"
#include "app/dtmf.h"
#include "app/chFrScanner.h"
#include "audio.h"
#include "driver/bk4819.h"
#include "driver/eeprom.h"
#include "functions.h"
#include "misc.h"
#include "settings.h"
#include "ui/inputbox.h"
#include "ui/helper.h"
#include "ui/ui.h"

VFO_Info_t *gTxVfo, *gRxVfo, *gCurrentVfo;
ChannelAttributes_t gMR_ChannelAttributes[207];
FUNCTION_Type_t gCurrentFunction;
GUI_DisplayType_t gScreenToDisplay, gRequestDisplayScreen;
DTMF_ReplyState_t gDTMF_ReplyState;
BEEP_Type_t gBeepToPlay;
bool gUpdateDisplay, gCssBackgroundScan, gFlagPrepareTX, gWasFKeyPressed;
bool gMonitor, gPttIsPressed, gSetting_KILLED, gFlagResetVfos;
bool g_CxCSS_TAIL_Found, g_CDCSS_Lost, g_CTCSS_Lost;
bool g_SquelchLost;
uint8_t gCDCSSCodeType, gUpdateStatus, gBackup_CROSS_BAND_RX_TX;
uint8_t gShowChPrefix;
uint8_t gInputBoxIndex, gKeyInputCountdown, gRequestSaveChannel, gRTTECountdown_10ms;
char gInputBox[8];
uint8_t gScanDelay_10ms;
int8_t gScanStateDir;
uint8_t gVfoConfigureMode;
volatile uint16_t gTxTimerCountdown_500ms;
const uint8_t scan_delay_10ms = 21;
static uint8_t memory[8192];
static unsigned saved, transmitStarts, scanStarts, standardReads;
static uint16_t r69 = 0x8000, r6a;
static char screen[7][24];
static unsigned nextLine, blits;
void _putchar(char c) { (void)c; }

void UI_DisplayClear(void) { memset(screen, 0, sizeof(screen)); nextLine = 0; }
void UI_PrintStringSmall(const char *s, uint8_t start, uint8_t end, uint8_t line)
{
    assert(!start && !end && line == nextLine++ && line < 7 && strlen(s) < sizeof(screen[0]));
    strcpy(screen[line], s);
}
void ST7565_BlitFullScreen(void) { assert(nextLine == 7); ++blits; }

void EEPROM_ReadBuffer(uint32_t a, void *p, uint8_t n)
{ assert(a + n <= sizeof(memory)); memcpy(p, memory + a, n); }
void EEPROM_WriteBuffer(uint32_t a, const void *p, uint8_t n)
{ assert(a + n <= sizeof(memory)); memcpy(memory + a, p, n); ++saved; }
bool RADIO_CheckValidChannel(uint16_t c, bool s, uint8_t l)
{ (void)s; (void)l; return c < 200 && gMR_ChannelAttributes[c].band < 7; }
FREQUENCY_Band_t FREQUENCY_GetBand(uint32_t f) { (void)f; return BAND6_400MHz; }
uint32_t FREQUENCY_RoundToStep(uint32_t f, uint16_t step) { (void)step; return f; }
void RADIO_SelectVfos(void)
{ gTxVfo = gRxVfo = gCurrentVfo = &gEeprom.VfoInfo[gEeprom.TX_VFO]; }
void RADIO_InitInfo(VFO_Info_t *v, uint8_t c, uint32_t f)
{
    *v = (VFO_Info_t){.CHANNEL_SAVE = c, .OUTPUT_POWER = OUTPUT_POWER_LOW,
        .STEP_SETTING = STEP_12_5kHz, .StepFrequency = 1250, .Band = BAND6_400MHz};
    v->freq_config_RX.Frequency = v->freq_config_TX.Frequency = f;
    v->pRX = &v->freq_config_RX;
    v->pTX = &v->freq_config_TX;
}
void RADIO_ConfigureChannel(unsigned int vfo, unsigned int mode)
{
    assert(mode == VFO_CONFIGURE_RELOAD);
    RADIO_InitInfo(&gEeprom.VfoInfo[vfo], gEeprom.ScreenChannel[vfo], 43350000);
}
void RADIO_SetupRegisters(bool fg) { if (fg) gCurrentFunction = FUNCTION_FOREGROUND; }
void RADIO_PrepareTX(void)
{
    if (RAW_TxBlock()) return;
    ++transmitStarts;
    gRawTransmitting = true;
    gCurrentFunction = FUNCTION_TRANSMIT;
}
void BK4819_StopScan(void) {}
void BK4819_SetScanFrequency(uint32_t f) { assert(f == 43350000); ++scanStarts; }
void BK4819_PickRXFilterPathBasedOnFrequency(uint32_t f) { (void)f; }
void BK4819_SetupPowerAmplifier(uint8_t p, uint32_t f) { assert(!p && !f); }
void BK4819_ToggleGpioOut(BK4819_GPIO_PIN_t p, bool on) { (void)p; assert(!on); }
void BK4819_EnableFrequencyScan(void) {}
void BK4819_DisableFrequencyScan(void) {}
void BK4819_Disable(void) {}
uint16_t BK4819_ReadRegister(BK4819_REGISTER_t r)
{ assert(r == BK4819_REG_69 || r == BK4819_REG_6A); return r == BK4819_REG_69 ? r69 : r6a; }
bool BK4819_GetFrequencyScanResult(uint32_t *f) { (void)f; return false; }
BK4819_CssScanResult_t BK4819_GetCxCSSScanResult(uint32_t *d, uint16_t *c)
{ (void)c; ++standardReads; *d = 0x123456; return BK4819_CSS_RESULT_CDCSS; }
uint8_t DCS_GetCdcssCode(uint32_t w) { assert(w == 0x123456); return 20; }
uint8_t DCS_GetCtcssCode(int c) { (void)c; return 0xff; }
void DTMF_clear_RX(void) {}
void MENU_CssScanFound(void) {}
void GENERIC_Key_PTT(bool p) { (void)p; }
void GUI_SelectNextDisplay(GUI_DisplayType_t s) { gScreenToDisplay = s; }
void INPUTBOX_Append(KEY_Code_t k) { gInputBox[gInputBoxIndex++] = k; }
int32_t NUMBER_AddWithWraparound(int32_t value, int32_t add, int32_t lo, int32_t hi)
{
    value += add;
    return value > hi ? lo : value < lo ? hi : value;
}

static void key(KEY_Code_t k)
{
    SCANNER_ProcessKeys(k, true, false);
    SCANNER_ProcessKeys(k, false, false);
}
int main(void)
{
    memset(memory, 0xff, sizeof(memory));
    memset(gMR_ChannelAttributes, 0xff, sizeof(gMR_ChannelAttributes));
    gEeprom.ScreenChannel[0] = gEeprom.ScreenChannel[1] = 0;
    RADIO_SelectVfos();
    RADIO_InitInfo(gTxVfo, 0, 43350000);
    gScreenToDisplay = DISPLAY_SCANNER;
    SCANNER_Start(true);
    gScanDelay_10ms = 0;
    SCANNER_TimeSlice10ms();
    assert(standardReads == 1 && gScanCssState == SCAN_CSS_STATE_FOUND);
    assert(!gDcsLearn.active && gScanCssResultType == CODE_TYPE_DIGITAL && !transmitStarts);
    key(KEY_F);
    assert(gDcsLearn.active && !gDcsLearn.locked && !saved && !transmitStarts);
    RAW_Display();
    assert(!strcmp(screen[0], "RAW LEARN") && !strcmp(screen[1], "F:433.50000"));
    assert(!strcmp(screen[4], "WAIT / NO TX") && !strcmp(screen[6], "*RST #:STD EXIT"));
    gPttIsPressed = true;
    key(KEY_PTT);
    assert(!transmitStarts);
    const unsigned before = scanStarts;
    r69 = 0x8000; r6a = 0;
    for (unsigned i = 0; i < 499; ++i) SCANNER_TimeSlice10ms();
    assert(!gDcsLearn.used && scanStarts == before);
    for (unsigned i = 0; i < 22; ++i) SCANNER_TimeSlice10ms();
    assert(!gDcsLearn.used && scanStarts > before); /* Timed restart, no fake report. */
    r69 = 0x4163; r6a = 0x7a5;
    for (unsigned i = 0; i < 5; ++i) {
        gScanDelay_10ms = 0;
        SCANNER_TimeSlice10ms();
    }
    assert(gDcsLearn.used == 5);
    RAW_Display();
    assert(!strcmp(screen[2], "CODE:1637A5 24b") && !strcmp(screen[3], "HIT:5/5"));
    assert(!strcmp(screen[4], "MENU:LOCK"));
    key(KEY_MENU);
    assert(gDcsLearn.locked && !saved && !transmitStarts);
    RAW_Display();
    assert(!strcmp(screen[0], "RAW LOCKED") && !strcmp(screen[4], "PTT:TEST MENU:SAVE"));
    key(KEY_PTT);
    assert(transmitStarts == 1 && !gRawTransmitting && gDcsLearn.locked);
    key(KEY_MENU); /* Select */
    key(KEY_MENU); /* Confirm prompt */
    assert(!saved);
    RAW_Display();
    assert(!strcmp(screen[4], "SAVE? CH:001 FREE") && !strcmp(screen[6], "EXIT:CANCEL"));
    key(KEY_EXIT); /* Cancel without EEPROM write. */
    assert(!saved && gDcsLearn.locked);
    key(KEY_MENU);
    key(KEY_MENU);
    key(KEY_MENU); /* Explicit save */
    assert(saved && !gDcsLearn.active && gRequestDisplayScreen == DISPLAY_MAIN);
    VFO_Info_t loaded = {0};
    loaded.freq_config_RX.Frequency = 43350000;
    loaded.freq_config_TX.CodeType = memory[10] >> 4;
    RAW_LoadChannel(0, &loaded);
    assert(loaded.RawCode && loaded.RawFrequency == 43350000);
    uint8_t snapshot[8192];
    memcpy(snapshot, memory, sizeof(memory));
    SCANNER_Start(true);
    key(KEY_F);
    assert(gDcsLearn.active);
    key(KEY_STAR);
    assert(gDcsLearn.active && !gDcsLearn.used && !gDcsLearn.locked);
    key(KEY_EXIT);
    assert(!gDcsLearn.active && !memcmp(snapshot, memory, sizeof(memory)));
    assert(blits == 4);
    puts("PASS: actual stock scanner + RAW integration: standard scan retained, manual # entry, timeout/rearm,");
    puts("      MENU lock/no TX, PTT/release, save selection/confirmation/cancel, reloadable record and unsaved exit.");
}
