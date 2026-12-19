// main/nil_net.h - Wi-Fi station, network time and Bluetooth (BLUFI) Wi-Fi setup.
//
// The cloud worker powers Wi-Fi on for scheduled work. During a connection
// window the station retries with back-off; setup mode keeps its station on. A network sent from the phone gets three
// attempts; then the phone is told it failed and the device waits for another.
// The clock follows SNTP (ntp.aliyun.com, pool.ntp.org) in Asia/Shanghai (UTC+8).
// BLUFI runs only while the Wi-Fi page is open: the phone mini program
// "蓝牙配网-FoloToy AI PASSPORT" finds the device as BLUFI_NilPassport and sends
// the network name and password, which the Wi-Fi driver keeps in NVS.
//
// The callback runs on system tasks (event loop, SNTP, timers): enqueue only.
// In normal mode the cloud worker owns the station lifecycle after init.
// In setup mode the input task owns provisioning; status reads are safe anywhere.
#pragma once

#include "nil_member.h"

#include "esp_err.h"
#include <stdbool.h>

/* NIL_NET_DEVICE_NAME comes from nil_member.h */
typedef enum {
    NIL_NET_EVENT_STATUS = 0,   // something in nil_net_status_t changed
    NIL_NET_EVENT_TIME,         // the clock was set (or corrected) from the network
} nil_net_event_t;

typedef void (*nil_net_cb_t)(nil_net_event_t event);

typedef struct {
    bool configured;        // a network is saved
    bool connecting;        // configured but not online yet
    bool online;            // connected with an IP address
    bool provisioning;      // BLUFI is advertising or connected
    bool phone;             // a phone is connected over BLUFI
    bool provision_failed;  // BLUFI could not start
    bool phone_failed;      // the network sent from the phone failed PHONE_TRIES times
    char ssid[33];
    char ip[16];
} nil_net_status_t;

esp_err_t nil_net_init(nil_net_cb_t cb);
bool nil_net_configured(void);
esp_err_t nil_net_wifi_start(void);
esp_err_t nil_net_wifi_stop(void);
void nil_net_sync_time(void);
void nil_net_status(nil_net_status_t *out);
bool nil_net_online(void);
bool nil_net_provisioning(void);

// Start or stop BLUFI. Stopping keeps the Wi-Fi connection.
// Before nil_net_init(): give Bluetooth's reserved RAM to the heap for good.
// Provisioning is then unavailable until the next restart.
void nil_net_release_bluetooth(void);
esp_err_t nil_net_provision_start(void);
void nil_net_provision_stop(void);

// Disconnect and erase the saved network.
void nil_net_forget(void);
