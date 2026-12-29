#include "wifi_commands.h"
#include "core/sd_functions.h"
#include "modules/wifi/wifi_recover.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h" //to return MAC addr
#include <globals.h>
#if !defined(LITE_VERSION)
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "modules/wifi/sniffer.h"
#include "modules/wifi/tcp_utils.h"
// #include "modules/wifi/responder.h"
#endif
uint32_t wifiCallback(cmd *c) {
    Command cmd(c);
    Argument statusArg = cmd.getArgument("status");
    String status = statusArg.getValue();
    status.trim();

    Argument ssidArg = cmd.getArgument("ssid");
    String ssid = ssidArg.getValue();
    ssid.trim();

    Argument pwdArg = cmd.getArgument("pwd");
    String pwd = pwdArg.getValue();
    pwd.trim();

    if (status == "off") {
        wifiDisconnect();
        return true;
    } else if (status == "on") {
        if (wifiConnected) {
            serialDevice->println("Wifi already connected");
            return true;
        }
        if (wifiConnecttoKnownNet()) return true;
        wifiDisconnect();
        return _setupAP();

    } else if (status == "add" && ssid != "" && pwd != "") {
        bruceConfig.addWifiCredential(ssid, pwd);
        return true;
    } else {
        serialDevice->println(
            "Invalid status: " + status +
            "\n"
            "Possible commands: \n"
            "-> wifi off (Disconnects Wifi)\n"
            "-> wifi on  (Connects to a known Wifi network. if there's no known network, starts in AP Mode)\n"
            "-> wifi add SSID Password (adds a network to the list)"
        );
        return false;
    }
}

uint32_t webuiCallback(cmd *c) {
    Command cmd(c);

    Argument arg = cmd.getArgument("noAp");
    bool noAp = arg.isSet();

    serialDevice->println(String("Starting Web UI ") + !noAp ? "AP" : "STA");
    serialDevice->println("Press ESC to quit");
    startWebUi(!noAp); // MEMO: will quit when check(EscPress)

    return true;
}
#if !defined(LITE_VERSION)
uint32_t snifferCallback(cmd *c) {
    sniffer_setup();

    return true;
}

uint32_t listenTCPCallback(cmd *c) {
    if (!wifiConnected) {
        Serial.println("Connect to a WiFi first.");
        return false;
    }

    listenTcpPort();

    return true;
}
#endif
/*
uint32_t responderCallback(cmd *c) {
    if (!wifiConnected) {
        Serial.println("Connect to a WiFi first.");
        return false;
    }

    responder();

    return true;
}
*/

uint32_t fsInfoCallback(cmd *c) {
    (void)c;
    size_t total = LittleFS.totalBytes();
    size_t used = LittleFS.usedBytes();
    Serial.printf(
        "[FS] total=%lu used=%lu free=%lu check=%d\n", (unsigned long)total, (unsigned long)used,
        (unsigned long)(total - used), (int)checkLittleFsSizeNM()
    );
    return true;
}

uint32_t dumpFileCallback(cmd *c) {
    Command cmd(c);
    Argument arg = cmd.getArgument("filepath");
    String path = arg.getValue();
    path.trim();
    File f = LittleFS.open(path, FILE_READ);
    if (!f) {
        Serial.printf("[DUMP] cannot open %s\n", path.c_str());
        return false;
    }
    Serial.printf("[DUMP] begin %s size=%lu\n", path.c_str(), (unsigned long)f.size());
    uint8_t buf[128];
    int n;
    uint32_t off = 0;
    while ((n = f.read(buf, sizeof(buf))) > 0) {
        Serial.printf("[DUMP] %06lX ", (unsigned long)off);
        for (int i = 0; i < n; i++) Serial.printf("%02X", buf[i]);
        Serial.println();
        off += n;
    }
    f.close();
    Serial.println("[DUMP] end");
    return true;
}

uint32_t crackTestCallback(cmd *c) {
    Command cmd(c);
    String pcap = cmd.getArgument("pcap").getValue();
    String wl = cmd.getArgument("wordlist").getValue();
    String ssid = cmd.getArgument("ssid").getValue();
    if (!wifi_crack_start_bg(wl.c_str(), pcap.c_str(), ssid.c_str())) {
        Serial.printf("[CRACKTEST] start failed: %s\n", wifi_crack_error_bg());
        return false;
    }
    uint32_t t0 = millis();
    int att = 0, total = 0;
    float rate = 0;
    while (true) {
        wr_crack_status_t st = wifi_crack_poll_bg(&att, &total, &rate);
        if (st != WR_CRACK_RUNNING) {
            Serial.printf(
                "[CRACKTEST] status=%d att=%d/%d rate=%.1f time=%lums pw='%s'\n", (int)st, att, total, rate,
                (unsigned long)(millis() - t0), wifi_crack_found_password_bg()
            );
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    return true;
}

void createWifiCommands(SimpleCLI *cli) {
    cli->addCommand("fsinfo", fsInfoCallback);
    Command dumpCmd = cli->addCommand("dump", dumpFileCallback);
    dumpCmd.addPosArg("filepath");
    Command crackCmd = cli->addCommand("cracktest", crackTestCallback);
    crackCmd.addPosArg("pcap");
    crackCmd.addPosArg("wordlist");
    crackCmd.addPosArg("ssid", "");
    Command webuiCmd = cli->addCommand("webui", webuiCallback);
    webuiCmd.addFlagArg("noAp");

    Command wifiCmd = cli->addCommand("wifi", wifiCallback);
    wifiCmd.addPosArg("status");
    wifiCmd.addPosArg("ssid", "");
    wifiCmd.addPosArg("pwd", "");

#if !defined(LITE_VERSION)

    Command listenTCPCmd =
        cli->addCommand("listen", listenTCPCallback); // TODO: make possible to select port to open via Serial

    Command snifferCmd =
        cli->addCommand("sniffer", snifferCallback); // TODO: be able to exit from it from Serial

#endif
    // Command responderCmd = cli->addCommand("responder", responderCallback); TODO
}
