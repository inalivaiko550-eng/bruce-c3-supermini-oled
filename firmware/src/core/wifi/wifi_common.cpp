#include "core/wifi/wifi_common.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/powerSave.h"
#include "core/radio_mem.h"
#include "core/ram_profile.h"
#include "core/settings.h"
#include "core/utils.h"
#include "core/wifi/wifi_mac.h"
#include "esp_wifi.h"
#include "modules/ble/ble_common.h"
#include <array>
#include <esp_event.h>
#include <esp_netif.h>
#include <globals.h>

static TaskHandle_t timezoneTaskHandle = NULL;
static bool wifiTransitioning = false;

esp_err_t wifiRawTx(wifi_interface_t ifx, const void *frame, int len, uint8_t retries) {
    esp_err_t err = esp_wifi_80211_tx(ifx, frame, len, false);
    for (uint8_t i = 0; err == ESP_ERR_NO_MEM && i < retries; i++) {
        vTaskDelay(1); // let the driver drain TX buffers and retry
        err = esp_wifi_80211_tx(ifx, frame, len, false);
    }
    return err;
}

// Cap TX power: 52 = 13 dBm (80 = 20 dBm). The ESP32-C3 SuperMini sits in a closed
// case next to the battery/boost, so 20 dBm continuous TX in deauth loops gets very hot.
// 13 dBm still gives solid in-room range with much lower current draw.
static constexpr int8_t WIFI_TX_POWER_QDBM = 52;

void wifiApplyRegionEU() {
    wifi_country_t current;
    if (esp_wifi_get_country(&current) != ESP_OK) return; // driver not initialised yet
    if (current.cc[0] == 'E' && current.cc[1] == 'U' && current.schan == 1 && current.nchan == 13 &&
        current.policy == WIFI_COUNTRY_POLICY_MANUAL) {
        return;
    }

    wifi_country_t eu = {};
    eu.cc[0] = 'E';
    eu.cc[1] = 'U';
    eu.cc[2] = '\0';
    eu.schan = 1;
    eu.nchan = 13; // EU 2.4 GHz: channels 1..13 (12 and 13 are allowed)
    eu.max_tx_power = 13;
    eu.policy = WIFI_COUNTRY_POLICY_MANUAL;

    esp_err_t err = esp_wifi_set_country(&eu);
    if (err == ESP_OK) {
        Serial.println("[WIFI] region EU applied (ch 1-13)");
    } else {
        Serial.printf("[WIFI] region EU failed: 0x%x (%s)\n", err, esp_err_to_name(err));
    }
}

// Apply the EU region right after every mode change, before esp_wifi_start()
// (and therefore before the first scan/softAP). The linker wraps esp_wifi_set_mode
// via -Wl,--wrap=esp_wifi_set_mode in the board ini, so this covers all modules,
// including ones that call the IDF API directly.
extern "C" esp_err_t __real_esp_wifi_set_mode(wifi_mode_t mode);
extern "C" esp_err_t __wrap_esp_wifi_set_mode(wifi_mode_t mode) {
    esp_err_t err = __real_esp_wifi_set_mode(mode);
    if (err == ESP_OK && mode != WIFI_MODE_NULL) { wifiApplyRegionEU(); }
    return err;
}

// esp_wifi_set_max_tx_power() only works AFTER esp_wifi_start(); earlier calls return
// ESP_ERR_WIFI_NOT_STARTED and the radio silently stays at 20 dBm. Wrap start as well
// so every Wi-Fi bring-up (including re-init after WiFi OFF) gets the capped TX power.
extern "C" esp_err_t __real_esp_wifi_start(void);
extern "C" esp_err_t __wrap_esp_wifi_start(void) {
    esp_err_t err = __real_esp_wifi_start();
    if (err == ESP_OK) {
        wifiApplyRegionEU();
        esp_err_t perr = esp_wifi_set_max_tx_power(WIFI_TX_POWER_QDBM);
        if (perr != ESP_OK) {
            Serial.printf("[WIFI] set tx power failed: %s\n", esp_err_to_name(perr));
        }
    }
    return err;
}

// ---------------------------------------------------------------------------
// Attack anonymity helpers (Config > Custom > Anon Attacks)
// ---------------------------------------------------------------------------
static void wifiGenerateAnonMac(uint8_t mac[6]) {
    esp_fill_random(mac, 6);
    mac[0] = (mac[0] & 0xFE) | 0x02; // locally administered, unicast
}

static bool wifiWriteIfMac(wifi_interface_t ifx, const uint8_t mac[6]) {
    if (esp_wifi_set_mac(ifx, mac) == ESP_OK) return true;
    // The interface may already be enabled: stop the radio, set the MAC, start again.
    if (esp_wifi_stop() != ESP_OK) return false;
    esp_err_t err = esp_wifi_set_mac(ifx, mac);
    esp_wifi_start(); // wrapped: re-applies EU region + TX cap
    return err == ESP_OK;
}

bool wifiAnonSetMac(wifi_interface_t ifx, const uint8_t mac[6]) {
    if (WiFi.getMode() == WIFI_MODE_NULL) return false;
    bool ok = wifiWriteIfMac(ifx, mac);
    if (ok) {
        Serial.printf(
            "[WIFI] anon: %s MAC = %02X:%02X:%02X:%02X:%02X:%02X\n", ifx == WIFI_IF_AP ? "AP" : "STA", mac[0],
            mac[1], mac[2], mac[3], mac[4], mac[5]
        );
    }
    return ok;
}

bool wifiAnonRandomizeMac(wifi_interface_t ifx, bool force) {
    if (!force && !bruceConfig.anonAttacks) return false;
    uint8_t mac[6];
    wifiGenerateAnonMac(mac);
    return wifiAnonSetMac(ifx, mac);
}

void wifiAnonRandomHostname() {
    if (!bruceConfig.anonAttacks) return;
    char host[24];
    snprintf(host, sizeof(host), "android-%08lx", (unsigned long)esp_random());
    if (WiFi.setHostname(host)) { Serial.printf("[WIFI] anon: hostname %s\n", host); }
}

// Random SSID that looks like an ordinary phone / hotspot / router name.
String wifiAnonRandomSSID() {
    char buf[32];
    uint32_t r = esp_random();
    switch (r % 5) {
        case 0: snprintf(buf, sizeof(buf), "AndroidAP%04X", (unsigned)(r >> 8) & 0xFFFF); break;
        case 1: snprintf(buf, sizeof(buf), "DIRECT-%02X-HP%04X", (unsigned)(r >> 8) & 0xFF, (unsigned)(r >> 16) & 0xFFFF); break;
        case 2: snprintf(buf, sizeof(buf), "TP-Link_%04X", (unsigned)(r >> 8) & 0xFFFF); break;
        case 3: snprintf(buf, sizeof(buf), "HUAWEI-%04X", (unsigned)(r >> 8) & 0xFFFF); break;
        default: snprintf(buf, sizeof(buf), "iPhone%02X", (unsigned)(r >> 8) & 0xFF); break;
    }
    return String(buf);
}

void ensureWifiPlatform() {
    static bool netifInitialized = false;
    static bool eventLoopCreated = false;
    static portMUX_TYPE platformMux = portMUX_INITIALIZER_UNLOCKED;

    portENTER_CRITICAL(&platformMux);
    bool needNetif = !netifInitialized;
    bool needLoop = !eventLoopCreated;
    portEXIT_CRITICAL(&platformMux);

    if (needNetif) {
        ESP_ERROR_CHECK(esp_netif_init());
        portENTER_CRITICAL(&platformMux);
        netifInitialized = true;
        portEXIT_CRITICAL(&platformMux);
    }

    if (needLoop) {
        esp_err_t err = esp_event_loop_create_default();
        if (err != ESP_ERR_INVALID_STATE) { ESP_ERROR_CHECK(err); }
        portENTER_CRITICAL(&platformMux);
        eventLoopCreated = true;
        portEXIT_CRITICAL(&platformMux);
    }
}

bool _wifiConnect(const String &ssid, int encryption, int32_t channel, const uint8_t *bssid) {
    String password = bruceConfig.getWifiPassword(ssid);
    if (password == "" && encryption > 0) { password = keyboard(password, 63, "Network Password:", true); }
    if (password == "\x1B") return false;
    bool connected = _connectToWifiNetwork(ssid, password, channel, bssid);
    bool retry = false;

    while (!connected) {
        wakeUpScreen();

        options = {
            {"Retry",  [&]() { retry = true; } },
            {"Cancel", [&]() { retry = false; }},
        };
        loopOptions(options);

        if (!retry) {
            wifiDisconnect();
            return false;
        }

        password = keyboard(password, 63, "Network Password:", true);
        if (password == "\x1B") {
            wifiDisconnect();
            return false;
        }
        connected = _connectToWifiNetwork(ssid, password, channel, bssid);
    }

    if (connected) {
        wifiConnected = true;
        wifiIP = WiFi.localIP().toString();
        bruceConfig.addWifiCredential(ssid, password);

        // Start timezone update in background if not already running
        if (timezoneTaskHandle == NULL) {
            xTaskCreate(updateTimezoneTask, "updateTimezone", 4096, NULL, 1, &timezoneTaskHandle);
        }
    }

    delay(200);
    return connected;
}

bool _connectToWifiNetwork(const String &ssid, const String &pwd, int32_t channel, const uint8_t *bssid) {
    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        if (BLEConnected) {
            displayWarning("Board with no PSRAM, closing BLE Stack");
            vTaskDelay(700 / portTICK_PERIOD_MS);
        }
        stopBLEStack();
        vTaskDelay(300 / portTICK_PERIOD_MS);
    }

    RAM_LOG("wifi pre-mode"); // Wi-Fi is already up from the menu scan by this point
    drawMainBorderWithTitle("WiFi Connect");
    padprintln("");
    padprint("Connecting to: " + ssid + ".");
    WiFi.mode(WIFI_MODE_STA);
    RAM_LOG("wifi post-mode");
    vTaskDelay(10 / portTICK_PERIOD_MS);
    wifiAnonRandomizeMac(WIFI_IF_STA); // random STA MAC + hostname in anon mode
    wifiAnonRandomHostname();
    WiFi.begin(ssid.c_str(), pwd.length() > 0 ? pwd.c_str() : NULL, channel, bssid);

    int i = 1;
    while (!WiFi.isConnected()) {
        if (tft.getCursorX() >= tftWidth - 12) {
            padprintln("");
            padprint("");
        }
        tft.print(".");
        Serial.print(".");

        if (i > 20) {
            displayError("Wifi Offline");
            vTaskDelay(500 / portTICK_RATE_MS);
            break;
        }

        vTaskDelay(500 / portTICK_RATE_MS);
        i++;
    }

    return WiFi.isConnected();
}

bool _setupAP() {
    IPAddress AP_GATEWAY(172, 0, 0, 1);
    WiFi.softAPConfig(AP_GATEWAY, AP_GATEWAY, IPAddress(255, 255, 255, 0));
    WiFi.softAP(bruceConfig.wifiAp.ssid, bruceConfig.wifiAp.pwd, 6, 0, 4, false);
    wifiIP = WiFi.softAPIP().toString(); // update global var
    Serial.println("IP: " + wifiIP);
    wifiConnected = true;
    return true;
}

void wifiDisconnect() {
    wifiTransitioning = true;

    wifi_mode_t mode = WiFi.getMode();
    if (mode & WIFI_MODE_AP) {
        WiFi.softAPdisconnect();
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
    if (mode & WIFI_MODE_STA) {
        WiFi.disconnect(false, true);
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
#ifndef CONFIG_IDF_TARGET_ESP32P4
    if (mode != WIFI_MODE_NULL) {
        WiFi.mode(WIFI_OFF);
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
#endif

    wifiConnected = false;
    wifiTransitioning = false;
}

bool wifiConnectMenu(wifi_mode_t mode) {
    if (WiFi.isConnected()) return false; // safeguard

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    // Check if WiFi is in transition
    if (wifiTransitioning) {
        displayTextLine("WiFi busy, please wait...");
        vTaskDelay(500 / portTICK_PERIOD_MS);
        return false;
    }

    switch (mode) {
        case WIFI_AP: // access point
            WiFi.mode(WIFI_AP);
            return _setupAP();
            break;

        case WIFI_STA: { // station mode
            int nets;
            if (!radioHasMemForWifi()) {
                displayError("Low RAM: free BLE/SD first", true);
                return false;
            }
            WiFi.mode(WIFI_MODE_STA);

            // wifiMACMenu();
            applyConfiguredMAC();

            bool refresh_scan = false;
            do {
                displayTextLine("Scanning..");
                nets = WiFi.scanNetworks();

                String selSsid = "";
                int selEnc = 0;
                int32_t selCh = 0;
                uint8_t selBssid[6] = {0};
                bool selHidden = false;

                options = {};
                for (int i = 0; i < nets; i++) {
                    if (options.size() < 250) {
                        String ssid = WiFi.SSID(i);
                        int encryptionType = WiFi.encryptionType(i);
                        int32_t rssi = WiFi.RSSI(i);
                        int32_t ch = WiFi.channel(i);
                        uint8_t *bssidPtr = WiFi.BSSID(i);
                        std::array<uint8_t, 6> bssidArr;
                        if (bssidPtr) memcpy(bssidArr.data(), bssidPtr, 6);

                        // Check if the network is secured
                        String encryptionPrefix = (encryptionType == WIFI_AUTH_OPEN) ? "" : "#";
                        String encryptionTypeStr;
                        switch (encryptionType) {
                            case WIFI_AUTH_OPEN: encryptionTypeStr = "Open"; break;
                            case WIFI_AUTH_WEP: encryptionTypeStr = "WEP"; break;
                            case WIFI_AUTH_WPA_PSK: encryptionTypeStr = "WPA/PSK"; break;
                            case WIFI_AUTH_WPA2_PSK: encryptionTypeStr = "WPA2/PSK"; break;
                            case WIFI_AUTH_WPA_WPA2_PSK: encryptionTypeStr = "WPA/WPA2/PSK"; break;
                            case WIFI_AUTH_WPA2_ENTERPRISE: encryptionTypeStr = "WPA2/Enterprise"; break;
                            case WIFI_AUTH_WPA3_PSK: encryptionTypeStr = "WPA3/PSK"; break;
                            case WIFI_AUTH_WPA2_WPA3_PSK: encryptionTypeStr = "WPA2/WPA3/PSK"; break;
                            default: encryptionTypeStr = "Unknown"; break;
                        }

                        String optionText = encryptionPrefix + ssid + "(" + String(rssi) + "|" +
                                            encryptionTypeStr + "|ch." + String(ch) + ")";

                        options.push_back(
                            {optionText.c_str(),
                             [&selSsid, &selEnc, &selCh, &selBssid, ssid, encryptionType, ch, bssidArr]() {
                                 selSsid = ssid;
                                 selEnc = encryptionType;
                                 selCh = ch;
                                 memcpy(selBssid, bssidArr.data(), 6);
                             }}
                        );
                    }
                }
                WiFi.scanDelete();
                options.push_back({"Hidden SSID", [&selHidden]() { selHidden = true; }});
                addOptionToMainMenu();

                loopOptions(options);
                options.clear();

                if (returnToMenu) {
                    refresh_scan = false;
                } else if (selHidden) {
                    String __ssid = keyboard("", 32, "Your SSID");
                    if (__ssid != "\x1B") _wifiConnect(__ssid.c_str(), 8);
                    refresh_scan = false;
                } else if (selSsid != "") {
                    _wifiConnect(selSsid, selEnc, selCh, selBssid);
                    refresh_scan = false;
                } else if (check(EscPress)) {
                    refresh_scan = true;
                } else {
                    refresh_scan = false;
                }
            } while (refresh_scan);
        } break;

        case WIFI_AP_STA: // repeater mode
                          // _setupRepeater();
            break;

        default: // error handling
            Serial.println("Unknown wifi mode: " + String(mode));
            break;
    }

    if (returnToMenu) {
        wifiDisconnect(); // Forced turning off the wifi module if exiting back to the menu
        return false;
    }
    return wifiConnected;
}

void wifiConnectTask(void *pvParameters) {
    if (WiFi.isConnected()) return;

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    // Check if WiFi is in transition
    if (wifiTransitioning) {
        vTaskDelete(NULL);
        return;
    }

    // No-PSRAM guard: don't bring Wi-Fi up if the contiguous DMA block is too
    // small (e.g. BLE already active) — the scan would half-init the driver and
    // crash on teardown. Silent bail: this is a background auto-connect task.
    if (!radioHasMemForWifi()) {
        vTaskDelete(NULL);
        return;
    }

    WiFi.mode(WIFI_MODE_STA);
    int nets = WiFi.scanNetworks();
    String ssid;
    String pwd;

    for (int i = 0; i < nets; i++) {
        ssid = WiFi.SSID(i);
        pwd = bruceConfig.getWifiPassword(ssid);
        // An empty password only means "unknown network" for secured APs: known open
        // networks are stored with an empty password and must be joined without one.
        bool knownOpenNet = WiFi.encryptionType(i) == WIFI_AUTH_OPEN && bruceConfig.hasWifiCredential(ssid);
        if (pwd == "" && !knownOpenNet) continue;

        int32_t ch = WiFi.channel(i);
        uint8_t *bssid = WiFi.BSSID(i);
        WiFi.begin(ssid.c_str(), pwd.length() > 0 ? pwd.c_str() : NULL, ch, bssid);
        for (int i = 0; i < 50; i++) {
            if (WiFi.isConnected()) {
                wifiConnected = true;
                wifiIP = WiFi.localIP().toString();

                // Start timezone update in background if not already running
                if (timezoneTaskHandle == NULL) {
                    xTaskCreate(updateTimezoneTask, "updateTimezone", 4096, NULL, 1, &timezoneTaskHandle);
                }
                drawStatusBar();
                break;
            }
            vTaskDelay(100 / portTICK_RATE_MS);
        }
    }
    WiFi.scanDelete();

    vTaskDelete(NULL);
    return;
}

String checkMAC() { return String(WiFi.macAddress()); }

bool wifiConnecttoKnownNet(void) {
    if (WiFi.isConnected()) return true; // safeguard

    if (FORCE_RADIO_TEARDOWN_ON_SWITCH) {
        stopBLEStack();
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    // Check if WiFi is in transition
    if (wifiTransitioning) {
        displayTextLine("WiFi busy, please wait...");
        vTaskDelay(500 / portTICK_PERIOD_MS);
        return false;
    }

    // No-PSRAM guard: refuse before the scan brings Wi-Fi up in low memory.
    if (!radioHasMemForWifi()) {
        displayError("Low RAM: free BLE/SD first", true);
        return false;
    }

    bool result = false;
    int nets;
    // WiFi.mode(WIFI_MODE_STA);
    displayTextLine("Scanning Networks..");
    WiFi.disconnect(true, true);
    vTaskDelay(10 / portTICK_PERIOD_MS);
    nets = WiFi.scanNetworks();
    for (int i = 0; i < nets; i++) {
        vTaskDelay(10 / portTICK_PERIOD_MS);
        String ssid = WiFi.SSID(i);
        String password = bruceConfig.getWifiPassword(ssid);
        if (password != "") {
            Serial.println("Connecting to: " + ssid);
            result = _connectToWifiNetwork(ssid, password);
        }
        // Maybe it finds a known network and can't connect, then try the next
        // until it gets connected (or not)
        if (result) {
            Serial.println("Connected to: " + ssid);
            break;
        }
    }
    if (WiFi.isConnected()) {
        wifiConnected = true;
        wifiIP = WiFi.localIP().toString();

        // Start timezone update in background if not already running
        if (timezoneTaskHandle == NULL) {
            xTaskCreate(updateTimezoneTask, "updateTimezone", 4096, NULL, 1, &timezoneTaskHandle);
        }
    }
    return result;
}

void updateTimezoneTask(void *pvParameters) {
    // Wait a bit for connection to stabilize before updating timezone
    vTaskDelay(5000 / portTICK_PERIOD_MS);

    // Only update timezone if WiFi is still connected
    if (WiFi.isConnected() && wifiConnected) { updateClockTimezone(); }

    // Clear the task handle before deleting
    timezoneTaskHandle = NULL;
    vTaskDelete(NULL);
}
