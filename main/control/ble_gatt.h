#pragma once

#include <cstdint>

namespace a2dp_dsp {

class ParameterManager;

// Custom 128-bit UUIDs (must match tools/web_tuner.html)
// Service: a2d00001-5a3c-4f2e-9b10-1234567890ab
// CMD:     a2d00002-5a3c-4f2e-9b10-1234567890ab (Write / Write No Rsp)
// STATE:   a2d00003-5a3c-4f2e-9b10-1234567890ab (Read / Notify)

class BleGattServer {
public:
    explicit BleGattServer(ParameterManager& params);
    ~BleGattServer() = default;

    bool begin(const char* device_name = nullptr);
    void setDeviceName(const char* name);
    void notifyStateChanged();

private:
    ParameterManager& params_;
};

} // namespace a2dp_dsp
