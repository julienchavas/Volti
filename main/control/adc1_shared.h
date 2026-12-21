#pragma once

#include <cstdint>

#include "esp_adc/adc_oneshot.h"

namespace a2dp_dsp::adc1_shared {

/// Lazily initializes the single shared ADC_UNIT_1 oneshot handle and calibration (mutex-protected).
bool ensureUnit();

/// Configures a channel on the shared ADC_UNIT_1 unit.
bool configChannel(adc_channel_t ch, adc_atten_t atten = ADC_ATTEN_DB_12);

/// Reads a single raw sample from a configured ADC_UNIT_1 channel.
bool readRaw(adc_channel_t ch, int& out_raw);

/// Reads multiple samples (trimmed mean when samples >= 4) and converts to millivolts.
bool readMillivolts(adc_channel_t ch, int& out_mv, uint8_t samples = 16);

} // namespace a2dp_dsp::adc1_shared
