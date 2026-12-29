/**
 * ble_jammer.cpp — native BLE advertising flooder for Bruce (LITE / built-in radio).
 *
 * Continuously broadcasts randomized BLE advertising packets while rotating the
 * Bluetooth MAC address every packet. It is an advertising-channel flood (the same
 * mechanism as BLE Spam), implemented with NimBLE on the internal radio — no NRF24.
 *
 * UI (128x64 mono):
 *   y=0..12   status bar
 *   y=13..28  title "BLE JAMMER"
 *   y=30/39/48 Pkts / Rate / Temp rows
 *   y=56      footer "SEL/ESC=Stop"
 */

#include "ble_jammer.h"
#include "ble_p4_compat.h"
#include <NimBLEDevice.h>
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/radio_mem.h"
#include "core/utils.h"
#include "modules/wifi/deauther.h"
#include <globals.h>
#ifdef CONFIG_BT_NIMBLE_ENABLED
#include "esp_mac.h"
#if __has_include("host/ble_hs.h")
#include "host/ble_hs.h"
#define BJ_HAS_BLE_HS_H 1
#endif
#endif
#include <esp_random.h>

// Advertising burst/gap timing: short active bursts separated by a quick stop/restart
// so the payload and MAC can be replaced for every single packet.
static constexpr uint32_t BJ_ADV_MS = 3;
static constexpr uint32_t BJ_UI_MS = 250;

static String bjFit(const String &text, int maxWidth) {
    int maxChars = maxWidth / (LW * FP);
    if (maxChars < 1) maxChars = 1;
    if ((int)text.length() <= maxChars) return text;
    if (maxChars <= 3) return text.substring(0, maxChars);
    return text.substring(0, maxChars - 3) + "...";
}

static void bjHeader(const String &title, const String &right, bool clear) {
#ifdef MONOCHROME_DISPLAY
    if (clear) {
        tft.fillScreen(bruceConfig.bgColor);
        drawStatusBar();
    }
    tft.fillRect(0, 13, tftWidth, LH * 2, bruceConfig.bgColor);
    tft.setTextSizeXY(1, 2); // 6x16 condensed title
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    int rightW = right.length() ? (right.length() * LW * FP + 4) : 0;
    String t = title;
    t.toUpperCase();
    tft.drawString(bjFit(t, tftWidth - 6 - rightW), 3, 13, 1);
    tft.setTextSize(FP);
    if (right.length()) tft.drawRightString(bjFit(right, tftWidth / 2), tftWidth - 3, 17, 1);
#else
    if (clear) drawMainBorderWithTitle(title);
    if (right.length()) {
        tft.setTextSize(FP);
        tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
        tft.drawRightString(right, tftWidth - 6, 16, 1);
    }
#endif
}

static void bjRow(int row, const String &text) {
#ifdef MONOCHROME_DISPLAY
    int y = 30 + row * 9;
    tft.fillRect(0, y, tftWidth, LH * FP, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawString(bjFit(text, tftWidth - 6), 4, y, 1);
#else
    tft.fillRect(4, 34 + row * 12, tftWidth - 8, LH * FP, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawString(bjFit(text, tftWidth - 8), 6, 34 + row * 12, 1);
#endif
}

static void bjFooter(const String &text) {
#ifdef MONOCHROME_DISPLAY
    tft.fillRect(0, 56, tftWidth, LH * FP, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawCentreString(bjFit(text, tftWidth - 6), tftWidth / 2, 56, 1);
#else
    tft.fillRect(0, tftHeight - LH * FP, tftWidth, LH * FP, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawCentreString(bjFit(text, tftWidth - 6), tftWidth / 2, tftHeight - LH * FP, 1);
#endif
}

static void bjApplyRandomMac() {
    uint8_t mac[6];
    uint32_t r1 = esp_random();
    uint32_t r2 = esp_random();
    mac[0] = (uint8_t)(r1 & 0xFF);
    mac[1] = (uint8_t)((r1 >> 8) & 0xFF);
    mac[2] = (uint8_t)((r1 >> 16) & 0xFF);
    mac[3] = (uint8_t)((r1 >> 24) & 0xFF);
    mac[4] = (uint8_t)(r2 & 0xFF);
    mac[5] = (uint8_t)((r2 >> 8) & 0xFF);
    mac[0] = (mac[0] & 0xFE) | 0x02; // locally administered unicast

#ifdef CONFIG_BT_NIMBLE_ENABLED
    esp_iface_mac_addr_set(mac, ESP_MAC_BT);
    // NimBLE keeps its own random address (little-endian, MSBs set for random static).
    uint8_t addr_le[6];
    addr_le[0] = mac[5] | 0xC0;
    addr_le[1] = mac[4];
    addr_le[2] = mac[3];
    addr_le[3] = mac[2];
    addr_le[4] = mac[1];
    addr_le[5] = mac[0];
#ifdef BJ_HAS_BLE_HS_H
    ble_hs_id_set_rnd(addr_le);
#endif
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
#else
    (void)mac;
#endif
}

static void bjBuildRandomAdvertisement(BLEAdvertisementData &adv) {
    adv.clearData();

    // Flags: general discoverable + BR/EDR not supported.
    adv.setFlags(0x06);

    // Random manufacturer-specific data: 4..26 payload bytes.
    uint8_t packet[31];
    size_t i = 0;
    uint8_t dataLen = (uint8_t)(4 + (esp_random() % 23)); // 4..26
    packet[i++] = (uint8_t)(dataLen + 1);                 // AD length = type + data
    packet[i++] = 0xFF;                                   // manufacturer specific data
    for (uint8_t j = 0; j < dataLen; j++) { packet[i++] = (uint8_t)(esp_random() & 0xFF); }
    adv.addData(packet, i);
}

static void bjDeinit(NimBLEAdvertising *pAdv) {
    if (pAdv) {
        pAdv->stop();
        vTaskDelay(5 / portTICK_PERIOD_MS);
    }
#ifdef CONFIG_BT_NIMBLE_ENABLED
    // Restore the shared static own-address type before tearing down the NimBLE host.
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC);
#endif
    BLEDevice::deinit();
}

void bleJammerMenu() {
    if (!radioHasMemForBle()) {
        displayError("Low RAM: free WiFi/SD first", true);
        return;
    }

    // Drop any stale button events so we don't stop immediately.
    SelPress = false;
    EscPress = false;
    PrevPress = false;
    NextPress = false;

    BLEDevice::init("");
    vTaskDelay(10 / portTICK_PERIOD_MS);

    NimBLEAdvertising *pAdv = BLEDevice::getAdvertising();
    if (!pAdv) {
        bjDeinit(nullptr);
        displayError("BLE init failed", true);
        return;
    }

    pAdv->setMinInterval(32); // 20 ms (BLE spec minimum)
    pAdv->setMaxInterval(48);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, ESP_PWR_LVL_P9);

    bjHeader("BLE JAMMER", "RUN", true);
    bjRow(0, "Pkts: 0");
    bjRow(1, "Rate: 0.0/s");
    bjRow(2, "Temp: --");
    bjFooter("SEL/ESC=Stop");

    uint32_t sent = 0;
    uint32_t windowPkts = 0;
    uint32_t windowStart = millis();
    uint32_t lastUi = millis();
    float rate = 0.0f;
    bool running = true;
    bool advertising = false;
    BLEAdvertisementData adv;
    BLEAdvertisementData emptyScanResponse;

    while (running) {
        if (check(SelPress) || check(EscPress)) break;

        if (advertising) {
            pAdv->stop();
            advertising = false;
        }

        bjApplyRandomMac();
        bjBuildRandomAdvertisement(adv);
        pAdv->setAdvertisementData(adv);
        pAdv->setScanResponseData(emptyScanResponse);
        if (pAdv->start()) {
            advertising = true;
            sent++;
            windowPkts++;
        }

        uint32_t burstStart = millis();
        while (millis() - burstStart < BJ_ADV_MS) {
            if (check(SelPress) || check(EscPress)) {
                running = false;
                break;
            }
            deauthThermalGuard();
            vTaskDelay(1);
        }

        uint32_t now = millis();
        if (now - windowStart >= 1000) {
            rate = (float)windowPkts * 1000.0f / (float)(now - windowStart);
            windowPkts = 0;
            windowStart = now;
        }

        if (now - lastUi >= BJ_UI_MS) {
            lastUi = now;
            char buf[24];
            snprintf(buf, sizeof(buf), "Pkts: %lu", (unsigned long)sent);
            bjRow(0, buf);
            snprintf(buf, sizeof(buf), "Rate: %.1f/s", rate);
            bjRow(1, buf);
            float t = temperatureRead();
            if (t > -50.0f && t < 150.0f) snprintf(buf, sizeof(buf), "Temp: %.0fC", t);
            else snprintf(buf, sizeof(buf), "Temp: --");
            bjRow(2, buf);
        }
    }

    bjDeinit(pAdv);
    tft.fillScreen(bruceConfig.bgColor);
    vTaskDelay(50 / portTICK_PERIOD_MS);
}
