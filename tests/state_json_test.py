#!/usr/bin/env python3
"""Exercise the actual firmware state serializer on a host without FreeRTOS."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HEADER = (ROOT / "main/params/dsp_params.h").read_text()
SOURCE = (ROOT / "main/params/dsp_params.cpp").read_text()
CODEC = (ROOT / "main/audio/es8388_driver.h").read_text()


def section(source, start, end):
    return source[source.index(start):source.index(end, source.index(start))]


# Use the production descriptors, types and method verbatim, substituting only
# the semaphore and state owner to avoid linking the ESP-IDF stack.
harness = """
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
using namespace std;
""" + section(HEADER, "enum class ParamId", "class ParameterManager") + section(
    CODEC, "struct CodecConfig", "/// Pure register"
) + section(SOURCE, "const ParamDesc kDescriptors", "struct PresetEntry") + """
constexpr int pdTRUE = 1;
constexpr int portMAX_DELAY = 0;
int xSemaphoreTake(int, int) { return pdTRUE; }
void xSemaphoreGive(int) {}
const char* backendCodecTag() { return "es8388"; }

struct ParameterManager {
    int mutex_ = 0;
    float values_[kParamCount] = {};
    bool pots_enabled_ = true;
    AudioSourceMode source_mode_ = AudioSourceMode::Mix;
    CodecConfig codec_cfg_;
    char device_name_[kMaxDeviceNameLen+1] = "Volti";
    ActiveAudioSource (*active_src_fn_)(void*) = nullptr;
    void* active_src_ctx_ = nullptr;
    string toJson() const;
};
""" + section(
    SOURCE, "std::string ParameterManager::toJson()", "std::string ParameterManager::toTable()"
) + """
int main() {
    ParameterManager p;
    for (size_t i = 0; i < kParamCount; ++i) {
        p.values_[i] = kDescriptors[i].default_val;
    }
    cout << p.toJson() << endl;
    strcpy(p.device_name_, "abcdefghijklmnopqrstuvwx");
    p.codec_cfg_ = {3, 24, 2, 100, true, true};
    // Independently find the longest legal representation of each parameter.
    // The combination maximizes the historical payload length.
    for (size_t i = 0; i < kParamCount; ++i) {
        const auto& d = kDescriptors[i];
        size_t longest = 0;
        // The CLI accepts arbitrary values within the range, so cover every
        // possible hundredth, including values between UI step increments.
        const bool binary = d.id == ParamId::Bypass || d.id == ParamId::Comfort ||
                            d.id == ParamId::MicHpf;
        const float increment = binary ? 1.f : 0.01f;
        const int steps = lround((d.max_val - d.min_val) / increment);
        for (int step = 0; step <= steps; ++step) {
            float v = d.min_val + step * increment;
            char buf[24];
            snprintf(buf, sizeof(buf), "%.2f", double(v));
            string repr(buf);
            while (repr.back() == '0') repr.pop_back();
            if (repr.back() == '.') repr.pop_back();
            if (repr.size() > longest) {
                longest = repr.size();
                p.values_[i] = v;
            }
        }
        printf("%.2f%c", double(p.values_[i]), i + 1 == kParamCount ? '\\n' : ' ');
    }
    cout << p.toJson() << endl;
}
"""

with tempfile.TemporaryDirectory() as tmp:
    cpp = Path(tmp) / "state.cpp"
    binary = Path(tmp) / "state"
    cpp.write_text(harness)
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    str(cpp), "-o", str(binary)], check=True)
    default, expected, compact = subprocess.check_output([binary], text=True).splitlines()

legacy = json.loads(default)
v2 = json.loads(compact)
assert isinstance(legacy["p"], dict) and "v" not in legacy
assert len(legacy["p"]) == 25 and len(legacy["x"]) == 7
assert v2["v"] == 2 and len(v2["p"]) == 25
assert v2["p"] + v2["x"] == list(map(float, expected.split()))
assert v2["name"] == "abcdefghijklmnopqrstuvwx"
assert v2["c"] == {"in": 3, "pga": 24, "out": 2, "vol": 100, "m": 1, "mb": 1}
assert len(default.encode()) <= 509 and len(compact.encode()) <= 509
print(f"State JSON: historical {len(default.encode())} bytes; compact maximum {len(compact.encode())} bytes")
