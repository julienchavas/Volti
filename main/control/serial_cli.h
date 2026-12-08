#pragma once

namespace a2dp_dsp {

class ParameterManager;

class SerialCli {
public:
    explicit SerialCli(ParameterManager& params);
    ~SerialCli() = default;

    bool begin();

private:
    static void taskEntry(void* arg);
    void taskLoop();

    ParameterManager& params_;
};

} // namespace a2dp_dsp
