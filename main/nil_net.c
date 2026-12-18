// main/nil_net.c - see nil_net.h. The BLUFI handling follows the
// demo/blufi-provisioning branch (c5fd015), reduced to station mode and started
// only while the Wi-Fi page is open. Passwords are never logged.
#include "nil_net.h"
#include "nil_blufi_security.h"

#include "esp_blufi.h"
#include "esp_blufi_api.h"
#include "esp_bt.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "host/ble_hs.h"
#include "lwip/ip4_addr.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *TAG = "nil_net";

#define RETRY_MIN_MS 2000
#define RETRY_MAX_MS 60000
#define AP_LIST_MAX  16
#define PHONE_TRIES  3      // attempts for a network sent from the phone before reporting failure

static nil_net_cb_t s_cb;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static bool s_ready;
static atomic_bool s_started;
static bool s_sntp_started;
static esp_timer_handle_t s_retry;
static uint32_t s_retry_ms = RETRY_MIN_MS;
static char s_ssid[33];
static char s_ip[16];
static volatile bool s_configured;
static volatile bool s_attempting;     // esp_wifi_connect() called, no result yet
static volatile bool s_online;
static volatile bool s_reconnect;      // we disconnected on purpose: connect again at once
static volatile bool s_phone_request;  // the phone asked for this attempt: report the result
static volatile bool s_phone_failed;   // the network from the phone could not be joined
static int s_phone_tries;

// BLUFI (NimBLE host) state, owned by the application task except the flags.
static wifi_config_t s_new_cfg;        // station config built from BLUFI messages
static volatile bool s_provisioning;
static volatile bool s_phone;
static volatile bool s_provision_failed;
static bool s_host_initialized, s_host_running, s_gatt_initialized;
static bool s_btc_initialized, s_profile_initialized;
static SemaphoreHandle_t s_host_stopped;

static void notify(nil_net_event_t ev) {
    if (s_cb) s_cb(ev);
}

static void refresh_config(void) {
    wifi_config_t cfg = { 0 };
    esp_wifi_get_config(WIFI_IF_STA, &cfg);
    taskENTER_CRITICAL(&s_mux);
    memcpy(s_ssid, cfg.sta.ssid, sizeof(s_ssid) - 1);
    s_ssid[sizeof(s_ssid) - 1] = '\0';
    taskEXIT_CRITICAL(&s_mux);
    s_configured = cfg.sta.ssid[0] != '\0';
}

static void set_ip(const char *ip) {
    taskENTER_CRITICAL(&s_mux);
    strlcpy(s_ip, ip, sizeof(s_ip));
    taskEXIT_CRITICAL(&s_mux);
}

static void schedule_retry(void) {
    esp_timer_stop(s_retry);
    if (!s_started || !s_configured) return;
    esp_timer_start_once(s_retry, (uint64_t)s_retry_ms * 1000);
    s_retry_ms = s_retry_ms * 2 > RETRY_MAX_MS ? RETRY_MAX_MS : s_retry_ms * 2;
}

static void try_connect(void) {
    if (!s_started) return;
    s_attempting = true;
    if (esp_wifi_connect() != ESP_OK) {
        s_attempting = false;
        schedule_retry();
    }
}

static void connect_now(void) {
    if (!s_configured) return;
    esp_timer_stop(s_retry);
    if (s_attempting || s_online) {
        s_reconnect = true;
        if (esp_wifi_disconnect() == ESP_OK) return;
        s_reconnect = false;
    }
    try_connect();
}

// esp_timer task.
static void retry_cb(void *arg) {
    (void)arg;
    if (s_configured && !s_online && !s_attempting) try_connect();
}

// ---------------------------------------------------------------- BLUFI reports
static void send_wifi_report(esp_blufi_sta_conn_state_t state) {
    esp_blufi_extra_info_t info = { 0 };
    size_t len = strnlen((const char *)s_new_cfg.sta.ssid, sizeof(s_new_cfg.sta.ssid));
    if (len > 0) {
        info.sta_ssid = s_new_cfg.sta.ssid;
        info.sta_ssid_len = (int)len;
    }
    esp_blufi_send_wifi_conn_report(WIFI_MODE_STA, state, 0, &info);
}

static void send_wifi_list(void) {
    uint16_t count = AP_LIST_MAX;
    wifi_ap_record_t *records = calloc(AP_LIST_MAX, sizeof(*records));
    esp_blufi_ap_record_t *list = calloc(AP_LIST_MAX, sizeof(*list));
    if (!records || !list || esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) {
        esp_blufi_send_error_info(ESP_BLUFI_WIFI_SCAN_FAIL);
    } else {
        for (uint16_t i = 0; i < count; i++) {
            list[i].rssi = records[i].rssi;
            memcpy(list[i].ssid, records[i].ssid, sizeof(list[i].ssid));
        }
        if (s_phone) esp_blufi_send_wifi_list(count, list);
    }
    free(records);
    free(list);
}

// ---------------------------------------------------------------- Wi-Fi events
static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)base;
    if (!s_started) return;
    if (id == WIFI_EVENT_STA_START) {
        refresh_config();
        connect_now();
        notify(NIL_NET_EVENT_STATUS);
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *ev = data;
        ESP_LOGW(TAG, "disconnected, reason %u", ev->reason);
        s_online = false;
        s_attempting = false;
        set_ip("");
        if (s_reconnect) {
            s_reconnect = false;
            try_connect();
        } else if (s_phone_request && ++s_phone_tries < PHONE_TRIES) {
            schedule_retry();
        } else if (s_phone_request) {
            // Give up on this network until the phone sends one again.
            ESP_LOGW(TAG, "network from the phone failed %d times", s_phone_tries);
            if (s_phone) send_wifi_report(ESP_BLUFI_STA_CONN_FAIL);
            s_phone_request = false;
            s_phone_failed = true;
            esp_timer_stop(s_retry);
        } else {
            schedule_retry();
        }
        notify(NIL_NET_EVENT_STATUS);
    } else if (id == WIFI_EVENT_SCAN_DONE) {
        if (s_phone) send_wifi_list();
    }
}

static void ip_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)base;
    if (!s_started || id != IP_EVENT_STA_GOT_IP) return;
    const ip_event_got_ip_t *ev = data;
    char ip[16];
    snprintf(ip, sizeof(ip), IPSTR, IP2STR(&ev->ip_info.ip));
    set_ip(ip);
    s_online = true;
    s_attempting = false;
    s_phone_failed = false;
    s_retry_ms = RETRY_MIN_MS;
    ESP_LOGI(TAG, "online, ip %s", ip);
    if (s_phone_request && s_phone) send_wifi_report(ESP_BLUFI_STA_CONN_SUCCESS);
    s_phone_request = false;
    notify(NIL_NET_EVENT_STATUS);
}

static void time_synced(struct timeval *tv) {
    (void)tv;
    ESP_LOGI(TAG, "clock set from the network");
    notify(NIL_NET_EVENT_TIME);
}

// ---------------------------------------------------------------- BLUFI
static void blufi_event(esp_blufi_cb_event_t event, esp_blufi_cb_param_t *param) {
    switch (event) {
    case ESP_BLUFI_EVENT_INIT_FINISH:
        esp_blufi_adv_start_with_name(NIL_NET_DEVICE_NAME);
        break;
    case ESP_BLUFI_EVENT_BLE_CONNECT:
        s_phone = true;
        esp_blufi_adv_stop();
        esp_wifi_get_config(WIFI_IF_STA, &s_new_cfg);
        if (nil_blufi_security_init() != 0) ESP_LOGE(TAG, "BLUFI security init failed");
        notify(NIL_NET_EVENT_STATUS);
        break;
    case ESP_BLUFI_EVENT_BLE_DISCONNECT:
        s_phone = false;
        s_phone_request = false;
        nil_blufi_security_deinit();
        if (s_provisioning) esp_blufi_adv_start_with_name(NIL_NET_DEVICE_NAME);
        notify(NIL_NET_EVENT_STATUS);
        break;
    case ESP_BLUFI_EVENT_SET_WIFI_OPMODE:
        esp_wifi_set_mode(WIFI_MODE_STA);
        break;
    case ESP_BLUFI_EVENT_RECV_STA_BSSID:
        memcpy(s_new_cfg.sta.bssid, param->sta_bssid.bssid, 6);
        s_new_cfg.sta.bssid_set = true;
        break;
    case ESP_BLUFI_EVENT_RECV_STA_SSID:
        if (param->sta_ssid.ssid_len <= 0 ||
            param->sta_ssid.ssid_len >= (int)sizeof(s_new_cfg.sta.ssid)) {
            esp_blufi_send_error_info(ESP_BLUFI_DATA_FORMAT_ERROR);
            break;
        }
        memset(&s_new_cfg.sta, 0, sizeof(s_new_cfg.sta));
        s_new_cfg.sta.threshold.authmode = WIFI_AUTH_OPEN;
        memcpy(s_new_cfg.sta.ssid, param->sta_ssid.ssid, param->sta_ssid.ssid_len);
        break;
    case ESP_BLUFI_EVENT_RECV_STA_PASSWD:
        if (param->sta_passwd.passwd_len < 0 ||
            param->sta_passwd.passwd_len >= (int)sizeof(s_new_cfg.sta.password)) {
            esp_blufi_send_error_info(ESP_BLUFI_DATA_FORMAT_ERROR);
            break;
        }
        memset(s_new_cfg.sta.password, 0, sizeof(s_new_cfg.sta.password));
        memcpy(s_new_cfg.sta.password, param->sta_passwd.passwd, param->sta_passwd.passwd_len);
        break;
    case ESP_BLUFI_EVENT_REQ_CONNECT_TO_AP:
        if (s_new_cfg.sta.ssid[0] == '\0' ||
            esp_wifi_set_config(WIFI_IF_STA, &s_new_cfg) != ESP_OK) {
            send_wifi_report(ESP_BLUFI_STA_CONN_FAIL);
            break;
        }
        ESP_LOGI(TAG, "new network from the phone: %s", (const char *)s_new_cfg.sta.ssid);
        refresh_config();
        s_retry_ms = RETRY_MIN_MS;
        s_phone_request = true;
        s_phone_failed = false;
        s_phone_tries = 0;
        connect_now();
        notify(NIL_NET_EVENT_STATUS);
        break;
    case ESP_BLUFI_EVENT_REQ_DISCONNECT_FROM_AP:
    case ESP_BLUFI_EVENT_DEAUTHENTICATE_STA:
        esp_wifi_disconnect();
        break;
    case ESP_BLUFI_EVENT_GET_WIFI_STATUS:
        send_wifi_report(s_online ? ESP_BLUFI_STA_CONN_SUCCESS
                         : s_attempting ? ESP_BLUFI_STA_CONNECTING : ESP_BLUFI_STA_CONN_FAIL);
        break;
    case ESP_BLUFI_EVENT_GET_WIFI_LIST: {
        wifi_scan_config_t scan = { 0 };
        if (esp_wifi_scan_start(&scan, false) != ESP_OK) {
            esp_blufi_send_error_info(ESP_BLUFI_WIFI_SCAN_FAIL);
        }
        break;
    }
    case ESP_BLUFI_EVENT_RECV_SLAVE_DISCONNECT_BLE:
        esp_blufi_disconnect();
        break;
    case ESP_BLUFI_EVENT_REPORT_ERROR:
        esp_blufi_send_error_info(param->report_error.state);
        break;
    default:
        break;
    }
}

static esp_blufi_callbacks_t s_blufi_callbacks = {
    .event_cb = blufi_event,
    .negotiate_data_handler = nil_blufi_negotiate,
    .encrypt_func = nil_blufi_encrypt,
    .decrypt_func = nil_blufi_decrypt,
    .checksum_func = nil_blufi_checksum,
};

static void host_reset(int reason) {
    ESP_LOGE(TAG, "NimBLE reset: %d", reason);
}

static void host_sync(void) {
    if (esp_blufi_profile_init() == 0) {
        s_profile_initialized = true;
    } else {
        s_provision_failed = true;
        notify(NIL_NET_EVENT_STATUS);
    }
}

static void host_task(void *arg) {
    (void)arg;
    nimble_port_run();
    if (s_host_stopped) xSemaphoreGive(s_host_stopped);
    nimble_port_freertos_deinit();
}

static esp_err_t host_start(void) {
    esp_err_t err = esp_blufi_register_callbacks(&s_blufi_callbacks);
    if (err != ESP_OK) return err;
    err = nimble_port_init();
    if (err != ESP_OK) return err;
    s_host_initialized = true;
    s_host_stopped = xSemaphoreCreateBinary();
    if (!s_host_stopped) return ESP_ERR_NO_MEM;
    ble_hs_cfg.reset_cb = host_reset;
    ble_hs_cfg.sync_cb = host_sync;
    ble_hs_cfg.gatts_register_cb = esp_blufi_gatt_svr_register_cb;
    if (esp_blufi_gatt_svr_init() != 0) return ESP_FAIL;
    s_gatt_initialized = true;
    if (ble_svc_gap_device_name_set(NIL_NET_DEVICE_NAME) != 0) return ESP_FAIL;
    esp_blufi_btc_init();
    s_btc_initialized = true;
    err = esp_nimble_enable(host_task);
    if (err == ESP_OK) s_host_running = true;
    return err;
}

static void host_stop(void) {
    s_phone = false;
    s_phone_request = false;
    nil_blufi_security_deinit();
    if (s_host_initialized) {
        if (s_profile_initialized) esp_blufi_adv_stop();
        if (s_gatt_initialized) {
            esp_blufi_gatt_svr_deinit();
            s_gatt_initialized = false;
        }
        bool stopped = !s_host_running;
        if (s_host_running) {
            if (nimble_port_stop() == 0) {
                xSemaphoreTake(s_host_stopped, portMAX_DELAY);
                stopped = true;
            } else {
                ESP_LOGE(TAG, "nimble_port_stop failed");
            }
        }
        if (stopped) nimble_port_deinit();
        s_host_running = false;
        if (s_profile_initialized) {
            esp_blufi_profile_deinit();
            s_profile_initialized = false;
        }
        if (s_btc_initialized) {
            esp_blufi_btc_deinit();
            s_btc_initialized = false;
        }
        s_host_initialized = false;
    }
    if (s_host_stopped) {
        vSemaphoreDelete(s_host_stopped);
        s_host_stopped = NULL;
    }
}

static unsigned free_heap(void) {
    return (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
}

// ---------------------------------------------------------------- public
esp_err_t nil_net_init(nil_net_cb_t cb) {
    s_cb = cb;
    setenv("TZ", "CST-8", 1);
    tzset();
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    if (!esp_netif_create_default_wifi_sta()) return ESP_ERR_NO_MEM;
    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&wcfg);
    if (err != ESP_OK) return err;
    err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL, NULL);
    if (err == ESP_OK) {
        err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_event, NULL, NULL);
    }
    const esp_timer_create_args_t targs = { .callback = retry_cb, .name = "nil_wifi_retry" };
    if (err == ESP_OK) err = esp_timer_create(&targs, &s_retry);
    if (err == ESP_OK) err = esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) return err;

    refresh_config();
    s_ready = true;
    return ESP_OK;
}

esp_err_t nil_net_wifi_start(void) {
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    if (s_started) return ESP_OK;
    s_retry_ms = RETRY_MIN_MS;
    s_started = true;
    esp_err_t err = esp_wifi_start();
    if (err != ESP_OK) s_started = false;
    return err;
}

esp_err_t nil_net_wifi_stop(void) {
    if (!s_started) return ESP_OK;
    // Ignore station events generated by intentional shutdown.
    s_started = false;
    esp_err_t err = esp_wifi_stop();
    if (err != ESP_OK) {
        s_started = true;
        return err;
    }
    if (s_sntp_started) {
        esp_netif_sntp_deinit();
        s_sntp_started = false;
    }
    esp_timer_stop(s_retry);
    s_online = false;
    s_attempting = false;
    set_ip("");
    notify(NIL_NET_EVENT_STATUS);
    return ESP_OK;
}

void nil_net_sync_time(void) {
    if (!s_online || !s_started || s_sntp_started) return;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        2, ESP_SNTP_SERVER_LIST("ntp.aliyun.com", "pool.ntp.org"));
    cfg.wait_for_sync = false;
    cfg.sync_cb = time_synced;
    esp_err_t err = esp_netif_sntp_init(&cfg);
    s_sntp_started = err == ESP_OK;
    if (err != ESP_OK) ESP_LOGW(TAG, "SNTP init failed: %s", esp_err_to_name(err));
}

bool nil_net_configured(void) {
    return s_ready && s_configured;
}

void nil_net_status(nil_net_status_t *out) {
    out->configured = s_configured;
    out->online = s_online;
    out->connecting = s_started && s_configured && !s_online;
    out->provisioning = s_provisioning;
    out->phone = s_phone;
    out->provision_failed = s_provision_failed;
    out->phone_failed = s_phone_failed;
    taskENTER_CRITICAL(&s_mux);
    memcpy(out->ssid, s_ssid, sizeof(out->ssid));
    memcpy(out->ip, s_ip, sizeof(out->ip));
    taskEXIT_CRITICAL(&s_mux);
}

bool nil_net_online(void) {
    return s_online;
}

bool nil_net_provisioning(void) {
    return s_provisioning;
}

void nil_net_release_bluetooth(void) {
    unsigned before = free_heap();
    esp_err_t err = esp_bt_mem_release(ESP_BT_MODE_BLE);
    if (err != ESP_OK) ESP_LOGW(TAG, "Bluetooth RAM release failed: %s", esp_err_to_name(err));
    else ESP_LOGI(TAG, "Bluetooth RAM released: +%u bytes", free_heap() - before);
}

esp_err_t nil_net_provision_start(void) {
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    if (s_provisioning) return ESP_OK;
    s_provision_failed = false;
    esp_err_t err = nil_net_wifi_start();
    if (err != ESP_OK) {
        s_provision_failed = true;
        notify(NIL_NET_EVENT_STATUS);
        return err;
    }
    ESP_LOGI(TAG, "BLUFI start, heap %u", free_heap());
    err = host_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BLUFI start failed: %s", esp_err_to_name(err));
        host_stop();
        s_provision_failed = true;
    } else {
        s_provisioning = true;
    }
    notify(NIL_NET_EVENT_STATUS);
    return err;
}

void nil_net_provision_stop(void) {
    if (!s_provisioning && !s_host_initialized) return;
    s_provisioning = false;
    host_stop();
    ESP_LOGI(TAG, "BLUFI stopped, heap %u", free_heap());
    notify(NIL_NET_EVENT_STATUS);
}

void nil_net_forget(void) {
    if (!s_ready) return;
    s_configured = false;
    s_phone_request = false;
    s_phone_failed = false;
    s_reconnect = false;
    esp_timer_stop(s_retry);
    esp_wifi_disconnect();
    wifi_config_t empty = { 0 };
    esp_wifi_set_config(WIFI_IF_STA, &empty);
    refresh_config();
    ESP_LOGI(TAG, "saved network erased");
    notify(NIL_NET_EVENT_STATUS);
}
