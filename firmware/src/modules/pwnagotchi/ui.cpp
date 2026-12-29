/*
Thanks to thoses developers for their projects:
* @7h30th3r0n3 : https://github.com/7h30th3r0n3/Evil-M5Core2 and https://github.com/7h30th3r0n3/PwnGridSpam
* @viniciusbo : https://github.com/viniciusbo/m5-palnagotchi
* @sduenasg : https://github.com/sduenasg/pio_palnagotchi

Thanks to @bmorcelli for his help doing a better code.
*/
#include "ui.h"
#include "../wifi/sniffer.h"

#define ROW_SIZE 40
#define PADDING 10

int32_t display_w;
int32_t display_h;
int32_t canvas_h;
int32_t canvas_center_x;
int32_t canvas_top_h;
int32_t canvas_bot_h;
int32_t canvas_peers_menu_h;
int32_t canvas_peers_menu_w;

uint8_t menu_current_cmd = 0;
uint8_t menu_current_opt = 0;

#ifdef MONOCHROME_DISPLAY
static String gotchiMonoFit(const String &text, int maxChars) {
    if (maxChars < 1) maxChars = 1;
    if ((int)text.length() <= maxChars) return text;
    if (maxChars <= 3) return text.substring(0, maxChars);
    return text.substring(0, maxChars - 3) + "...";
}

static void gotchiMonoDrawFooter() {
    tft.fillRect(0, 56, tftWidth, LH * FP, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawCentreString("SEL=Menu ESC=Exit", tftWidth / 2, 56, 1);
}
#endif

void initUi() {
#ifdef MONOCHROME_DISPLAY
    tft.setTextSize(FP);
    tft.fillScreen(bruceConfig.bgColor);
    drawStatusBar();
    display_w = tftWidth;
    display_h = tftHeight;
    canvas_h = display_h;
    canvas_center_x = display_w / 2;
    canvas_top_h = 13;
    canvas_bot_h = 56;
    canvas_peers_menu_h = display_h;
    canvas_peers_menu_w = display_w;
    return;
#endif
    tft.setTextSize(FP);
    tft.fillScreen(bruceConfig.bgColor);
    tft.setTextColor(bruceConfig.priColor);

    display_w = tftWidth;
    display_h = tftHeight;
    canvas_h = display_h * .8;
    canvas_center_x = display_w / 2;
    canvas_top_h = display_h * .1;
    canvas_bot_h = display_h * .9;
    canvas_peers_menu_h = display_h * .8;
    canvas_peers_menu_w = display_w * .8;
}

String getRssiBars(signed int rssi) {
    String rssi_bars = "";

    if (rssi != -1000) {
        if (rssi >= -67) {
            rssi_bars = "[####]";
        } else if (rssi >= -70) {
            rssi_bars = "[### ]";
        } else if (rssi >= -80) {
            rssi_bars = "[##  ]";
        } else {
            rssi_bars = "[#   ]";
        }
    }

    return rssi_bars;
}

void drawTime() {
#ifdef MONOCHROME_DISPLAY
    return; // clock/battery already live in the compact status bar
#endif
    tft.drawPixel(0, 0, 0);
    tft.fillRect(80, 0, display_w, canvas_top_h - 3, bruceConfig.bgColor);
    tft.setTextDatum(TR_DATUM);
    unsigned long ellapsed = millis() / 1000;
    int8_t h = ellapsed / 3600;
    int sr = ellapsed % 3600;
    int8_t m = sr / 60;
    int8_t s = sr % 60;
    char right_str[50] = "UPS 0%  UP 00:00:00";
    sprintf(right_str, "UPS %i%% UP %02d:%02d:%02d", getBattery(), h, m, s);
    tft.drawString(right_str, display_w, 3);
}

void drawFooterData(uint8_t friends_run, uint8_t friends_tot, const String &last_friend_name, signed int rssi) {
#ifdef MONOCHROME_DISPLAY
    (void)friends_run;
    (void)friends_tot;
    (void)last_friend_name;
    (void)rssi;
    gotchiMonoDrawFooter();
    return;
#endif
    tft.drawPixel(0, 0, 0);
    tft.fillRect(0, canvas_bot_h + 1, display_w - 50, canvas_bot_h + 10, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor);
    tft.setTextDatum(TL_DATUM);

    String rssi_bars = getRssiBars(rssi);
    String stats = "FRND 0 (0)";
    if (friends_run > 0) {
        stats = "FRND " + String(friends_run) + " (" + String(friends_tot) + ")" + " [" +
                last_friend_name.substring(0, 13) + "] " + rssi_bars;
    }

    tft.drawString(stats, 0, canvas_bot_h + 5);
}

void updateUi(bool show_toolbars) {
    uint8_t mood_id = getCurrentMoodId();
    String mood_face = getCurrentMoodFace();
    String mood_phrase = getCurrentMoodPhrase();
    bool mood_broken = isCurrentMoodBroken();

    // Draw header and footer
    if (show_toolbars) {
        drawTopCanvas();
        if (tftHeight > 150) drawTime();
        drawFooterData(
            getPwngridRunTotalPeers(),
            getPwngridTotalPeers(),
            getPwngridLastFriendName(),
            getPwngridClosestRssi()
        );
    }

    // Draw mood
    drawMood(mood_face, mood_phrase, mood_broken);

#if defined(HAS_TOUCH)
    TouchFooter();
#endif
}

void drawTopCanvas() {
#ifdef MONOCHROME_DISPLAY
    tft.fillScreen(bruceConfig.bgColor);
    drawStatusBar();
    return;
#endif
    // prepare canvas
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextDatum(TL_DATUM);
    char buffer[32];
    sprintf(buffer, "CH %02d, HS %d", ch, num_HS);
    // draw screen
    tft.drawPixel(0, 0, 0);
    tft.fillRect(0, 0, display_w, canvas_top_h, bruceConfig.bgColor);
    tft.drawString(buffer, 0, 3);
    tft.drawLine(0, canvas_top_h - 1, display_w, canvas_top_h - 1, bruceConfig.priColor);
}

void drawBottomCanvas() {
#ifdef MONOCHROME_DISPLAY
    gotchiMonoDrawFooter();
    return;
#endif
    // prepare canvas
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextDatum(TR_DATUM);
    // draw screen
    tft.drawPixel(0, 0, 0);
    tft.fillRect(0, canvas_bot_h, display_w, canvas_bot_h + 10, bruceConfig.bgColor);
    tft.drawString("NOT AI", display_w, canvas_bot_h + 5);
    tft.drawLine(0, canvas_bot_h, display_w, canvas_bot_h, bruceConfig.priColor);
}

void drawMood(const String &face, const String &phrase, bool broken) {
#ifdef MONOCHROME_DISPLAY
    (void)broken;
    // 128x64 1-bit layout: status bar 0..12, face 6x16 at y=13..28,
    // phrase (up to 2 lines of 6x8) at y=30/39, stats at y=48, footer y=56.
    tft.fillRect(0, 13, tftWidth, 16, bruceConfig.bgColor);
    tft.setTextSizeXY(1, 2);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    int maxFaceChars = (tftWidth - 8) / (LW * 2);
    String f = gotchiMonoFit(face, maxFaceChars);
    int faceX = (tftWidth - (int)f.length() * LW * 2) / 2;
    if (faceX < 0) faceX = 0;
    tft.drawString(f, faceX, 13, 1);
    tft.setTextSize(FP);

    const int maxChars = (tftWidth - 8) / (LW * FP);
    String p = phrase;
    p.replace("\r", "");
    p.replace("\n", " ");
    String l1 = p;
    String l2 = "";
    if ((int)p.length() > maxChars) {
        int split = maxChars;
        for (int i = maxChars; i > 0; i--) {
            if (p[i] == ' ') {
                split = i;
                break;
            }
        }
        l1 = p.substring(0, split);
        l2 = p.substring(split);
        l2.trim();
        if ((int)l2.length() > maxChars) l2 = l2.substring(0, maxChars - 3) + "...";
    }
    tft.fillRect(0, 30, tftWidth, 18, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawString(l1, 4, 30, 1);
    tft.drawString(l2, 4, 39, 1);

    tft.fillRect(0, 48, tftWidth, LH * FP, bruceConfig.bgColor);
    char stats[40];
    snprintf(
        stats,
        sizeof(stats),
        "CH %d HS %d AP %d F %d",
        (int)ch,
        num_HS,
        (int)registeredBeacons.size(),
        (int)getPwngridRunTotalPeers()
    );
    tft.drawString(gotchiMonoFit(String(stats), maxChars), 4, 48, 1);
    gotchiMonoDrawFooter();
    return;
#endif
    // prepare canvas
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
#if defined(STACKCHAN)
    tft.setTextSize(FG + 2); // StackChan: the drawn face is the robot's face — go bigger
#else
    tft.setTextSize(FG + 1);
#endif
    tft.setTextDatum(MC_DATUM);
    // draw screen
    tft.drawPixel(0, 0, 0);
    tft.fillRect(0, canvas_top_h + 10, display_w, canvas_bot_h - 40, bruceConfig.bgColor);
    tft.drawCentreString(face, canvas_center_x, canvas_h / 3, SMOOTH_FONT);
    // prepare canvas
    tft.setTextDatum(BC_DATUM);
    tft.setTextSize(FP);
    // draw screen
    tft.drawPixel(0, 0, 0);
    tft.drawCentreString(phrase, canvas_center_x, canvas_h - 30, SMOOTH_FONT);
}
