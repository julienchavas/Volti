#pragma once

#include "sdkconfig.h"
#include "esp_adc/adc_oneshot.h"

// =============================================================================
// Device Identity & Feature Toggles
// =============================================================================
#define A2DP_DSP_DEVICE_NAME            "Volti"

// Hardware PCB revision:
//   1 = Volti_Proto (initial WROVER-IE board: BASS=IO13, no power latch/amp switch)
//   2 = Volti_Core V2 (WROOM-32UE + modular extensions: BASS=IO34, BTN_SRC=IO13,
//       PWR_HOLD=IO4, PWR_BTN_SENSE=IO21, AMP_EN=IO19)
//   3 = Volti_Core V2.2 (internal VIN_OK from 5V_BUCK -> GPIO33; ES8388 OUT1=amp, OUT2=Ext_Audio)
#ifndef BOARD_VOLTI_REV
#define BOARD_VOLTI_REV                 1
#endif

#define A2DP_DSP_ENABLE_BLE_GATT        1
#define A2DP_DSP_ENABLE_POTS            1
#if BOARD_VOLTI_REV >= 2
#define A2DP_DSP_ENABLE_SOURCE_BTN      1
#else
#define A2DP_DSP_ENABLE_SOURCE_BTN      0
#endif
#define A2DP_DSP_ENABLE_MASTER_VOL_POT  0

// System feedback sounds (boot, shutdown, BT connect/disconnect/pairing)
#define A2DP_DSP_ENABLE_SYSTEM_SOUNDS   1
#define BOARD_SYSTEM_SOUND_DEFAULT_VOL  50     // 0..100 % (100% = -12 dBFS, 50% = -18 dBFS)
#define BOARD_SYSTEM_SOUND_TASK_STACK   2560

// 1 = potentiometers soldered on PCB (protected by soft-takeover at boot).
// Can still be toggled at runtime via "pots 0|1" + "save" in Serial/BLE.
#if defined(CONFIG_IDF_TARGET_ESP32) && BOARD_VOLTI_REV >= 2
#define A2DP_DSP_POTS_DEFAULT_ACTIVE    0
#else
#define A2DP_DSP_POTS_DEFAULT_ACTIVE    1
#endif

// Auto-save to NVS this long after the last change (0 = disabled, manual "save" only).
// Debounced so slider drags / pot turns cause a single flash write.
#define A2DP_DSP_AUTOSAVE_DELAY_MS      5000

// Addressable WS2812B LED strip (RMT TX on Core 0, audio-reactive via DSP atomics)
#define A2DP_DSP_ENABLE_LED             1
#define BOARD_LED_MAX_COUNT             120
#define BOARD_LED_DEFAULT_COUNT         24
#define BOARD_LED_DEFAULT_BRIGHTNESS    30
#define BOARD_LED_TASK_CORE             0
#define BOARD_LED_TASK_STACK            3072

// DMX512-A master TX output (UART -> RS-485 transceiver, shares Core 0 LedCtrl task)
#define A2DP_DSP_ENABLE_DMX             1
#define BOARD_DMX_MAX_FIXTURES          12
#define BOARD_DMX_MIN_SLOTS             24
#define BOARD_DMX_DEFAULT_BRIGHTNESS    80

// Battery voltage sense defaults (Volti_Core V2.2: VIN_PROT -> R_VIN_TOP / R_VIN_BOT -> GPIO33)
#define BOARD_VBAT_R_TOP_DEFAULT_KOHM   470    // 0603 default (2S..13S up to 54.6 V)
#define BOARD_VBAT_R_BOT_KOHM           22     // 0603 fixed bottom resistor
#define BOARD_VBAT_VIN_PRESENT_PIN_MV   150    // >= 150 mV on ADC pin => VIN present (vs 0 V USB)
#define BOARD_PWR_SHORT_MIN_MS          50     // Short press min duration (battery LED gauge)
#define BOARD_PWR_SHORT_MAX_MS          1000   // Short press max duration (< 2000 ms shutdown)

// =============================================================================
// Codec Selection (ES8388 by default; PCM I2S selectable)
// =============================================================================
#define BOARD_CODEC_ES8388              1
#define BOARD_CODEC_PCM_I2S             2

// Select active audio codec backend:
#define BOARD_CODEC_TYPE                BOARD_CODEC_ES8388

// Used only when BOARD_CODEC_TYPE == BOARD_CODEC_PCM_I2S:
//   1 = PCM5102A DAC + PCM1808 ADC (full-duplex RXTX, requires MCLK)
//   0 = PCM5102A DAC only (TX_MODE, no MCLK, AUX input disabled)
#define BOARD_PCM_ENABLE_ADC            1

#define BOARD_HAS_ANALOG_INPUT \
    ((BOARD_CODEC_TYPE == BOARD_CODEC_ES8388) || (BOARD_PCM_ENABLE_ADC != 0))

// =============================================================================
// ES8388 Default Configuration (used on first boot before NVS save)
// =============================================================================
#define BOARD_ES8388_I2C_PORT           0
#define BOARD_ES8388_I2C_FREQ_HZ        100000
#define BOARD_ES8388_I2C_ADDR           0x10   // 7-bit I2C addr (CE=LOW -> 0x10, CE=HIGH -> 0x11)
#define BOARD_ES8388_I2C_ADDR_ALT       0x11   // Fallback address if CE=HIGH

#define BOARD_ES8388_DEFAULT_IN         0      // 0=lin1, 1=lin2, 2=diff1, 3=diff2
#define BOARD_ES8388_DEFAULT_PGA        0      // 0..24 dB (steps of 3 dB)
#if defined(CONFIG_IDF_TARGET_ESP32) && BOARD_VOLTI_REV >= 3
#define BOARD_ES8388_DEFAULT_OUT        0      // 0=both (OUT1=amp, OUT2=Ext_Audio)
#else
#define BOARD_ES8388_DEFAULT_OUT        1      // 0=both (OUT1+OUT2), 1=out1, 2=out2 (Volti_MB wires LOUT1/ROUT1)
#endif
#define BOARD_ES8388_DEFAULT_VOL        85     // 0..100 % (~0 dB analog gain at 85%)
#define BOARD_ES8388_DEFAULT_MUTE       0      // 0=unmuted, 1=muted
#define BOARD_ES8388_DEFAULT_MICBIAS    0      // 0=off (line-in), 1=on (electret mic)

// =============================================================================
// Audio Stream Defaults
// =============================================================================
#define BOARD_AUDIO_SAMPLE_RATE         44100
#define BOARD_AUDIO_CHANNELS            2
#define BOARD_AUDIO_BITS_PER_SAMPLE     16

// Core assignment: Bluedroid runs on Core 0, Audio/Faust DSP task runs on Core 1
#define BOARD_AUDIO_DSP_TASK_CORE       1
#define BOARD_AUDIO_I2S_TASK_STACK      8192
#define BOARD_AUDIO_AUX_TASK_STACK      6144
#define BOARD_AUDIO_I2S_RINGBUF_BYTES   (24 * 1024)   // 139 ms; 32 KB left the heap at 4.6 KB min with music + BLE

// =============================================================================
// Target-Specific Hardware Pinout (Full-Duplex I2S + I2C + ADC1 + Source Btn)
// =============================================================================
#if defined(CONFIG_IDF_TARGET_ESP32)

// I2S Full-Duplex (Volti_MB ES8388 pinout)
// Note: On classic ESP32, hardware MCLK is only supported on GPIO0 / GPIO1 / GPIO3.
// Use a 33-100 Ohm series resistor on GPIO0 -> MCLK so boot strapping isn't loaded.
#define BOARD_I2S_PORT                  0
#if BOARD_HAS_ANALOG_INPUT
#define BOARD_I2S_MCLK_GPIO             0
#else
#define BOARD_I2S_MCLK_GPIO             -1
#endif
#define BOARD_I2S_BCK_GPIO              5
#define BOARD_I2S_WS_GPIO               25
#define BOARD_I2S_DOUT_GPIO             26     // ESP32 TX -> ES8388 DSDIN
#define BOARD_I2S_DIN_GPIO              35     // ES8388 ASDOUT -> ESP32 RX (input-only)

// I2C Control Bus for ES8388 (Volti_MB)
#define BOARD_I2C_SDA_GPIO              18
#define BOARD_I2C_SCL_GPIO              23

#if BOARD_VOLTI_REV >= 2
// Volti_Core V2: IO13 is free for physical source button; BASS moves to IO34 (ADC1_CH6)
#define BOARD_SOURCE_BTN_GPIO           13

// Potentiometers (10k Ohm) all on ADC1 (no ADC2 contention)
#define BOARD_POT_EQ_BASS_UNIT          ADC_UNIT_1
#define BOARD_POT_CH_EQ_BASS            ADC_CHANNEL_6   // GPIO34 - Graves (120 Hz)
#else
// Optional physical push-button to cycle source (-1 = disabled; GPIO13 used by BASS pot on Volti_MB)
#define BOARD_SOURCE_BTN_GPIO           -1

// Potentiometers (10k Ohm) per-pot unit + channel (ADC2 works with BT since Wi-Fi is disabled)
#define BOARD_POT_EQ_BASS_UNIT          ADC_UNIT_2
#define BOARD_POT_CH_EQ_BASS            ADC_CHANNEL_4   // GPIO13 - Graves (120 Hz)
#endif
#define BOARD_POT_EQ_MID_UNIT           ADC_UNIT_1
#define BOARD_POT_CH_EQ_MID             ADC_CHANNEL_3   // GPIO39 (SENSOR_VN) - Médiums (1 kHz)
#define BOARD_POT_EQ_TREBLE_UNIT        ADC_UNIT_1
#define BOARD_POT_CH_EQ_TREBLE          ADC_CHANNEL_0   // GPIO36 (SENSOR_VP) - Aigus (6.5 kHz)
#define BOARD_POT_MASTER_VOL_UNIT       ADC_UNIT_1
#define BOARD_POT_CH_MASTER_VOL         ADC_CHANNEL_5   // GPIO33 - Volume général (when enabled)

// Battery/VIN_PROT sense divider (470k/22k + 100nF -> GPIO33 / ADC1_CH5) on Volti_Core V2.2.
#if BOARD_VOLTI_REV >= 3
#define BOARD_VIN_OK_GPIO               33
#define BOARD_HAS_VBAT_ADC              1
#define BOARD_VIN_OK_ADC_UNIT           ADC_UNIT_1
#define BOARD_VIN_OK_ADC_CH             ADC_CHANNEL_5   // GPIO33 -> ADC1_CH5
#if A2DP_DSP_ENABLE_MASTER_VOL_POT
#error "GPIO33 (ADC1_CH5) is used by VIN_OK/VBAT on BOARD_VOLTI_REV >= 3; disable A2DP_DSP_ENABLE_MASTER_VOL_POT"
#endif
// I2S1 mono line output retired on V2.2 (Ext_Audio now uses ES8388 OUT2 summed to mono).
#ifndef A2DP_DSP_ENABLE_LINE_OUT
#define A2DP_DSP_ENABLE_LINE_OUT        0
#endif
#if A2DP_DSP_ENABLE_LINE_OUT
#define BOARD_LINE_OUT_DOUT_GPIO        22
#endif
#else
#define BOARD_VIN_OK_GPIO               -1
#define BOARD_HAS_VBAT_ADC              0
#define A2DP_DSP_ENABLE_LINE_OUT        0
#endif

// Soft-latch PC power button + High-Side Amplifier Switch (Volti_Core V2)
#if BOARD_VOLTI_REV >= 2
#define A2DP_DSP_ENABLE_POWER_CTRL      1
#define BOARD_PWR_HOLD_GPIO             4
#define BOARD_PWR_BTN_SENSE_GPIO        21
#define BOARD_AMP_EN_GPIO               19
#define BOARD_PWR_OFF_HOLD_MS           2000
#define BOARD_AMP_UNMUTE_DELAY_MS       300
#else
#define A2DP_DSP_ENABLE_POWER_CTRL      0
#define BOARD_PWR_HOLD_GPIO             -1
#define BOARD_PWR_BTN_SENSE_GPIO        -1
#define BOARD_AMP_EN_GPIO               -1
#define BOARD_PWR_OFF_HOLD_MS           2000
#define BOARD_AMP_UNMUTE_DELAY_MS       300
#endif

// WS2812B addressable LED strip data output (free non-strapping GPIO on Volti_MB;
// use a 3.3V->5V level shifter e.g. 74AHCT1G125 + 330 Ohm series resistor)
#define BOARD_LED_GPIO                  27

// DMX512 RS-485 TX output (free non-strapping GPIO on Volti_MB;
// connect to isolated RS-485 transceiver e.g. ADM2587E / SP3485 TXD)
#define BOARD_DMX_UART_PORT             2
#define BOARD_DMX_TX_GPIO               32
#define BOARD_DMX_DE_GPIO               -1

#elif defined(CONFIG_IDF_TARGET_ESP32S31)

// Placeholder pinout for ESP32-S31 (adjust to your specific devboard/PCB routing)
#define BOARD_I2S_PORT                  0
#if BOARD_HAS_ANALOG_INPUT
#define BOARD_I2S_MCLK_GPIO             5
#else
#define BOARD_I2S_MCLK_GPIO             -1
#endif
#define BOARD_I2S_BCK_GPIO              6
#define BOARD_I2S_WS_GPIO               7
#define BOARD_I2S_DOUT_GPIO             8
#define BOARD_I2S_DIN_GPIO              9

#define BOARD_I2C_SDA_GPIO              10
#define BOARD_I2C_SCL_GPIO              11
#define BOARD_SOURCE_BTN_GPIO           12

// Verify ADC1 channel-to-GPIO mapping for your ESP32-S31 module datasheet
#define BOARD_POT_EQ_BASS_UNIT          ADC_UNIT_1
#define BOARD_POT_CH_EQ_BASS            ADC_CHANNEL_0   // Graves (120 Hz)
#define BOARD_POT_EQ_MID_UNIT           ADC_UNIT_1
#define BOARD_POT_CH_EQ_MID             ADC_CHANNEL_1   // Médiums (1 kHz)
#define BOARD_POT_EQ_TREBLE_UNIT        ADC_UNIT_1
#define BOARD_POT_CH_EQ_TREBLE          ADC_CHANNEL_2   // Aigus (6.5 kHz)
#define BOARD_POT_MASTER_VOL_UNIT       ADC_UNIT_1
#define BOARD_POT_CH_MASTER_VOL         ADC_CHANNEL_3   // Volume général

#define BOARD_LED_GPIO                  13

#define BOARD_VIN_OK_GPIO               -1
#define BOARD_HAS_VBAT_ADC              0
#define A2DP_DSP_ENABLE_LINE_OUT        0
#define BOARD_DMX_UART_PORT             1
#define BOARD_DMX_TX_GPIO               14
#define BOARD_DMX_DE_GPIO               -1

#define A2DP_DSP_ENABLE_POWER_CTRL      0
#define BOARD_PWR_HOLD_GPIO             -1
#define BOARD_PWR_BTN_SENSE_GPIO        -1
#define BOARD_AMP_EN_GPIO               -1
#define BOARD_PWR_OFF_HOLD_MS           2000
#define BOARD_AMP_UNMUTE_DELAY_MS       300

#else
#error "Unsupported IDF target: Classic A2DP requires ESP32 or ESP32-S31."
#endif
