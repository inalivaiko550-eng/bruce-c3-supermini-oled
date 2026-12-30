#include "core/main_menu.h"
#include <globals.h>

#include "core/bus_HAL.h"
#include "core/ellen_boot_gif.h"
#include "core/powerSave.h"
#include "core/ram_profile.h"
#include "core/serial_commands/cli.h"
#include "core/utils.h"
#include "current_year.h"
#include "esp32-hal-psram.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_wifi.h"
#include <functional>
#include <string>
#include <vector>
// Native RF decoding runs beneath the menu callbacks on loopTask. The default
// 8 KiB stack overflows on the full protocol path (including RAW fallback).
// Keep the smaller framework default on Lite builds without stream codecs.
#if !defined(LITE_VERSION)
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
#endif

io_expander ioExpander;
BruceConfig bruceConfig;
BruceConfigPins bruceConfigPins;

SerialCli serialCli;
USBSerial USBserial;
SerialDevice *serialDevice = &USBserial;

StartupApp startupApp;
String startupAppJSInterpreterFile = "";

MainMenu mainMenu;
#ifndef VSPI
#define VSPI FSPI
#endif
#ifdef USE_HSPI_PORT
// The display owns HSPI (SPIClass() defaults to HSPI): mounting the SD on it would re-route the
// HSPI MISO input to the SD card's pin and break every device that shares the display MISO
// (e.g. the XPT2046 touchscreen).
SPIClass sdcardSPI(VSPI);
// SPIClass sdcardSPI;
SPIClass AUX_SPI(VSPI);
#else
// sdcardSPI and AUX_SPI must live on different SPI hosts: SPIClass's default constructor and
// AUX_SPI(HSPI) both resolve to the same host, so once sdcardSPI has claimed it, calling
// AUX_SPI.begin() on other pins (e.g. a shared XPT2046 touch bus) succeeds but never actually
// reroutes that host's GPIO matrix -- every AUX_SPI consumer ends up talking over the SD card's
// pins instead. Confirmed on the T-HMI: its shared touch bus read only 0x1FFF (floating) through
// AUX_SPI while the exact same pins, driven bit-banged, answered the XPT2046 correctly.
SPIClass sdcardSPI(VSPI);
SPIClass AUX_SPI(HSPI);
#endif

// Navigation Variables
volatile bool NextPress = false;
volatile bool PrevPress = false;
volatile bool UpPress = false;
volatile bool DownPress = false;
volatile bool SelPress = false;
volatile bool EscPress = false;
volatile bool AnyKeyPress = false;
volatile bool NextPagePress = false;
volatile bool PrevPagePress = false;
volatile bool LongPress = false;
volatile bool SerialCmdPress = false;
volatile int forceMenuOption = -1;
volatile uint8_t menuOptionType = 0;
String menuOptionLabel = "";
#ifdef HAS_ENCODER_LED
volatile int EncoderLedChange = 0;
#endif

BruceTouchPoint touchPoint;
volatile bool touchZoneOutsideFooterEnabled = true;

keyStroke KeyStroke;

volatile int32_t RotaryNetSteps = 0;

TaskHandle_t xHandle;
void __attribute__((weak)) taskInputHandler(void *parameter) {
    auto timer = millis();
    while (true) {
        checkPowerSaveTime();
        // Sometimes this task run 2 or more times before looptask,
        // and navigation gets stuck, the idea here is run the input detection
        // if AnyKeyPress is false, or rerun if it was not renewed within 75ms (arbitrary)
        // because AnyKeyPress will be true if didn´t passed through a check(bool var)
        if (!AnyKeyPress || millis() - timer > 75) {
            // Held across the whole update so consumers never observe a half-written state
            inputLock();
            NextPress = false;
            PrevPress = false;
            UpPress = false;
            DownPress = false;
            SelPress = false;
            EscPress = false;
            AnyKeyPress = false;
            SerialCmdPress = false;
            NextPagePress = false;
            PrevPagePress = false;
            touchPoint.pressed = false;
            touchPoint.Clear();
            checkAndRecoverSysI2CBus();
            InputHandler();
            inputUnlock();
            timer = millis();
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
// Public Globals Variables
unsigned long previousMillis = millis();
int prog_handler; // 0 - Flash, 1 - LittleFS, 3 - Download
String cachedPassword = "";
int8_t interpreter_state = -1;
bool sdcardMounted = false;
bool gpsConnected = false;

// wifi globals
// TODO put in a namespace
bool wifiConnected = false;
bool isWebUIActive = false;
String wifiIP;

bool BLEConnected = false;
bool returnToMenu;
bool isSleeping = false;
bool isScreenOff = false;
bool dimmer = false;
char timeStr[16];
time_t localTime;
struct tm *timeInfo;
#if defined(HAS_RTC)
#if defined(HAS_RTC_PCF85063A)
pcf85063_RTC _rtc;
#else
cplus_RTC _rtc;
#endif
RTC_TimeTypeDef _time;
RTC_DateTypeDef _date;
bool clock_set = true;
#else
ESP32Time rtc;
bool clock_set = false;
#endif

std::vector<Option> options;
// Protected global variables
tft_logger tft = tft_logger(); // Invoke custom library
tft_sprite sprite = tft_sprite(&tft);
tft_sprite draw = tft_sprite(&tft);
volatile int tftWidth = TFT_HEIGHT;
#ifdef HAS_TOUCH
volatile int tftHeight = TFT_WIDTH - TOUCH_FOOTER_HEIGHT; // reserved to draw the TouchFooter(), were the btns
                                                          // are being read in touch devices.
#else
volatile int tftHeight = TFT_WIDTH;
#endif

#include "core/bus_HAL.h"
#include "core/display.h"
#include "core/led_control.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/serialcmds.h"
#include "core/settings.h"
#include "core/wifi/webInterface.h"
#include "core/wifi/wifi_common.h"
#include "modules/bjs_interpreter/interpreter.h" // for JavaScript interpreter
#include "modules/others/audio.h"                // for playAudioFile
#include <Wire.h>

/*********************************************************************
 **  Function: begin_storage
 **  Config LittleFS and SD storage
 *********************************************************************/
void begin_storage() {
    if (!setupLittleFS()) {
        LittleFS.format();
        setupLittleFS();
    }
    RAM_LOG("after LittleFS");
    bool checkFS = setupSdCard();
    bruceConfig.fromFile(checkFS);
    bruceConfigPins.fromFile(checkFS);
}

/*********************************************************************
 **  Function: _setup_gpio()
 **  Sets up a weak (empty) function to be replaced by /ports/* /interface.h
 *********************************************************************/
void _setup_gpio() __attribute__((weak));
void _setup_gpio() {}

/*********************************************************************
 **  Function: _post_setup_gpio()
 **  Sets up a weak (empty) function to be replaced by /ports/* /interface.h
 *********************************************************************/
void _post_setup_gpio() __attribute__((weak));
void _post_setup_gpio() {}

/*********************************************************************
 **  Function: _pre_storage_gpio()
 **  Sets up a weak (empty) function for board fixes that must run
 **  after the first TFT access and before storage is mounted.
 *********************************************************************/
void _pre_storage_gpio() __attribute__((weak));
void _pre_storage_gpio() {}

/*********************************************************************
 **  Function: _late_setup_gpio()
 **  Sets up a weak (empty) function for board fixes that must run
 **  Runs right before animation
 *********************************************************************/
void _late_setup_gpio() __attribute__((weak));
void _late_setup_gpio() {}

/*********************************************************************
 **  Function: setup_gpio
 **  Setup GPIO pins
 *********************************************************************/
void setup_gpio() {

    // init setup from /ports/*/interface.h
    _setup_gpio();

    // Freeze the board's generic wiring so post-storage hooks can tell their own defaults
    // apart from values loaded from /brucePins.conf (see applyBoardDefault() in configPins.h).
    brucePinsSetupDefaults = bruceConfigPins;

    // IO expander (AW9523/PCA9555: Smoochiee, Reaper, T-Lora Pager, Mako, Pebble) switching GPS,
    // MIC, Vibro, CC1101 RX/TX, NFC... powerlines. It is an onboard peripheral, so it lives on the
    // sys_i2c bus each board registers in _setup_gpio() via setSysI2CBus(); &Wire only for a board
    // that never declared sys_i2c.
    bool hasSysI2C = bruceConfigPins.sys_i2c.sda >= 0 && bruceConfigPins.sys_i2c.scl >= 0;
    ioExpander.init(IO_EXPANDER_ADDRESS, hasSysI2C ? getSysI2CBus() : &Wire);

}

/*********************************************************************
 **  Function: begin_tft
 **  Config tft
 *********************************************************************/
void begin_tft() {
    tft.setRotation(bruceConfigPins.rotation); // sometimes it misses the first command
    tft.invertDisplay(bruceConfig.colorInverted);
    tft.setRotation(bruceConfigPins.rotation);
    tftWidth = tft.width();
#ifdef HAS_TOUCH
    tftHeight = tft.height() - TOUCH_FOOTER_HEIGHT;
#else
    tftHeight = tft.height();
#endif
    resetTftDisplay();
    setBrightness(bruceConfig.bright, false);
}

/*********************************************************************
 **  Function: boot_screen
 **  Draw boot screen
 *********************************************************************/
void boot_screen() {
    tft.fillScreen(bruceConfig.bgColor);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FM);
    tft.drawPixel(0, 0, bruceConfig.bgColor);
    tft.drawCentreString("Bruce", tftWidth / 2, 10, 1);
    tft.setTextSize(FP);
    tft.drawCentreString(BRUCE_VERSION, tftWidth / 2, 25, 1);
    tft.setTextSize(FM);
    tft.drawCentreString(
        "PREDATORY FIRMWARE", tftWidth / 2, tftHeight + 2, 1
    ); // will draw outside the screen on non touch devices
    // Optional custom boot text (Config > Custom > Boot Text).
#ifdef MONOCHROME_DISPLAY
    // On the 128x64 OLED the tagline above is off-screen, so draw the custom
    // text (or the default tagline) visibly at the bottom of the splash.
    tft.setTextSize(FP);
    tft.drawCentreString(
        bruceConfig.customBootText.length() ? bruceConfig.customBootText.c_str() : "PREDATORY FIRMWARE",
        tftWidth / 2, 42, 1
    );
#else
    if (bruceConfig.customBootText.length()) {
        tft.setTextSize(FP);
        tft.drawCentreString(bruceConfig.customBootText.c_str(), tftWidth / 2, 42, 1);
    }
#endif
}

// Wait up to durationMs for any key press. Returns true if a key skipped it.
static bool bootWaitAnyKey(uint32_t durationMs) {
    uint32_t start = millis();
    while (millis() - start < durationMs) {
        if (check(AnyKeyPress)) return true;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return false;
}

// Play the embedded Ellen boot GIF once (~1.3 s); any key skips it.
static void bootPlayEllenGif() {
    tft.fillScreen(bruceConfig.bgColor);
    bool ok = showGif(ELLEN_BOOT_GIF, ELLEN_BOOT_GIF_LEN, 0, 0, true, 0);
    Serial.printf("[BOOT] Ellen GIF %s\n", ok ? "played" : "FAILED");
    tft.drawPixel(0, 0, 0); // resync display after full-screen pushes
}

/*********************************************************************
 **  Function: boot_screen_anim
 **  Draw boot screen
 *********************************************************************/
void boot_screen_anim() {
    // Boot animation choice (Config > Custom > Boot Anim):
    //   0 = Ellen (embedded 128x64 GIF), 1 = custom /boot.* file, 2 = off.
    uint8_t bootMode = bruceConfig.bootAnim;

    if (bootMode == 1) {
        // Custom file: /boot.jpg or /boot.gif from SD / LittleFS, or the active theme's boot image.
        bool haveImg = false;
        int boot_img = 0;
        if (sdcardMounted) {
            if (SD.exists("/boot.jpg")) boot_img = 1;
            else if (SD.exists("/boot.gif")) boot_img = 3;
        }
        if (boot_img == 0 && LittleFS.exists("/boot.jpg")) boot_img = 2;
        else if (boot_img == 0 && LittleFS.exists("/boot.gif")) boot_img = 4;
#if !defined(LITE_VERSION)
        if (bruceConfig.theme.boot_img) boot_img = 5; // override others
#endif
        if (boot_img > 0) {
            haveImg = true;
            tft.fillScreen(bruceConfig.bgColor);
            if (boot_img == 5) {
#if !defined(LITE_VERSION)
                drawImg(
                    *bruceConfig.themeFS(), bruceConfig.getThemeItemImg(bruceConfig.theme.paths.boot_img), 0, 0,
                    true, 3600
                );
                Serial.println("Image from SD theme");
#endif
            } else if (boot_img == 1) {
                drawImg(SD, "/boot.jpg", 0, 0, true);
                Serial.println("Image from SD");
            } else if (boot_img == 2) {
                drawImg(LittleFS, "/boot.jpg", 0, 0, true);
                Serial.println("Image from LittleFS");
            } else if (boot_img == 3) {
                drawImg(SD, "/boot.gif", 0, 0, true, 3600);
                Serial.println("Image from SD");
            } else if (boot_img == 4) {
                drawImg(LittleFS, "/boot.gif", 0, 0, true, 3600);
                Serial.println("Image from LittleFS");
            }
            tft.drawPixel(0, 0, 0); // resync display after full-screen pushes
            // A GIF already played for its duration; hold a still image ~1.5 s (any key skips).
            if (boot_img == 1 || boot_img == 2) bootWaitAnyKey(1500);
            tft.fillScreen(bruceConfig.bgColor);
        }
        if (haveImg) return;
        // No custom file found -> fall back to the built-in Ellen animation.
    }

    if (bootMode == 2) {
        // Boot animation off: static splash, short hold (any key skips).
        boot_screen();
        bootWaitAnyKey(1500);
        tft.fillScreen(bruceConfig.bgColor);
        return;
    }

    // bootMode == 0 (default): embedded Ellen GIF. If the user set a custom boot text,
    // show the splash with that text briefly after the animation so it is actually seen.
    bootPlayEllenGif();
    if (bruceConfig.customBootText.length()) {
        boot_screen();
        bootWaitAnyKey(1200);
    }
    tft.fillScreen(bruceConfig.bgColor);
}

/*********************************************************************
 **  Function: init_clock
 **  Clock initialisation for propper display in menu
 *********************************************************************/
void init_clock() {
#if defined(HAS_RTC)
    _rtc.begin();
#if defined(HAS_RTC_BM8563)
    _rtc.GetBm8563Time();
#endif
#if defined(HAS_RTC_PCF85063A)
    _rtc.GetPcf85063Time();
#endif
    _rtc.GetTime(&_time);
    _rtc.GetDate(&_date);

    struct tm timeinfo = {};
    timeinfo.tm_sec = _time.Seconds;
    timeinfo.tm_min = _time.Minutes;
    timeinfo.tm_hour = _time.Hours;
    timeinfo.tm_mday = _date.Date;
    timeinfo.tm_mon = _date.Month > 0 ? _date.Month - 1 : 0;
    timeinfo.tm_year = _date.Year >= 1900 ? _date.Year - 1900 : 0;
    time_t epoch = mktime(&timeinfo);
    struct timeval tv = {.tv_sec = epoch};
    settimeofday(&tv, nullptr);
#else
    struct tm timeinfo = {};
    timeinfo.tm_year = CURRENT_YEAR - 1900;
    timeinfo.tm_mon = 0x05;
    timeinfo.tm_mday = 0x14;
    time_t epoch = mktime(&timeinfo);
    rtc.setTime(epoch);
    clock_set = true;
    struct timeval tv = {.tv_sec = epoch};
    settimeofday(&tv, nullptr);
    restorePersistedClock(); // override the default with the last-saved time (NVS) + start periodic save
#endif
}

/*********************************************************************
 **  Function: init_led
 **  Led initialisation
 *********************************************************************/
void init_led() {
#ifdef HAS_RGB_LED
    beginLed();
#endif
}

/*********************************************************************
 **  Function: startup_sound
 **  Play sound or tone depending on device hardware
 *********************************************************************/
void startup_sound() {
    if (bruceConfig.soundEnabled == 0) return; // if sound is disabled, do not play sound
#if !defined(LITE_VERSION)
#if defined(HAS_SPEAKER)
    // play a boot sound
    if (bruceConfig.theme.boot_sound) {
        playAudioFile(bruceConfig.themeFS(), bruceConfig.getThemeItemImg(bruceConfig.theme.paths.boot_sound));
    } else if (SD.exists("/boot.wav")) {
        playAudioFile(&SD, "/boot.wav");
    } else if (LittleFS.exists("/boot.wav")) {
        playAudioFile(&LittleFS, "/boot.wav");
    }
#else
    // Bip M5 just because it can. Does not bip if splashscreen is bypassed.
    // _tone() is a no-op while no buzzer pin is configured.
    _tone(5000, 50);
    delay(200);
    _tone(5000, 50);
    /*  2fix: menu infinite loop */
#endif
#endif
}

/*********************************************************************
 **  Function: reset reason log
 **  Keeps a short /reset.log on LittleFS with the reset cause of every boot
 **  (BROWNOUT / TASK_WDT / PANIC / POWERON ...) plus how long the previous
 **  session ran. RTC memory survives software/WDT/brownout resets, so the
 **  uptime counter is updated there every ~10 s and read back on next boot.
 *********************************************************************/
struct ResetTrack {
    uint32_t magic;
    uint32_t boots;
    uint32_t uptimeSec;
};
RTC_NOINIT_ATTR static ResetTrack resetTrack;
static constexpr uint32_t RESET_TRACK_MAGIC = 0x42525543UL; // "BRUC"

static const char *romResetReasonName(int r) {
    switch (r) {
        case 1: return "POWERON";
        case 3: return "SW_SYS";
        case 5: return "DEEPSLEEP";
        case 7: return "MWDT0_SYS";
        case 8: return "MWDT1_SYS";
        case 9: return "RTC_WDT_SYS";
        case 11: return "MWDT0_CPU";
        case 12: return "SW_CPU";
        case 13: return "RTC_WDT_CPU";
        case 15: return "BROWNOUT";
        case 16: return "RTC_WDT";
        case 17: return "MWDT1_CPU";
        case 18: return "SUPER_WDT";
        case 19: return "CLK_GLITCH";
        case 20: return "EFUSE_CRC";
        case 21: return "USB_UART";
        case 22: return "USB_JTAG";
        case 23: return "PWR_GLITCH";
        default: return "?";
    }
}

static const char *resetReasonName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "POWERON";
        case ESP_RST_EXT: return "EXT_PIN";
        case ESP_RST_SW: return "SW_RESTART";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INT_WDT";
        case ESP_RST_TASK_WDT: return "TASK_WDT";
        case ESP_RST_WDT: return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP_WAKE";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO: return "SDIO";
        case ESP_RST_USB: return "USB_UART";
        case ESP_RST_JTAG: return "JTAG";
        case ESP_RST_EFUSE: return "EFUSE";
        case ESP_RST_PWR_GLITCH: return "PWR_GLITCH";
        case ESP_RST_CPU_LOCKUP: return "CPU_LOCKUP";
        default: return "UNKNOWN";
    }
}

void resetLogTick() {
    static uint32_t last = 0;
    uint32_t now = millis();
    if (now - last < 10000UL) return;
    last = now;
    if (resetTrack.magic == RESET_TRACK_MAGIC) resetTrack.uptimeSec = now / 1000UL;
}

static void logResetReason() {
    esp_reset_reason_t reason = esp_reset_reason();
    int rom = (int)esp_rom_get_reset_reason(0);
    uint32_t prevUptime = 0;
    if (resetTrack.magic == RESET_TRACK_MAGIC) {
        prevUptime = resetTrack.uptimeSec;
        resetTrack.boots++;
    } else {
        resetTrack.magic = RESET_TRACK_MAGIC;
        resetTrack.boots = 1;
    }
    resetTrack.uptimeSec = 0;

    char line[160];
    snprintf(
        line, sizeof(line), "boot=%lu reason=%s(%d) rom=%d(%s) prev_uptime=%lus heap=%u\n",
        (unsigned long)resetTrack.boots, resetReasonName(reason), (int)reason, rom, romResetReasonName(rom),
        (unsigned long)prevUptime, (unsigned)ESP.getFreeHeap()
    );
    Serial.print("[RESET] ");
    Serial.print(line);

    // Keep the file under SAFE_STACK_BUFFER_SIZE (1024) so `read /reset.log` works over CLI.
    if (LittleFS.exists("/reset.log")) {
        File rf = LittleFS.open("/reset.log", FILE_READ);
        size_t sz = rf ? rf.size() : 0;
        if (rf) rf.close();
        if (sz > 900) LittleFS.remove("/reset.log");
    }
    File f = LittleFS.open("/reset.log", FILE_APPEND);
    if (f) {
        f.print(line);
        f.close();
    }
}

/*********************************************************************
 **  Function: setup
 **  Where the devices are started and variables set
 *********************************************************************/
void setup() {
    Serial.setRxBufferSize(
        SAFE_STACK_BUFFER_SIZE / 4
    ); // Must be invoked before Serial.begin(). Default is 256 chars
    Serial.begin(115200);

    log_d("Total heap: %d", ESP.getHeapSize());
    log_d("Free heap: %d", ESP.getFreeHeap());
    bool psramStarted = psramInit();
    // Printed unconditionally (boards force CORE_DEBUG_LEVEL=1, so log_d is invisible).
    // If PSRAM fails to init, a PSRAM board effectively becomes a no-PSRAM board and
    // Wi-Fi + BLE cannot coexist. This one boot line makes that failure mode observable.
    Serial.printf(
        "[PSRAM] init=%d found=%d total=%u free=%u | internal free=%u largest=%u\n",
        psramStarted,
        psramFound(),
        (unsigned)ESP.getPsramSize(),
        (unsigned)ESP.getFreePsram(),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)
    );
    Serial.flush();

    RAM_LOG("setup-start");

    // declare variables
    prog_handler = 0;
    sdcardMounted = false;
    wifiConnected = false;
    BLEConnected = false;
    bruceConfig.bright = 100; // theres is no value yet
    bruceConfigPins.rotation = ROTATION;
    setup_gpio();

    tft.init();
    tft.setRotation(bruceConfigPins.rotation);
    tft.fillScreen(TFT_BLACK);
    // bruceConfig is not read yet.. just to show something on screen due to long boot time
#ifdef MONOCHROME_DISPLAY
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
#else
    tft.setTextColor(TFT_PURPLE, TFT_BLACK);
#endif
    tft.drawCentreString("Booting", tft.width() / 2, tft.height() / 2, 1);
    RAM_LOG("first-display-elem"); // first element drawn on screen

    _pre_storage_gpio();
    begin_storage();
    logResetReason();
    RAM_LOG("after-storage"); // bruceConfig/bruceConfigPins loaded from FS
    begin_tft();
    init_clock();
    init_led();
    RAM_LOG("after-tft-clock-led");

    options.reserve(20); // preallocate some options space to avoid fragmentation

    RAM_LOG("before-wifi-init"); // largest contiguous internal block here gates Wi-Fi/BLE

    // Wi-Fi country (EU, channels 1-13) is applied in wifi_common.cpp as soon as
    // the driver is initialised (esp_wifi_set_country() requires esp_wifi_init()).

    // Some GPIO Settings (such as CYD's brightness control must be set after tft and sdcard)
    _post_setup_gpio();
    // Some board interfaces initialize or reset the backlight in post-setup,
    // so re-apply the stored brightness after that stage completes.
    setBrightness(bruceConfig.bright, false);
    // end of post gpio begin

    inputLockInit();
#if defined(HAS_RESISTIVE_TOUCH)
    // Runs before the input task exists; asks for the calibration when nothing is stored in the NVS
    if (!loadTouchCalibration()) calibrateTouch();
#endif
    // This task keeps running all the time, will never stop
    xTaskCreate(
        taskInputHandler,              // Task function
        "InputHandler",                // Task Name
        INPUT_HANDLER_TASK_STACK_SIZE, // Stack size
        NULL,                          // Task parameters
        2,                             // Task priority (0 to 3), loopTask has priority 2.
        &xHandle                       // Task handle (not used)
    );
    _late_setup_gpio();
#if !defined(USE_DUMMY_TFT)
    bruceConfig.openThemeFile(bruceConfig.themeFS(), bruceConfig.themePath, false);
    if (!bruceConfig.instantBoot) {
        boot_screen_anim();
        startup_sound();
    }
    if (bruceConfig.wifiAtStartup) {
        log_i("Loading Wifi at Startup");
        xTaskCreate(
            wifiConnectTask,   // Task function
            "wifiConnectTask", // Task Name
            4096,              // Stack size
            NULL,              // Task parameters
            2,                 // Task priority (0 to 3), loopTask has priority 2.
            NULL               // Task handle (not used)
        );
    }
#endif
    //  start a task to handle serial commands while the webui is running
    startSerialCommandsHandlerTask(true);

    wakeUpScreen();
    if (bruceConfig.startupApp != "" && !startupApp.startApp(bruceConfig.startupApp)) {
        bruceConfig.setStartupApp("");
    }

    RAM_LOG("setup-end");
}

/**********************************************************************
 **  Function: loop
 **  Main loop
 **********************************************************************/
#if !defined(USE_DUMMY_TFT)
void loop() {
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
    if (interpreter_state > 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
        interpreter_state = 2;
        Serial.println("Entering interpreter...");
        while (interpreter_state > 0) { vTaskDelay(pdMS_TO_TICKS(500)); }
        if (interpreter_state == 0) {
            Serial.println("Interpreter put to background.");
        } else {
            Serial.println("Exiting interpreter...");
        }
        if (interpreter_state == -1) { interpreterTaskHandler = NULL; }
        previousMillis = millis(); // ensure that will not dim screen when get back to menu
    }
#endif
    tft.fillScreen(bruceConfig.bgColor);

#if defined(ENABLE_RAM_LOGGING)
    static bool ramLoggedFirstMenu = false;
    if (!ramLoggedFirstMenu) {
        RAM_LOG("first-mainMenu");
        ramLoggedFirstMenu = true;
    }
#endif

    mainMenu.begin();
    delay(1);
}
#else

void loop() {
    tft.setLogging();
    Serial.println(
        "\n"
        "██████  ██████  ██    ██  ██████ ███████ \n"
        "██   ██ ██   ██ ██    ██ ██      ██      \n"
        "██████  ██████  ██    ██ ██      █████   \n"
        "██   ██ ██   ██ ██    ██ ██      ██      \n"
        "██████  ██   ██  ██████   ██████ ███████ \n"
        "                                         \n"
        "         PREDATORY FIRMWARE\n\n"
        "Tips: Connect to the WebUI for better experience\n"
        "      Add your network by sending: wifi add ssid password\n\n"
        "At your command:"
    );

    // Enable navigation through webUI
    tft.fillScreen(bruceConfig.bgColor);
    mainMenu.begin();
    vTaskDelay(10 / portTICK_PERIOD_MS);
}
#endif
