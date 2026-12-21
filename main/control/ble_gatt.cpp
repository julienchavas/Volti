#include "control/ble_gatt.h"
#include "board_config.h"
#include "params/dsp_params.h"

#if A2DP_DSP_ENABLE_BLE_GATT

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "esp_gap_ble_api.h"
#include "esp_gatt_common_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace a2dp_dsp {

namespace {

const char* TAG = "BLE_GATT";
constexpr uint16_t kAppId = 0x55;
constexpr uint8_t kSvcInstId = 0;

// Attribute table indices
enum {
    IDX_SVC = 0,
    IDX_CHAR_CMD,
    IDX_CHAR_CMD_VAL,
    IDX_CHAR_STATE,
    IDX_CHAR_STATE_VAL,
    IDX_CHAR_STATE_CCCD,
    IDX_CHAR_CAL,
    IDX_CHAR_CAL_VAL,
    IDX_CHAR_PEQ,
    IDX_CHAR_PEQ_VAL,
    IDX_CHAR_MEDIA,
    IDX_CHAR_MEDIA_VAL,
    IDX_CHAR_MEDIA_CCCD,
    IDX_CHAR_REPLY,
    IDX_CHAR_REPLY_VAL,
    IDX_CHAR_REPLY_CCCD,
    IDX_CHAR_LED,
    IDX_CHAR_LED_VAL,
    IDX_CHAR_LED_CCCD,
    IDX_CHAR_DMX,
    IDX_CHAR_DMX_VAL,
    IDX_CHAR_DMX_CCCD,
    IDX_CHAR_METER,
    IDX_CHAR_METER_VAL,
    IDX_CHAR_METER_CCCD,
    IDX_CHAR_BAT,
    IDX_CHAR_BAT_VAL,
    IDX_CHAR_BAT_CCCD,
    IDX_NB
};

// Little-endian 128-bit UUIDs matching a2d0000X-5a3c-4f2e-9b10-1234567890ab
const uint8_t kServiceUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x01, 0x00, 0xD0, 0xA2
};

const uint8_t kCharCmdUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x02, 0x00, 0xD0, 0xA2
};

const uint8_t kCharStateUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x03, 0x00, 0xD0, 0xA2
};

const uint8_t kCharCalUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x04, 0x00, 0xD0, 0xA2
};

const uint8_t kCharPeqUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x05, 0x00, 0xD0, 0xA2
};

const uint8_t kCharMediaUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x06, 0x00, 0xD0, 0xA2
};

const uint8_t kCharReplyUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x07, 0x00, 0xD0, 0xA2
};

const uint8_t kCharLedUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x08, 0x00, 0xD0, 0xA2
};

const uint8_t kCharDmxUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x09, 0x00, 0xD0, 0xA2
};

const uint8_t kCharMeterUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x0B, 0x00, 0xD0, 0xA2
};

const uint8_t kCharBatUuid128[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x0C, 0x00, 0xD0, 0xA2
};

const uint16_t kPrimaryServiceUuid = ESP_GATT_UUID_PRI_SERVICE;
const uint16_t kCharDeclUuid       = ESP_GATT_UUID_CHAR_DECLARE;
const uint16_t kClientConfigUuid   = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;

const uint8_t kCharPropWrite = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
const uint8_t kCharPropReadNotify = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
const uint8_t kCharPropRead = ESP_GATT_CHAR_PROP_BIT_READ;

uint8_t s_cmd_buf[128] = {0};
uint8_t s_state_cccd[2] = {0x00, 0x00};
uint8_t s_media_cccd[2] = {0x00, 0x00};
uint8_t s_reply_cccd[2] = {0x00, 0x00};
uint8_t s_led_cccd[2] = {0x00, 0x00};
uint8_t s_dmx_cccd[2] = {0x00, 0x00};
uint8_t s_meter_cccd[2] = {0x00, 0x00};
uint8_t s_bat_cccd[2] = {0x00, 0x00};
uint8_t s_state_dummy[1] = {0};

const esp_gatts_attr_db_t s_gatt_db[IDX_NB] = {
    /* IDX_SVC */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kPrimaryServiceUuid)),
         ESP_GATT_PERM_READ, sizeof(kServiceUuid128), sizeof(kServiceUuid128),
         const_cast<uint8_t*>(kServiceUuid128)}
    },
    /* IDX_CHAR_CMD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropWrite)}
    },
    /* IDX_CHAR_CMD_VAL */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharCmdUuid128),
         ESP_GATT_PERM_WRITE, sizeof(s_cmd_buf), 0, s_cmd_buf}
    },
    /* IDX_CHAR_STATE */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropReadNotify)}
    },
    /* IDX_CHAR_STATE_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharStateUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_STATE_CCCD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kClientConfigUuid)),
         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(s_state_cccd), sizeof(s_state_cccd),
         s_state_cccd}
    },
    /* IDX_CHAR_CAL */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropRead)}
    },
    /* IDX_CHAR_CAL_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharCalUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_PEQ */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropRead)}
    },
    /* IDX_CHAR_PEQ_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharPeqUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_MEDIA */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropReadNotify)}
    },
    /* IDX_CHAR_MEDIA_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharMediaUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_MEDIA_CCCD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kClientConfigUuid)),
         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(s_media_cccd), sizeof(s_media_cccd),
         s_media_cccd}
    },
    /* IDX_CHAR_REPLY */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropReadNotify)}
    },
    /* IDX_CHAR_REPLY_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharReplyUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_REPLY_CCCD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kClientConfigUuid)),
         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(s_reply_cccd), sizeof(s_reply_cccd),
         s_reply_cccd}
    },
    /* IDX_CHAR_LED */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropReadNotify)}
    },
    /* IDX_CHAR_LED_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharLedUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_LED_CCCD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kClientConfigUuid)),
         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(s_led_cccd), sizeof(s_led_cccd),
         s_led_cccd}
    },
    /* IDX_CHAR_DMX */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropReadNotify)}
    },
    /* IDX_CHAR_DMX_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharDmxUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_DMX_CCCD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kClientConfigUuid)),
         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(s_dmx_cccd), sizeof(s_dmx_cccd),
         s_dmx_cccd}
    },
    /* IDX_CHAR_METER */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropReadNotify)}
    },
    /* IDX_CHAR_METER_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharMeterUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_METER_CCCD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kClientConfigUuid)),
         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(s_meter_cccd), sizeof(s_meter_cccd),
         s_meter_cccd}
    },
    /* IDX_CHAR_BAT */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kCharDeclUuid)),
         ESP_GATT_PERM_READ, sizeof(uint8_t), sizeof(uint8_t),
         const_cast<uint8_t*>(&kCharPropReadNotify)}
    },
    /* IDX_CHAR_BAT_VAL */ {
        {ESP_GATT_RSP_BY_APP},
        {ESP_UUID_LEN_128, const_cast<uint8_t*>(kCharBatUuid128),
         ESP_GATT_PERM_READ, ESP_GATT_MAX_ATTR_LEN, sizeof(s_state_dummy), s_state_dummy}
    },
    /* IDX_CHAR_BAT_CCCD */ {
        {ESP_GATT_AUTO_RSP},
        {ESP_UUID_LEN_16, const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(&kClientConfigUuid)),
         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(s_bat_cccd), sizeof(s_bat_cccd),
         s_bat_cccd}
    },
};

esp_ble_adv_params_t s_adv_params = {
    .adv_int_min       = 0x0190, // 250 ms (gentle on Classic A2DP radio)
    .adv_int_max       = 0x0320, // 500 ms
    .adv_type          = ADV_TYPE_IND,
    .own_addr_type     = BLE_ADDR_TYPE_PUBLIC,
    .peer_addr         = {0},
    .peer_addr_type    = BLE_ADDR_TYPE_PUBLIC,
    .channel_map       = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

uint8_t s_adv_service_uuid[16] = {
    0xAB, 0x90, 0x78, 0x56, 0x34, 0x12,
    0x10, 0x9B,
    0x2E, 0x4F,
    0x3C, 0x5A,
    0x01, 0x00, 0xD0, 0xA2
};

esp_ble_adv_data_t s_adv_data = {
    .set_scan_rsp        = false,
    .include_name        = true,
    .include_txpower     = false,
    .min_interval        = 0x0028,
    .max_interval        = 0x0050,
    .appearance          = 0x00,
    .manufacturer_len    = 0,
    .p_manufacturer_data = nullptr,
    .service_data_len    = 0,
    .p_service_data      = nullptr,
    .service_uuid_len    = 0,
    .p_service_uuid      = nullptr,
    .flag                = ESP_BLE_ADV_FLAG_GEN_DISC,
};

esp_ble_adv_data_t s_scan_rsp_data = {
    .set_scan_rsp        = true,
    .include_name        = false,
    .include_txpower     = false,
    .min_interval        = 0,
    .max_interval        = 0,
    .appearance          = 0,
    .manufacturer_len    = 0,
    .p_manufacturer_data = nullptr,
    .service_data_len    = 0,
    .p_service_data      = nullptr,
    .service_uuid_len    = sizeof(s_adv_service_uuid),
    .p_service_uuid      = s_adv_service_uuid,
    .flag                = 0,
};

ParameterManager* s_params = nullptr;
esp_gatt_if_t s_gatts_if = ESP_GATT_IF_NONE;
uint16_t s_handles[IDX_NB] = {0};
uint16_t s_conn_id = 0;
uint16_t s_mtu = 23;
bool s_connected = false;
TaskHandle_t s_notify_task = nullptr;
bool s_notify_enabled = false;
bool s_media_notify_enabled = false;
bool s_reply_notify_enabled = false;
bool s_led_notify_enabled = false;
bool s_dmx_notify_enabled = false;
bool s_bat_notify_enabled = false;
// Live meters (CHAR_METER): sent by notifyTask every 100 ms, only while the client is subscribed
bool s_meter_notify_enabled = false;
BleGattServer::MeterSource s_meter_fn = nullptr;
void* s_meter_ctx = nullptr;

std::string meterToJson(const LedAudioMetrics& m) {
    char buf[80];
    const int n = std::snprintf(buf, sizeof(buf), "{\"l\":%u,\"r\":%u,\"b\":%u,\"m\":%u,\"h\":%u,\"lim\":%u}",
                                m.peak_l, m.peak_r, m.bass, m.mid, m.high, m.limiting);
    return std::string(buf, static_cast<size_t>(std::max(n, 0)));
}

LedAudioMetrics readMeters() {
    return s_meter_fn ? s_meter_fn(s_meter_ctx) : LedAudioMetrics{};
}

// -----------------------------------------------------------------------------
// Command queue + replies
// BLE writes are only queued in the Bluedroid callback; a dedicated task runs
// them, so slow commands (tone, NVS save, I2C) never block the BT stack (A2DP).
// Optional "#<id> " prefix lets the app correlate acks/replies (id 0 = none).
// -----------------------------------------------------------------------------
constexpr size_t kCmdMaxLen = 128;
constexpr UBaseType_t kCmdQueueDepth = 8;
constexpr size_t kReplyMaxLen = 2048;

struct BleCommand {
    uint32_t id;
    char text[kCmdMaxLen];
};

struct BleReply {
    uint32_t id = 0;
    bool ok = true;
    std::string text;
};

QueueHandle_t s_cmd_queue = nullptr;
TaskHandle_t s_cmd_task = nullptr;
SemaphoreHandle_t s_reply_mutex = nullptr;
uint32_t s_ack_id = 0;        // last command id processed (guarded by s_reply_mutex)
BleReply s_last_reply;        // most recent reply
BleReply s_pending_error;     // first error not yet notified (has priority)
bool s_has_pending_error = false;

// Task-notification bits for the BleNotify task
constexpr uint32_t kNotifyBitState = (1U << 0);
constexpr uint32_t kNotifyBitMedia = (1U << 1);
constexpr uint32_t kNotifyBitReply = (1U << 2);
constexpr uint32_t kNotifyBitLed   = (1U << 3);
constexpr uint32_t kNotifyBitDmx   = (1U << 4);
constexpr uint32_t kNotifyBitMeter = (1U << 5);
constexpr uint32_t kNotifyBitBat   = (1U << 6);

void requestReplyNotify() {
    if (s_notify_task && s_connected && s_reply_notify_enabled) {
        xTaskNotify(s_notify_task, kNotifyBitReply, eSetBits);
    }
}

void storeReply(uint32_t id, bool ok, std::string&& text) {
    if (text.size() > kReplyMaxLen) {
        text.resize(kReplyMaxLen);
    }
    if (s_reply_mutex && xSemaphoreTake(s_reply_mutex, portMAX_DELAY) == pdTRUE) {
        if (id != 0) s_ack_id = id;
        if (!ok && !s_has_pending_error) {
            s_pending_error.id = id;
            s_pending_error.ok = false;
            s_pending_error.text = text;
            s_has_pending_error = true;
        }
        s_last_reply.id = id;
        s_last_reply.ok = ok;
        s_last_reply.text = std::move(text);
        xSemaphoreGive(s_reply_mutex);
    }
    requestReplyNotify();
}

/// Parses an optional "#<id> " prefix; returns pointer to the command text.
const char* parseCommandId(const char* raw, uint32_t& id) {
    id = 0;
    if (!raw || raw[0] != '#') return raw;
    const char* p = raw + 1;
    uint32_t v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10U + static_cast<uint32_t>(*p - '0');
        ++p;
    }
    while (*p == ' ' || *p == '\t') ++p;
    id = v;
    return p;
}

void commandTask(void* /*arg*/) {
    BleCommand cmd;
    for (;;) {
        if (xQueueReceive(s_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE || !s_params) {
            continue;
        }
        std::string reply;
        const bool ok = s_params->executeCommand(cmd.text, reply);
        ESP_LOGD(TAG, "BLE cmd #%lu '%s' -> %s", static_cast<unsigned long>(cmd.id), cmd.text, reply.c_str());
        storeReply(cmd.id, ok, std::move(reply));
    }
}

void enqueueCommand(const uint8_t* data, size_t len) {
    char raw[kCmdMaxLen];
    const size_t n = std::min(len, sizeof(raw) - 1);
    std::memcpy(raw, data, n);
    raw[n] = '\0';

    BleCommand cmd = {};
    const char* text = parseCommandId(raw, cmd.id);
    const size_t tlen = std::min(std::strlen(text), sizeof(cmd.text) - 1);
    std::memcpy(cmd.text, text, tlen);
    cmd.text[tlen] = '\0';

    if (!s_cmd_queue || xQueueSend(s_cmd_queue, &cmd, 0) != pdTRUE) {
        ESP_LOGW(TAG, "BLE command queue full, dropping '%s'", cmd.text);
        storeReply(cmd.id, false, std::string("ERR busy (command queue full)"));
    }
}

/// GATT read of the REPLY characteristic: last reply, single part (<= 512 B).
std::string lastReplyForRead() {
    std::string out;
    if (!s_reply_mutex || xSemaphoreTake(s_reply_mutex, portMAX_DELAY) != pdTRUE) return out;
    char hdr[48];
    std::snprintf(hdr, sizeof(hdr), "%lu,%lu,%u,1,1\n",
                  static_cast<unsigned long>(s_ack_id),
                  static_cast<unsigned long>(s_last_reply.id),
                  s_last_reply.ok ? 1U : 0U);
    out = hdr;
    out += s_last_reply.text;
    xSemaphoreGive(s_reply_mutex);
    if (out.size() > 512) out.resize(512);
    return out;
}
uint8_t s_adv_config_done = 0;
char s_ble_name[32] = A2DP_DSP_DEVICE_NAME;
bool s_gatts_ready = false;

constexpr uint8_t ADV_CFG_FLAG      = (1U << 0);
constexpr uint8_t SCAN_RSP_CFG_FLAG = (1U << 1);

void startAdvertising() {
    esp_ble_gap_start_advertising(&s_adv_params);
}

void gapEventHandler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param) {
    switch (event) {
        case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
            s_adv_config_done &= ~ADV_CFG_FLAG;
            if (s_adv_config_done == 0 && !s_connected) startAdvertising();
            break;
        case ESP_GAP_BLE_SCAN_RSP_DATA_SET_COMPLETE_EVT:
            s_adv_config_done &= ~SCAN_RSP_CFG_FLAG;
            if (s_adv_config_done == 0 && !s_connected) startAdvertising();
            break;
        case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
            if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(TAG, "BLE advertising start failed: %d", param->adv_start_cmpl.status);
            } else {
                ESP_LOGI(TAG, "BLE GATT advertising started ('%s')", s_ble_name);
            }
            break;
        default:
            break;
    }
}

void gattsEventHandler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t* param) {
    if (event == ESP_GATTS_REG_EVT) {
        if (param->reg.status == ESP_GATT_OK) {
            s_gatts_if = gatts_if;
            s_gatts_ready = true;
            esp_ble_gap_set_device_name(s_ble_name);
            s_adv_config_done = ADV_CFG_FLAG | SCAN_RSP_CFG_FLAG;
            esp_ble_gap_config_adv_data(&s_adv_data);
            esp_ble_gap_config_adv_data(&s_scan_rsp_data);
            esp_ble_gatts_create_attr_tab(s_gatt_db, gatts_if, IDX_NB, kSvcInstId);
        } else {
            ESP_LOGE(TAG, "GATTS reg failed: %d", param->reg.status);
        }
        return;
    }

    if (gatts_if != ESP_GATT_IF_NONE && gatts_if != s_gatts_if) {
        return;
    }

    switch (event) {
        case ESP_GATTS_CREAT_ATTR_TAB_EVT:
            if (param->add_attr_tab.status == ESP_GATT_OK && param->add_attr_tab.num_handle == IDX_NB) {
                std::memcpy(s_handles, param->add_attr_tab.handles, sizeof(s_handles));
                esp_ble_gatts_start_service(s_handles[IDX_SVC]);
                ESP_LOGI(TAG, "BLE GATT service started");
            } else {
                ESP_LOGE(TAG, "create_attr_tab failed: status=%d num=%d",
                         param->add_attr_tab.status, param->add_attr_tab.num_handle);
            }
            break;

        case ESP_GATTS_CONNECT_EVT: {
            s_conn_id = param->connect.conn_id;
            s_connected = true;
            s_notify_enabled = false;
            s_media_notify_enabled = false;
            s_reply_notify_enabled = false;
            s_led_notify_enabled = false;
            s_dmx_notify_enabled = false;
            s_meter_notify_enabled = false;
            s_bat_notify_enabled = false;
            if (s_reply_mutex && xSemaphoreTake(s_reply_mutex, portMAX_DELAY) == pdTRUE) {
                s_ack_id = 0;
                s_last_reply = BleReply{};
                s_has_pending_error = false;
                xSemaphoreGive(s_reply_mutex);
            }
            s_mtu = 23;

            // Request relaxed BLE connection interval (60-120 ms, latency 4) so A2DP audio never stutters
            esp_ble_conn_update_params_t conn_params = {};
            std::memcpy(conn_params.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
            conn_params.min_int = 48;   // 48 * 1.25 ms = 60 ms
            conn_params.max_int = 96;   // 96 * 1.25 ms = 120 ms
            conn_params.latency = 4;
            conn_params.timeout = 600;  // 600 * 10 ms = 6 s
            esp_ble_gap_update_conn_params(&conn_params);
            ESP_LOGI(TAG, "BLE client connected (conn_id=%u)", s_conn_id);
            break;
        }

        case ESP_GATTS_DISCONNECT_EVT:
            s_connected = false;
            s_notify_enabled = false;
            s_media_notify_enabled = false;
            s_reply_notify_enabled = false;
            s_led_notify_enabled = false;
            s_dmx_notify_enabled = false;
            s_meter_notify_enabled = false;
            s_bat_notify_enabled = false;
            ESP_LOGI(TAG, "BLE client disconnected; restarting advertising");
            startAdvertising();
            break;

        case ESP_GATTS_MTU_EVT:
            s_mtu = param->mtu.mtu;
            ESP_LOGI(TAG, "BLE MTU updated: %u", s_mtu);
            break;

        case ESP_GATTS_READ_EVT: {
            if (s_params &&
                (param->read.handle == s_handles[IDX_CHAR_STATE_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_CAL_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_PEQ_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_MEDIA_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_REPLY_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_LED_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_DMX_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_METER_VAL] ||
                 param->read.handle == s_handles[IDX_CHAR_BAT_VAL])) {
                const uint16_t h = param->read.handle;
                const std::string json =
                    (h == s_handles[IDX_CHAR_CAL_VAL])   ? s_params->calToJson() :
                    (h == s_handles[IDX_CHAR_PEQ_VAL])   ? s_params->peqToJson() :
                    (h == s_handles[IDX_CHAR_MEDIA_VAL]) ? s_params->mediaToJson() :
                    (h == s_handles[IDX_CHAR_REPLY_VAL]) ? lastReplyForRead() :
                    (h == s_handles[IDX_CHAR_LED_VAL])   ? s_params->ledToJson() :
                    (h == s_handles[IDX_CHAR_DMX_VAL])   ? s_params->dmxToJson() :
                    (h == s_handles[IDX_CHAR_METER_VAL]) ? meterToJson(readMeters()) :
                    (h == s_handles[IDX_CHAR_BAT_VAL])   ? s_params->batToJson() :
                                                           s_params->toJson();
                esp_gatt_rsp_t rsp = {};
                rsp.attr_value.handle = param->read.handle;
                rsp.attr_value.offset = param->read.offset;
                if (param->read.offset < json.size()) {
                    const size_t max_chunk = (s_mtu > 3) ? static_cast<size_t>(s_mtu - 1) : 22;
                    const size_t avail = json.size() - param->read.offset;
                    const size_t n = std::min(avail, std::min(max_chunk, sizeof(rsp.attr_value.value)));
                    rsp.attr_value.len = static_cast<uint16_t>(n);
                    std::memcpy(rsp.attr_value.value, json.data() + param->read.offset, n);
                } else {
                    rsp.attr_value.len = 0;
                }
                esp_ble_gatts_send_response(gatts_if, param->read.conn_id, param->read.trans_id, ESP_GATT_OK, &rsp);
            }
            break;
        }

        case ESP_GATTS_WRITE_EVT:
            if (!param->write.is_prep) {
                if (param->write.handle == s_handles[IDX_CHAR_CMD_VAL] && s_params) {
                    enqueueCommand(param->write.value, param->write.len);
                } else if (param->write.handle == s_handles[IDX_CHAR_STATE_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_notify_enabled = (descr & 0x0001U) != 0;
                    ESP_LOGI(TAG, "BLE state notifications %s", s_notify_enabled ? "enabled" : "disabled");
                } else if (param->write.handle == s_handles[IDX_CHAR_MEDIA_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_media_notify_enabled = (descr & 0x0001U) != 0;
                    ESP_LOGI(TAG, "BLE media notifications %s", s_media_notify_enabled ? "enabled" : "disabled");
                } else if (param->write.handle == s_handles[IDX_CHAR_REPLY_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_reply_notify_enabled = (descr & 0x0001U) != 0;
                    ESP_LOGI(TAG, "BLE reply notifications %s", s_reply_notify_enabled ? "enabled" : "disabled");
                } else if (param->write.handle == s_handles[IDX_CHAR_LED_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_led_notify_enabled = (descr & 0x0001U) != 0;
                    ESP_LOGI(TAG, "BLE LED notifications %s", s_led_notify_enabled ? "enabled" : "disabled");
                } else if (param->write.handle == s_handles[IDX_CHAR_DMX_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_dmx_notify_enabled = (descr & 0x0001U) != 0;
                    ESP_LOGI(TAG, "BLE DMX notifications %s", s_dmx_notify_enabled ? "enabled" : "disabled");
                } else if (param->write.handle == s_handles[IDX_CHAR_METER_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_meter_notify_enabled = (descr & 0x0001U) != 0;
                    if (s_notify_task) xTaskNotify(s_notify_task, kNotifyBitMeter, eSetBits); // switch to 100 ms ticks
                    ESP_LOGI(TAG, "BLE meter notifications %s", s_meter_notify_enabled ? "enabled" : "disabled");
                } else if (param->write.handle == s_handles[IDX_CHAR_BAT_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_bat_notify_enabled = (descr & 0x0001U) != 0;
                    ESP_LOGI(TAG, "BLE battery notifications %s", s_bat_notify_enabled ? "enabled" : "disabled");
                }
            }
            break;

        default:
            break;
    }
}

/// Reply wire format (one or more notifications, UTF-8 safe split):
///   "<ack_id>,<reply_id>,<ok>,<part>,<count>\n<chunk>"
/// ack_id   = last command id processed (for "synchronised" indicators)
/// reply_id = id of the command this text answers (0 = no id / serial-like)
void sendReplyNotifications() {
    BleReply r;
    uint32_t ack = 0;
    if (!s_reply_mutex || xSemaphoreTake(s_reply_mutex, portMAX_DELAY) != pdTRUE) return;
    ack = s_ack_id;
    if (s_has_pending_error) {
        r = s_pending_error;
        s_has_pending_error = false;
    } else {
        r = s_last_reply;
    }
    xSemaphoreGive(s_reply_mutex);

    const size_t max_payload = (s_mtu > 3) ? static_cast<size_t>(s_mtu - 3) : 20;
    constexpr size_t kHeaderMax = 48;
    const bool tiny_mtu = max_payload < (kHeaderMax + 16);
    const size_t chunk_cap = tiny_mtu ? 0 : (max_payload - kHeaderMax);

    // Split text on UTF-8 code-point boundaries
    std::vector<std::pair<size_t, size_t>> parts;
    if (tiny_mtu || r.text.empty()) {
        parts.emplace_back(0, tiny_mtu ? 0 : r.text.size());
    } else {
        size_t pos = 0;
        while (pos < r.text.size()) {
            size_t n = std::min(chunk_cap, r.text.size() - pos);
            if (pos + n < r.text.size()) {
                while (n > 0 && (static_cast<uint8_t>(r.text[pos + n]) & 0xC0U) == 0x80U) --n;
                if (n == 0) n = std::min(chunk_cap, r.text.size() - pos);
            }
            parts.emplace_back(pos, n);
            pos += n;
        }
    }

    char hdr[kHeaderMax];
    for (size_t i = 0; i < parts.size(); ++i) {
        const int hl = std::snprintf(hdr, sizeof(hdr), "%lu,%lu,%u,%u,%u\n",
                                     static_cast<unsigned long>(ack),
                                     static_cast<unsigned long>(r.id),
                                     r.ok ? 1U : 0U,
                                     static_cast<unsigned>(i + 1),
                                     static_cast<unsigned>(parts.size()));
        std::string payload(hdr, static_cast<size_t>(std::max(hl, 0)));
        payload.append(r.text, parts[i].first, parts[i].second);
        if (payload.size() > max_payload) payload.resize(max_payload);
        esp_ble_gatts_send_indicate(
            s_gatts_if, s_conn_id, s_handles[IDX_CHAR_REPLY_VAL],
            static_cast<uint16_t>(payload.size()),
            reinterpret_cast<uint8_t*>(const_cast<char*>(payload.data())),
            false);
        if (parts.size() > 1) vTaskDelay(pdMS_TO_TICKS(8)); // let the BT stack drain
    }
}

void sendNotification(uint16_t handle, const std::string& json) {
    const size_t max_payload = (s_mtu > 3) ? static_cast<size_t>(s_mtu - 3) : 20;
    const size_t len = std::min(json.size(), max_payload);
    esp_ble_gatts_send_indicate(
        s_gatts_if, s_conn_id, handle,
        static_cast<uint16_t>(len),
        reinterpret_cast<uint8_t*>(const_cast<char*>(json.data())),
        false);
}

/// Live meter frame; zeros once no audio block was processed for 250 ms (same `seq`
/// test as the LED VU), otherwise the last values would stay frozen on screen.
void sendMeterFrame(uint8_t& last_seq, int64_t& last_change_us) {
    LedAudioMetrics m = readMeters();
    const int64_t now_us = esp_timer_get_time();
    if (m.seq != last_seq) {
        last_seq = m.seq;
        last_change_us = now_us;
    }
    if (now_us - last_change_us > 250000) m = LedAudioMetrics{};
    sendNotification(s_handles[IDX_CHAR_METER_VAL], meterToJson(m));
}

void notifyTask(void* /*arg*/) {
    int64_t last_sent_us = 0;
    int64_t last_meter_us = 0;
    int64_t meter_change_us = 0;
    uint8_t meter_seq = 0;
    for (;;) {
        uint32_t bits = 0;
        // No dedicated meter task (saves ~3 KB of RAM): 100 ms ticks only while meters are subscribed
        xTaskNotifyWait(0, UINT32_MAX, &bits, s_meter_notify_enabled ? pdMS_TO_TICKS(100) : portMAX_DELAY);
        if (s_meter_notify_enabled && s_connected && s_gatts_if != ESP_GATT_IF_NONE &&
            esp_timer_get_time() - last_meter_us >= 90000) {
            sendMeterFrame(meter_seq, meter_change_us);
            last_meter_us = esp_timer_get_time();
        }
        if ((bits & ~kNotifyBitMeter) == 0) {
            continue;
        }

        // Coalesce bursty slider/potentiometer/metadata updates (max ~8 Hz BLE notify rate)
        const int64_t now_us = esp_timer_get_time();
        const int64_t elapsed_ms = (now_us - last_sent_us) / 1000;
        if (elapsed_ms < 120) {
            vTaskDelay(pdMS_TO_TICKS(120 - elapsed_ms));
            uint32_t more = 0;
            xTaskNotifyWait(0, UINT32_MAX, &more, 0);
            bits |= more;
        }

        if (!s_connected || s_gatts_if == ESP_GATT_IF_NONE || !s_params) {
            continue;
        }
        if ((bits & kNotifyBitState) && s_notify_enabled) {
            sendNotification(s_handles[IDX_CHAR_STATE_VAL], s_params->toJson());
            last_sent_us = esp_timer_get_time();
        }
        if ((bits & kNotifyBitMedia) && s_media_notify_enabled) {
            sendNotification(s_handles[IDX_CHAR_MEDIA_VAL], s_params->mediaToJson());
            last_sent_us = esp_timer_get_time();
        }
        if ((bits & kNotifyBitReply) && s_reply_notify_enabled) {
            sendReplyNotifications();
            last_sent_us = esp_timer_get_time();
        }
        if ((bits & kNotifyBitLed) && s_led_notify_enabled) {
            sendNotification(s_handles[IDX_CHAR_LED_VAL], s_params->ledToJson());
            last_sent_us = esp_timer_get_time();
        }
        if ((bits & kNotifyBitDmx) && s_dmx_notify_enabled) {
            sendNotification(s_handles[IDX_CHAR_DMX_VAL], s_params->dmxToJson());
            last_sent_us = esp_timer_get_time();
        }
        if ((bits & kNotifyBitBat) && s_bat_notify_enabled) {
            sendNotification(s_handles[IDX_CHAR_BAT_VAL], s_params->batToJson());
            last_sent_us = esp_timer_get_time();
        }
    }
}

} // namespace

BleGattServer::BleGattServer(ParameterManager& params) : params_(params) {
    s_params = &params_;
}

bool BleGattServer::begin(const char* device_name) {
    if (device_name && device_name[0] != '\0') {
        std::strncpy(s_ble_name, device_name, sizeof(s_ble_name) - 1);
        s_ble_name[sizeof(s_ble_name) - 1] = '\0';
    }
    if (s_reply_mutex == nullptr) {
        s_reply_mutex = xSemaphoreCreateMutex();
    }
    if (s_cmd_queue == nullptr) {
        s_cmd_queue = xQueueCreate(kCmdQueueDepth, sizeof(BleCommand));
    }
    if (s_cmd_task == nullptr && s_cmd_queue != nullptr) {
        // Core 0 next to Bluedroid; low priority so it never preempts the BT stack
        if (xTaskCreatePinnedToCore(commandTask, "BleCmd", 5120, nullptr,
                                    tskIDLE_PRIORITY + 2, &s_cmd_task, 0) != pdPASS) {
            ESP_LOGE(TAG, "Failed to create BleCmd task");
            return false;
        }
    }
    if (s_notify_task == nullptr) {
        if (xTaskCreatePinnedToCore(notifyTask, "BleNotify", 4096, nullptr,
                                    tskIDLE_PRIORITY + 1, &s_notify_task, 0) != pdPASS) {
            ESP_LOGE(TAG, "Failed to create BleNotify task");
            return false;
        }
    }

    esp_ble_gatt_set_local_mtu(517);

    esp_err_t err = esp_ble_gap_register_callback(gapEventHandler);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ble_gap_register_callback failed: %s", esp_err_to_name(err));
        return false;
    }

    err = esp_ble_gatts_register_callback(gattsEventHandler);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ble_gatts_register_callback failed: %s", esp_err_to_name(err));
        return false;
    }

    err = esp_ble_gatts_app_register(kAppId);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ble_gatts_app_register failed: %s", esp_err_to_name(err));
        return false;
    }

    return true;
}

void BleGattServer::setDeviceName(const char* name) {
    if (!name || name[0] == '\0') return;
    std::strncpy(s_ble_name, name, sizeof(s_ble_name) - 1);
    s_ble_name[sizeof(s_ble_name) - 1] = '\0';
    if (s_gatts_ready) {
        esp_ble_gap_set_device_name(s_ble_name);
        s_adv_config_done |= ADV_CFG_FLAG;
        esp_ble_gap_config_adv_data(&s_adv_data);
        ESP_LOGI(TAG, "BLE GAP device name -> '%s'", s_ble_name);
    }
}

void BleGattServer::notifyStateChanged() {
    if (s_notify_task && s_connected && s_notify_enabled) {
        xTaskNotify(s_notify_task, kNotifyBitState, eSetBits);
    }
}

void BleGattServer::notifyMediaChanged() {
    if (s_notify_task && s_connected && s_media_notify_enabled) {
        xTaskNotify(s_notify_task, kNotifyBitMedia, eSetBits);
    }
}

void BleGattServer::notifyLedChanged() {
    if (s_notify_task && s_connected && s_led_notify_enabled) {
        xTaskNotify(s_notify_task, kNotifyBitLed, eSetBits);
    }
}

void BleGattServer::notifyDmxChanged() {
    if (s_notify_task && s_connected && s_dmx_notify_enabled) {
        xTaskNotify(s_notify_task, kNotifyBitDmx, eSetBits);
    }
}

void BleGattServer::notifyBatteryChanged() {
    if (s_notify_task && s_connected && s_bat_notify_enabled) {
        xTaskNotify(s_notify_task, kNotifyBitBat, eSetBits);
    }
}

void BleGattServer::setMeterSource(MeterSource fn, void* ctx) {
    s_meter_ctx = ctx;
    s_meter_fn = fn;
}

} // namespace a2dp_dsp

#else // !A2DP_DSP_ENABLE_BLE_GATT

namespace a2dp_dsp {
BleGattServer::BleGattServer(ParameterManager& params) : params_(params) {}
bool BleGattServer::begin(const char*) { return true; }
void BleGattServer::setDeviceName(const char*) {}
void BleGattServer::notifyStateChanged() {}
void BleGattServer::notifyMediaChanged() {}
void BleGattServer::notifyLedChanged() {}
void BleGattServer::notifyDmxChanged() {}
void BleGattServer::notifyBatteryChanged() {}
void BleGattServer::setMeterSource(MeterSource, void*) {}
} // namespace a2dp_dsp

#endif
