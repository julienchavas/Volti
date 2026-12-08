#include "control/serial_cli.h"
#include "params/dsp_params.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace a2dp_dsp {

namespace {
const char* TAG = "SERIAL_CLI";
}

SerialCli::SerialCli(ParameterManager& params) : params_(params) {}

bool SerialCli::begin() {
    BaseType_t ok = xTaskCreatePinnedToCore(
        taskEntry, "SerialCli", 4096, this, tskIDLE_PRIORITY + 1, nullptr, 0);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to start SerialCli task");
        return false;
    }
    return true;
}

void SerialCli::taskEntry(void* arg) {
    static_cast<SerialCli*>(arg)->taskLoop();
}

void SerialCli::taskLoop() {
    char line[160];
    size_t pos = 0;

    std::printf("\n[A2DP-DSP] Serial CLI ready. Type 'help' for commands.\ndsp> ");
    std::fflush(stdout);

    for (;;) {
        int ch = std::fgetc(stdin);
        if (ch == EOF) {
            std::clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(25));
            continue;
        }

        if (ch == '\r' || ch == '\n') {
            std::printf("\n");
            line[pos] = '\0';
            if (pos > 0) {
                std::string reply;
                params_.executeCommand(line, reply);
                if (!reply.empty()) {
                    std::printf("%s\n", reply.c_str());
                }
                pos = 0;
            }
            std::printf("dsp> ");
            std::fflush(stdout);
        } else if (ch == '\b' || ch == 0x7F) {
            if (pos > 0) {
                --pos;
                std::printf("\b \b");
                std::fflush(stdout);
            }
        } else if (ch >= 0x20 && ch <= 0x7E) {
            if (pos < sizeof(line) - 1) {
                line[pos++] = static_cast<char>(ch);
                std::putchar(ch);
                std::fflush(stdout);
            }
        }
    }
}

} // namespace a2dp_dsp
