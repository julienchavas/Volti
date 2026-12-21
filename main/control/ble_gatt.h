#pragma once

#include <cstdint>

#include "led/led_types.h"

namespace a2dp_dsp {

class ParameterManager;

// Custom 128-bit UUIDs (must match tools/web_tuner.html)
// Service: a2d00001-5a3c-4f2e-9b10-1234567890ab
// CMD:     a2d00002-5a3c-4f2e-9b10-1234567890ab (Write / Write No Rsp)
// STATE:   a2d00003-5a3c-4f2e-9b10-1234567890ab (Read / Notify)
// CAL:     a2d00004-5a3c-4f2e-9b10-1234567890ab (Read, REW calibration PEQ JSON)
// PEQ:     a2d00005-5a3c-4f2e-9b10-1234567890ab (Read, user 15-band PEQ JSON)
// MEDIA:   a2d00006-5a3c-4f2e-9b10-1234567890ab (Read / Notify, AVRCP track JSON)
// REPLY:   a2d00007-5a3c-4f2e-9b10-1234567890ab (Read / Notify, command replies:
//          "<ack_id>,<reply_id>,<ok>,<part>,<count>\n<text>"; CMD accepts "#<id> <cmd>")
// LED:     a2d00008-5a3c-4f2e-9b10-1234567890ab (Read / Notify, WS2812B LED JSON)
// DMX:     a2d00009-5a3c-4f2e-9b10-1234567890ab (Read / Notify, DMX512-A config & fixtures JSON)
// METER:   a2d0000b-5a3c-4f2e-9b10-1234567890ab (Read / Notify, live DSP meters JSON
//          {"l","r","b","m","h","lim"} 0..255, 10 Hz only while subscribed)
// BAT:     a2d0000c-5a3c-4f2e-9b10-1234567890ab (Read / Notify, battery state & config JSON)

class BleGattServer {
public:
    explicit BleGattServer(ParameterManager& params);
    ~BleGattServer() = default;

    bool begin(const char* device_name = nullptr);
    void setDeviceName(const char* name);
    void notifyStateChanged();
    void notifyMediaChanged();
    void notifyLedChanged();
    void notifyDmxChanged();
    void notifyBatteryChanged();

    using MeterSource = LedAudioMetrics (*)(void* ctx);
    /// Live meter values (same metrics as the LED VU); set before begin().
    void setMeterSource(MeterSource fn, void* ctx);

private:
    ParameterManager& params_;
};

} // namespace a2dp_dsp
