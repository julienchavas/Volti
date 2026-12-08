#include "control/ble_gatt.h"
#include "board_config.h"
#include "params/dsp_params.h"

#if A2DP_DSP_ENABLE_BLE_GATT

#include <algorithm>
#include <cstring>
#include <string>

#include "esp_gap_ble_api.h"
#include "esp_gatt_common_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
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

const uint16_t kPrimaryServiceUuid = ESP_GATT_UUID_PRI_SERVICE;
const uint16_t kCharDeclUuid       = ESP_GATT_UUID_CHAR_DECLARE;
const uint16_t kClientConfigUuid   = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;

const uint8_t kCharPropWrite = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
const uint8_t kCharPropReadNotify = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;

uint8_t s_cmd_buf[128] = {0};
uint8_t s_state_cccd[2] = {0x00, 0x00};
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
bool s_notify_enabled = false;
uint8_t s_adv_config_done = 0;
TaskHandle_t s_notify_task = nullptr;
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
            ESP_LOGI(TAG, "BLE client disconnected; restarting advertising");
            startAdvertising();
            break;

        case ESP_GATTS_MTU_EVT:
            s_mtu = param->mtu.mtu;
            ESP_LOGI(TAG, "BLE MTU updated: %u", s_mtu);
            break;

        case ESP_GATTS_READ_EVT: {
            if (param->read.handle == s_handles[IDX_CHAR_STATE_VAL] && s_params) {
                const std::string json = s_params->toJson();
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
                    char cmd[128];
                    const size_t len = std::min<size_t>(param->write.len, sizeof(cmd) - 1);
                    std::memcpy(cmd, param->write.value, len);
                    cmd[len] = '\0';
                    std::string reply;
                    s_params->executeCommand(cmd, reply);
                    ESP_LOGD(TAG, "BLE cmd '%s' -> '%s'", cmd, reply.c_str());
                } else if (param->write.handle == s_handles[IDX_CHAR_STATE_CCCD] && param->write.len == 2) {
                    const uint16_t descr = param->write.value[0] | (param->write.value[1] << 8);
                    s_notify_enabled = (descr & 0x0001U) != 0;
                    ESP_LOGI(TAG, "BLE state notifications %s", s_notify_enabled ? "enabled" : "disabled");
                }
            }
            break;

        default:
            break;
    }
}

void notifyTask(void* /*arg*/) {
    int64_t last_sent_us = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // Coalesce bursty slider/potentiometer updates (max ~8 Hz BLE notify rate)
        const int64_t now_us = esp_timer_get_time();
        const int64_t elapsed_ms = (now_us - last_sent_us) / 1000;
        if (elapsed_ms < 120) {
            vTaskDelay(pdMS_TO_TICKS(120 - elapsed_ms));
            ulTaskNotifyTake(pdTRUE, 0);
        }

        if (s_connected && s_notify_enabled && s_gatts_if != ESP_GATT_IF_NONE && s_params) {
            const std::string json = s_params->toJson();
            const size_t max_payload = (s_mtu > 3) ? static_cast<size_t>(s_mtu - 3) : 20;
            const size_t len = std::min(json.size(), max_payload);
            esp_ble_gatts_send_indicate(
                s_gatts_if, s_conn_id, s_handles[IDX_CHAR_STATE_VAL],
                static_cast<uint16_t>(len),
                reinterpret_cast<uint8_t*>(const_cast<char*>(json.data())),
                false);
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
    if (s_notify_task == nullptr) {
        if (xTaskCreatePinnedToCore(notifyTask, "BleNotify", 3072, nullptr,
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
        xTaskNotifyGive(s_notify_task);
    }
}

} // namespace a2dp_dsp

#else // !A2DP_DSP_ENABLE_BLE_GATT

namespace a2dp_dsp {
BleGattServer::BleGattServer(ParameterManager& params) : params_(params) {}
bool BleGattServer::begin(const char*) { return true; }
void BleGattServer::setDeviceName(const char*) {}
void BleGattServer::notifyStateChanged() {}
} // namespace a2dp_dsp

#endif
