#pragma once

namespace a2dp_dsp {

class ParameterManager;

class PotController {
public:
    explicit PotController(ParameterManager& params);
    ~PotController() = default;

    bool begin();

private:
    static void taskEntry(void* arg);
    void taskLoop();

    ParameterManager& params_;
};

} // namespace a2dp_dsp
