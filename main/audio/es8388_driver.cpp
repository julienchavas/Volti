#include "audio/es8388_driver.h"
#include "board_config.h"

#if BOARD_CODEC_TYPE == BOARD_CODEC_ES8388

#include <cstdio>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace a2dp_dsp {

namespace {
const char* TAG = "ES8388";
}

Es8388Driver::~Es8388Driver() {
    if (i2c_dev_) {
        i2c_master_bus_rm_device(static_cast<i2c_master_dev_handle_t>(i2c_dev_));
        i2c_dev_ = nullptr;
    }
    if (i2c_bus_) {
        i2c_del_master_bus(static_cast<i2c_master_bus_handle_t>(i2c_bus_));
        i2c_bus_ = nullptr;
    }
}

bool Es8388Driver::writeReg(uint8_t reg, uint8_t val) {
    if (!i2c_dev_) return false;
    const uint8_t payload[2] = {reg, val};
    esp_err_t err = i2c_master_transmit(
        static_cast<i2c_master_dev_handle_t>(i2c_dev_),
        payload, sizeof(payload), 50);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C write reg 0x%02X=0x%02X failed: %s",
                 reg, val, esp_err_to_name(err));
        return false;
    }
    return true;
}

bool Es8388Driver::readReg(uint8_t reg, uint8_t& val) {
    if (!i2c_dev_) return false;
    esp_err_t err = i2c_master_transmit_receive(
        static_cast<i2c_master_dev_handle_t>(i2c_dev_),
        &reg, 1, &val, 1, 50);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C read reg 0x%02X failed: %s",
                 reg, esp_err_to_name(err));
        return false;
    }
    return true;
}

bool Es8388Driver::dumpRegs(std::string& out) {
    if (!initialized_ || !i2c_dev_) {
        out = "ES8388 not initialized (I2C probe failed or codec disabled)";
        return false;
    }
    static constexpr uint8_t kRegs[] = {
        0x00, 0x01, 0x02, 0x03, 0x04,
        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D,
        0x17, 0x18, 0x19, 0x1A, 0x1B,
        0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B,
        0x2E, 0x2F, 0x30, 0x31,
    };
    char line[64];
    std::snprintf(line, sizeof(line), "ES8388 regs (addr=0x%02X):", active_addr_);
    out = line;
    for (size_t i = 0; i < sizeof(kRegs); ++i) {
        uint8_t val = 0;
        if (!readReg(kRegs[i], val)) {
            std::snprintf(line, sizeof(line), " 0x%02X=ERR", kRegs[i]);
        } else {
            std::snprintf(line, sizeof(line), " 0x%02X=0x%02X", kRegs[i], val);
        }
        if ((i % 6U) == 0U) {
            out += "\n ";
        }
        out += line;
    }
    return true;
}

bool Es8388Driver::begin(const CodecConfig& initial_cfg) {
    if (initialized_) {
        return applyConfig(initial_cfg);
    }

    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = static_cast<i2c_port_num_t>(BOARD_ES8388_I2C_PORT);
    bus_cfg.sda_io_num = static_cast<gpio_num_t>(BOARD_I2C_SDA_GPIO);
    bus_cfg.scl_io_num = static_cast<gpio_num_t>(BOARD_I2C_SCL_GPIO);
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;

    i2c_master_bus_handle_t bus_handle = nullptr;
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus failed: %s", esp_err_to_name(err));
        return false;
    }
    i2c_bus_ = bus_handle;

    // Auto-detect ES8388 address: 0x10 (CE=LOW) then 0x11 (CE=HIGH)
    uint8_t found_addr = 0;
    const uint8_t candidates[2] = {BOARD_ES8388_I2C_ADDR, BOARD_ES8388_I2C_ADDR_ALT};
    for (uint8_t addr : candidates) {
        if (i2c_master_probe(bus_handle, addr, 50) == ESP_OK) {
            found_addr = addr;
            break;
        }
    }
    if (found_addr == 0) {
        ESP_LOGE(TAG, "ES8388 not found on I2C(SDA=%d, SCL=%d, tried 0x%02X/0x%02X)",
                 BOARD_I2C_SDA_GPIO, BOARD_I2C_SCL_GPIO,
                 BOARD_ES8388_I2C_ADDR, BOARD_ES8388_I2C_ADDR_ALT);
        i2c_del_master_bus(bus_handle);
        i2c_bus_ = nullptr;
        return false;
    }
    active_addr_ = found_addr;
    ESP_LOGI(TAG, "ES8388 probed on I2C addr 0x%02X", active_addr_);

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = active_addr_;
    dev_cfg.scl_speed_hz = BOARD_ES8388_I2C_FREQ_HZ;

    i2c_master_dev_handle_t dev_handle = nullptr;
    err = i2c_master_bus_add_device(bus_handle, &dev_cfg, &dev_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_master_bus_add_device(0x%02X) failed: %s",
                 active_addr_, esp_err_to_name(err));
        i2c_del_master_bus(bus_handle);
        i2c_bus_ = nullptr;
        return false;
    }
    i2c_dev_ = dev_handle;

    // Give MCLK a brief moment to settle after I2S start
    vTaskDelay(pdMS_TO_TICKS(10));

    using namespace es8388_regs;
    bool ok = true;

    // 1. Mute, power down drivers, and hold ADC/DAC state machines in reset during config
    ok &= writeReg(REG_DACCONTROL3, 0x04); // Mute analog outputs
    ok &= writeReg(REG_DACPOWER,    0xC0); // Disable DAC & OUT1/OUT2 drivers during config
    ok &= writeReg(REG_CHIPPOWER,   0xF0); // Reset/power-down ADC & DAC state machines first

    // 2. Fast-charge VMID (5k divider on 10 uF C275), power up analog/bias, then switch to 50k
    ok &= writeReg(REG_CONTROL1,    0x17); // SameFs=1, EnRef=1, VMIDSEL=5k fast-charge
    ok &= writeReg(REG_CONTROL2,    0x40); // Power up analog, ibiasgen, Vrefbuf
    vTaskDelay(pdMS_TO_TICKS(50));
    ok &= writeReg(REG_CONTROL1,    0x15); // SameFs=1, EnRef=1, VMIDSEL=50k normal low-noise

    // 3. Master clock/slave mode & DAC 16-bit Philips I2S routing
    ok &= writeReg(REG_MASTERMODE,   0x00); // I2S Slave mode (ESP32 provides MCLK/BCLK/LRCK)
    ok &= writeReg(REG_DACCONTROL21, 0x80); // Shared LRCK for ADC & DAC (slrck=1)
    ok &= writeReg(REG_DACCONTROL1,  0x18); // 16-bit I2S
    ok &= writeReg(REG_DACCONTROL2,  0x02); // 256*Fs single speed
    ok &= writeReg(REG_DACCONTROL4,  0x00); // 0 dB digital L
    ok &= writeReg(REG_DACCONTROL5,  0x00); // 0 dB digital R
    ok &= writeReg(REG_DACCONTROL16, 0x00); // L/R line bypass disabled
    ok &= writeReg(REG_DACCONTROL17, 0x90); // LDAC to LMIX (0 dB)
    ok &= writeReg(REG_DACCONTROL18, 0x38);
    ok &= writeReg(REG_DACCONTROL19, 0x38);
    ok &= writeReg(REG_DACCONTROL20, 0x90); // RDAC to RMIX (0 dB)

    // 4. ADC: 16-bit I2S, 256*Fs single speed, 0 dB digital gain, ALC disabled
    ok &= writeReg(REG_ADCCONTROL4,  0x0C);
    ok &= writeReg(REG_ADCCONTROL5,  0x02);
    ok &= writeReg(REG_ADCCONTROL8,  0x00);
    ok &= writeReg(REG_ADCCONTROL9,  0x00);
    ok &= writeReg(REG_ADCCONTROL10, 0x00);

    // 5. Release DLL & ADC/DAC digital state machines AFTER clock & format setup
    ok &= writeReg(REG_CHIPPOWER,   0x00);
    vTaskDelay(pdMS_TO_TICKS(20));

    if (!ok) {
        ESP_LOGE(TAG, "ES8388 initialization I2C sequence failed (addr=0x%02X)", active_addr_);
        return false;
    }

    initialized_ = true;
    ok = applyConfig(initial_cfg);

    ESP_LOGI(TAG, "ES8388 initialized on I2C(SDA=%d, SCL=%d, addr=0x%02X): %s",
             BOARD_I2C_SDA_GPIO, BOARD_I2C_SCL_GPIO, active_addr_,
             ok ? "OK" : "ERROR");
    return ok;
}

bool Es8388Driver::applyConfig(const CodecConfig& cfg) {
    if (!initialized_) return false;
    bool ok = true;
    ok &= setInput(static_cast<Es8388Input>(cfg.input_sel));
    ok &= setPgaGainDb(cfg.pga_gain_db);
    ok &= setMicBias(cfg.mic_bias);
    ok &= setOutput(static_cast<Es8388Output>(cfg.output_sel));
    ok &= setVolumePct(cfg.volume_pct);
    ok &= setMute(cfg.mute);
    return ok;
}

bool Es8388Driver::setInput(Es8388Input input) {
    if (!initialized_) return false;
    uint8_t r0a = 0, r0b = 0;
    es8388_regs::encodeInputRegs(input, r0a, r0b);
    return writeReg(es8388_regs::REG_ADCCONTROL2, r0a) &&
           writeReg(es8388_regs::REG_ADCCONTROL3, r0b);
}

bool Es8388Driver::setPgaGainDb(uint8_t db) {
    if (!initialized_) return false;
    return writeReg(es8388_regs::REG_ADCCONTROL1, es8388_regs::encodePgaReg(db));
}

bool Es8388Driver::setMicBias(bool enable) {
    if (!initialized_) return false;
    return writeReg(es8388_regs::REG_ADCPOWER, es8388_regs::encodeMicBiasReg(enable));
}

bool Es8388Driver::setOutput(Es8388Output output) {
    if (!initialized_) return false;
    return writeReg(es8388_regs::REG_DACPOWER, es8388_regs::encodeOutputReg(output));
}

bool Es8388Driver::setVolumePct(uint8_t pct) {
    if (!initialized_) return false;
    uint8_t dig = 0, ana = 0;
    es8388_regs::encodeVolumeRegs(pct, dig, ana);
    bool ok = true;
    ok &= writeReg(es8388_regs::REG_DACCONTROL4,  dig);
    ok &= writeReg(es8388_regs::REG_DACCONTROL5,  dig);
    ok &= writeReg(es8388_regs::REG_DACCONTROL24, ana);
    ok &= writeReg(es8388_regs::REG_DACCONTROL25, ana);
    ok &= writeReg(es8388_regs::REG_DACCONTROL26, ana);
    ok &= writeReg(es8388_regs::REG_DACCONTROL27, ana);
    return ok;
}

bool Es8388Driver::setMute(bool mute) {
    if (!initialized_) return false;
    return writeReg(es8388_regs::REG_DACCONTROL3, es8388_regs::encodeMuteReg(mute));
}

} // namespace a2dp_dsp

#else // BOARD_CODEC_TYPE != BOARD_CODEC_ES8388

namespace a2dp_dsp {
Es8388Driver::~Es8388Driver() = default;
bool Es8388Driver::begin(const CodecConfig&) { return true; }
bool Es8388Driver::applyConfig(const CodecConfig&) { return true; }
bool Es8388Driver::setInput(Es8388Input) { return true; }
bool Es8388Driver::setPgaGainDb(uint8_t) { return true; }
bool Es8388Driver::setMicBias(bool) { return true; }
bool Es8388Driver::setOutput(Es8388Output) { return true; }
bool Es8388Driver::setVolumePct(uint8_t) { return true; }
bool Es8388Driver::setMute(bool) { return true; }
bool Es8388Driver::readReg(uint8_t, uint8_t&) { return false; }
bool Es8388Driver::dumpRegs(std::string& out) {
    out = "ES8388 backend disabled in board_config.h";
    return false;
}
bool Es8388Driver::writeReg(uint8_t, uint8_t) { return true; }
} // namespace a2dp_dsp

#endif
