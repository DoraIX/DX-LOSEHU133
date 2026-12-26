/* SPDX-License-Identifier: Apache-2.0 */
#include "app/raw_dcs.h"
#include "app/app.h"
#include "app/chFrScanner.h"
#include "app/dtmf.h"
#include "app/scanner.h"
#include "audio.h"
#include "driver/bk4819.h"
#include "driver/st7565.h"
#include "external/printf/printf.h"
#include "functions.h"
#include "helper/battery.h"
#include "misc.h"
#include "settings.h"
#include "ui/helper.h"
#include "ui/inputbox.h"
#include "ui/ui.h"

bool gRawTransmitting;
const char *gRawBlock;
static bool manualRequest;
static uint8_t saveState, saveChannel;

bool RAW_IsTarget(void)
{
    return gDcsLearn.active || (gCurrentVfo &&
        gCurrentVfo->freq_config_TX.CodeType == CODE_TYPE_RAW_DIGITAL);
}

const char *RAW_TxBlock(void)
{
    if (gSetting_KILLED) return "DISABLED";
    if (!gPttIsPressed || !manualRequest) return "MANUAL PTT";
    if (gRawTransmitting) return "TX ACTIVE";
    if (gScanStateDir != SCAN_OFF || gCssBackgroundScan) return "SCANNING";
    if (gCurrentVfo != gTxVfo) return "VFO";
    if (gEeprom.DUAL_WATCH) return "DUAL WATCH";
    if (gEeprom.CROSS_BAND_RX_TX) return "CROSSBAND";
    if (gCurrentVfo->Modulation != MODULATION_FM) return "NOT FM";
    if (gCurrentVfo->FrequencyReverse) return "REVERSE";
    if (gCurrentVfo->TX_OFFSET_FREQUENCY_DIRECTION ||
        gCurrentVfo->pTX->Frequency != gCurrentVfo->pRX->Frequency) return "OFFSET";
    if (gCurrentVfo->SCRAMBLING_TYPE || gCurrentVfo->Compander) return "SCR/COMP";
    if (gDcsLearn.active) {
        if (!gDcsLearn.locked || saveState || gScreenToDisplay != DISPLAY_SCANNER)
            return "LOCK FIRST";
        if (!gDcsLearn.bestKey ||
            DCS_LearnKey(gDcsLearn.lockedKey) != gDcsLearn.bestKey) return "RAW DATA";
        if (gEeprom.TX_VFO != gDcsLearn.vfo ||
            gCurrentVfo->pTX->Frequency != gDcsLearn.frequency) return "FREQ/VFO";
    } else {
        if (gScreenToDisplay != DISPLAY_MAIN) return "MAIN SCREEN";
        if (!IS_MR_CHANNEL(gCurrentVfo->CHANNEL_SAVE) ||
            gCurrentVfo->freq_config_RX.CodeType != CODE_TYPE_OFF ||
            gCurrentVfo->RawFrequency != gCurrentVfo->pTX->Frequency ||
            !DCS_LearnKey(gCurrentVfo->RawCode)) return "RAW DATA";
    }
    return NULL;
}

void RAW_StopTx(void)
{
    /* Hard de-key before any UI or receiver reconfiguration. */
    BK4819_SetupPowerAmplifier(0, 0);
    BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE, false);
    gRawTransmitting = false;
    gTxTimerCountdown_500ms = 0;
    gRTTECountdown_10ms = 0;
    gFlagPrepareTX = false;
    gDTMF_ReplyState = DTMF_REPLY_NONE;
    gKeyInputCountdown = 0;
    RADIO_SetupRegisters(true);
    gUpdateDisplay = true;
    gUpdateStatus = true;
}

void RAW_Clear(void)
{
    if (!gDcsLearn.active) return;
    if (gRawTransmitting) RAW_StopTx();
    DCS_LearnClear(&gDcsLearn);
    saveState = 0;
    gRawBlock = NULL;
    manualRequest = false;
    gInputBoxIndex = 0;
}

__attribute__((noinline)) void RAW_Start(void)
{
    if (gCurrentFunction == FUNCTION_TRANSMIT) return;
    /* Restore actual channel settings: stock SCANNER_Start initialized a
     * scratch VFO and must not silently erase real FM/offset/busy protections.
     */
    BK4819_StopScan();
    RADIO_ConfigureChannel(gEeprom.TX_VFO, VFO_CONFIGURE_RELOAD);
    RADIO_SelectVfos();
    DCS_LearnReset(&gDcsLearn, gRxVfo->pRX->Frequency, gEeprom.TX_VFO);
    saveState = 0;
    gRawBlock = NULL;
    gCssBackgroundScan = false;
    gScanUseCssResult = false;
    gScanCssState = SCAN_CSS_STATE_SCANNING;
    gScanFrequency = gDcsLearn.frequency;
    gFlagPrepareTX = false;
    gWasFKeyPressed = false;
    gMonitor = false;
    gInputBoxIndex = 0;
    gDTMF_ReplyState = DTMF_REPLY_NONE;
    gKeyInputCountdown = 0;
    RADIO_SetupRegisters(true);
    BK4819_PickRXFilterPathBasedOnFrequency(gScanFrequency);
    BK4819_SetScanFrequency(gScanFrequency);
    gScanDelay_10ms = scan_delay_10ms;
    gUpdateDisplay = true;
    gUpdateStatus = true;
}

void RAW_ManualPTT(bool pressed)
{
    if (!pressed) {
        if (gRawTransmitting) RAW_StopTx();
    } else if (!gRawTransmitting) {
        manualRequest = true;
        RADIO_PrepareTX();
        manualRequest = false;
    }
}

__attribute__((noinline)) void RAW_ProcessKeys(KEY_Code_t key, bool pressed, bool held)
{
    if (key == KEY_PTT) {
        if (!held) RAW_ManualPTT(pressed);
        return;
    }
    if (!pressed || held || gRawTransmitting) return;
    if (!gDcsLearn.active) return;
    if (key == KEY_EXIT && saveState) {
        saveState = 0;
    } else if (key == KEY_EXIT) {
        SCANNER_Stop();
        gRequestDisplayScreen = DISPLAY_MAIN;
    } else if (key == KEY_F) {
        RAW_Clear();
        RADIO_ConfigureChannel(0, VFO_CONFIGURE_RELOAD);
        RADIO_ConfigureChannel(1, VFO_CONFIGURE_RELOAD);
        RADIO_SelectVfos();
        SCANNER_Start(true);
    } else if (key == KEY_STAR) {
        RAW_Start();
    } else if (key == KEY_MENU) {
        if (!gDcsLearn.locked) {
            if (DCS_LearnLock(&gDcsLearn)) {
                BK4819_StopScan();
                gScanCssState = SCAN_CSS_STATE_FOUND;
                RADIO_SetupRegisters(true);
            }
        } else if (saveState == 0) {
            saveChannel = gEeprom.MrChannel[gEeprom.TX_VFO];
            if (!IS_MR_CHANNEL(saveChannel)) saveChannel = 0;
            saveState = 1;
        } else if (saveState == 1) {
            saveState = 2; /* Always confirm, including overwrite. */
        } else {
            /* Serialize only channel settings, not the scratch VFO's pointers
             * and transient calibration/squelch state. Zero defaults mean FM,
             * LOW, no offset/reverse/scramble/compander/PTT-ID/RX tone.
             */
            VFO_Info_t copy = {
                .CHANNEL_BANDWIDTH = gTxVfo->CHANNEL_BANDWIDTH,
                .BUSY_CHANNEL_LOCK = gTxVfo->BUSY_CHANNEL_LOCK,
                .STEP_SETTING = gTxVfo->STEP_SETTING,
                .SCANLIST1_PARTICIPATION = gTxVfo->SCANLIST1_PARTICIPATION,
                .SCANLIST2_PARTICIPATION = gTxVfo->SCANLIST2_PARTICIPATION,
                .RawCode = gDcsLearn.lockedKey,
                .RawFrequency = gDcsLearn.frequency,
                .Band = gTxVfo->Band,
            };
            copy.freq_config_RX = (FREQ_Config_t){.Frequency = gDcsLearn.frequency};
            copy.freq_config_TX = copy.freq_config_RX;
            copy.freq_config_TX.CodeType = CODE_TYPE_RAW_DIGITAL;
            gRawBlock = NULL;
            SETTINGS_SaveChannel(saveChannel, gEeprom.TX_VFO, &copy, 2);
            RAW_LoadChannel(saveChannel, &copy);
            if (!gRawBlock && copy.RawCode == gDcsLearn.lockedKey) {
                gEeprom.ScreenChannel[gEeprom.TX_VFO] = saveChannel;
                gEeprom.MrChannel[gEeprom.TX_VFO] = saveChannel;
                SETTINGS_SaveVfoIndices();
                SCANNER_Stop();
                gRequestDisplayScreen = DISPLAY_MAIN;
            } else gRawBlock = "SAVE ERROR";
        }
    } else if (saveState == 1 && (key == KEY_UP || key == KEY_DOWN)) {
        saveChannel = NUMBER_AddWithWraparound(saveChannel, key == KEY_UP ? 1 : -1, 0, MR_CHANNEL_LAST);
    }
    gUpdateDisplay = true;
}

void RAW_TimeSlice10ms(void)
{
    if (!gDcsLearn.active || gDcsLearn.locked) return;
    DCS_LearnTick(&gDcsLearn);
    if (gScanDelay_10ms) { --gScanDelay_10ms; return; }
    const uint16_t r69 = BK4819_ReadRegister(BK4819_REG_69);
    const uint16_t r6a = BK4819_ReadRegister(BK4819_REG_6A);
    if (DCS_LearnObserve(&gDcsLearn, r69, r6a)) {
        BK4819_Disable();
        BK4819_SetScanFrequency(gScanFrequency);
        gDcsLearn.window10ms = 0;
        gScanDelay_10ms = scan_delay_10ms;
        gUpdateDisplay = true;
    }
}

__attribute__((noinline)) void RAW_Display(void)
{
    char text[4][24];
    const char *lines[7] = {
        gRawTransmitting ? "RAW TX LOW 10s" :
            gDcsLearn.locked ? "RAW LOCKED" : "RAW LEARN",
        text[0], text[1], text[2],
        saveState ? text[3] : gDcsLearn.locked ? "PTT:TEST MENU:SAVE" :
            DCS_LearnCanLock(&gDcsLearn) ? "MENU:LOCK" : "WAIT / NO TX",
        gRawBlock ? gRawBlock : saveState ? "UP/DN MENU:OK" : "RX:OFF / RAM",
        saveState ? "EXIT:CANCEL" : "*RST #:STD EXIT",
    };
    UI_DisplayClear();
    sprintf(text[0], "F:%u.%05u", gDcsLearn.frequency / 100000u, gDcsLearn.frequency % 100000u);
    const uint32_t code = gDcsLearn.locked ? gDcsLearn.lockedKey : gDcsLearn.bestKey;
    sprintf(text[1], "CODE:%06X %ub", code & 0xffffffu, (code & 0x1000000u) ? 24u : 23u);
    sprintf(text[2], "HIT:%u/%u", gDcsLearn.hits, gDcsLearn.used);
    if (saveState) {
        sprintf(text[3], "%s CH:%03u %s", saveState == 2 ? "SAVE?" : "SAVE", saveChannel + 1u,
            RADIO_CheckValidChannel(saveChannel, false, 0) ? "USED" : "FREE");
    }
    for (uint8_t line = 0; line < 7; ++line)
        UI_PrintStringSmall(lines[line], 0, 0, line);
    ST7565_BlitFullScreen();
}
