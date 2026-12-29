// =====================================================================================
//  boards/ESP32-C3-SuperMini-OLED/interface.cpp
//
//  ESP32-C3 SuperMini (4 MB flash, no PSRAM) + SSD1306 128x64 I2C OLED + 3 buttons.
//
//  Wiring assumed by this file:
//    OLED  : VCC -> 3V3, GND -> GND, SDA -> GPIO8, SCL -> GPIO9   (I2C address 0x3C)
//    Buttons (each between the GPIO and GND, internal pull-ups are enabled by the HAL):
//            PREV -> GPIO1, NEXT -> GPIO0, SEL (OK) -> GPIO6
//    (PREV + NEXT pressed together = Esc / Back)
//    NOTE: GPIO6 is the OK button now; optional module defaults avoid it (IR TX uses GPIO10).
//
//  The OLED is driven by LovyanGFX directly (TFT_SDA/TFT_SCL/TFT_ADDR in the .ini), which
//  installs its own I2C master on I2C0. ESP32-C3 only has one I2C controller, so Bruce's
//  own Wire buses (sys_i2c / i2c_bus) are left unassigned to keep them from fighting the
//  display for the peripheral; the GPIO8/9 pins are therefore reserved for the OLED.
// =====================================================================================

#include "core/powerSave.h"
#include "hal/device.h"
#include "hal/inputs/buttons.h"
#include <interface.h>

// ---- Buttons (3-button layout: btn1 = Prev, btn2 = Next, btn3 = Sel/OK) -------------
#define BTN_PREV 1
#define BTN_NEXT 0
#define BTN_SEL 6

static DeviceButtons buttonsCfg() { return DeviceButtons{BTN_PREV, BTN_NEXT, BTN_SEL}; }

/***************************************************************************************
** Function name: _setup_gpio()
** Location: main.cpp
** Description:   initial setup for the device
***************************************************************************************/
void _setup_gpio() {
    // I2C: reserved for the on-board SSD1306 via LovyanGFX; no free I2C controller left on C3
    bruceConfigPins.i2c_bus = {GPIO_NUM_NC, GPIO_NUM_NC};
    bruceConfigPins.sys_i2c = {GPIO_NUM_NC, GPIO_NUM_NC};

    // Default pins for optional external modules (user can re-map them in Config > Set Device pins)
    bruceConfigPins.rfTx = 3;  // GPIO6 is the OK button now
    bruceConfigPins.rfRx = 5;
    bruceConfigPins.irTx = 10;
    bruceConfigPins.irRx = 4;
    bruceConfigPins.buzzer = -1; // no buzzer on the base SuperMini; can be re-mapped to a free pin
    bruceConfigPins.rotation = 2; // module mounted upside-down: 180 degrees
    bruceConfig.colorInverted = 0; // 1-bit OLED: normal polarity (0 = black background)

    bruceConfigPins.uart_bus = {GPIO_NUM_20, GPIO_NUM_21};   // rx, tx (UART0 header pins)
    bruceConfigPins.gps_bus = {GPIO_NUM_20, GPIO_NUM_21};    // rx, tx
    bruceConfigPins.badusb_bus = {GPIO_NUM_20, GPIO_NUM_21}; // rx, tx

    // Generic SPI bus (optional CC1101 / NRF24 / SD / PN532): SCK=4, MISO=3, MOSI=5, CS=7 (GPIO6 is OK)
    bruceConfigPins.outer_bus = {GPIO_NUM_4, GPIO_NUM_3, GPIO_NUM_5, GPIO_NUM_7};
    bruceConfigPins.PN532_bus = {GPIO_NUM_4, GPIO_NUM_3, GPIO_NUM_5, GPIO_NUM_7};
    bruceConfigPins.CC1101_bus = {
        GPIO_NUM_4, GPIO_NUM_3, GPIO_NUM_5, GPIO_NUM_7, GPIO_NUM_NC, GPIO_NUM_NC
    }; // sck, miso, mosi, cs, gdo0, gdo2 (gdo0 not assigned: no spare pin)

    // Keep every optional chip-select parked HIGH so nothing drives the bus during boot
    pinMode(bruceConfigPins.CC1101_bus.cs, OUTPUT);
    digitalWrite(bruceConfigPins.CC1101_bus.cs, HIGH);
    pinMode(bruceConfigPins.PN532_bus.cs, OUTPUT);
    digitalWrite(bruceConfigPins.PN532_bus.cs, HIGH);

    hal_buttons_init(buttonsCfg(), 3);
}

/***************************************************************************************
** Function name: _pre_storage_gpio()
** Description:   runs after the first TFT use, before LittleFS/SD are mounted
***************************************************************************************/
void _pre_storage_gpio() {}

/***************************************************************************************
** Function name: _post_setup_gpio()
** Description:   second stage gpio setup after TFT is initialized
***************************************************************************************/
void _post_setup_gpio() {
#ifdef MONOCHROME_DISPLAY
    // 1-bit OLED: any non pure-white foreground gets Bayer-dithered into sparse dots.
    bruceConfig.priColor = TFT_WHITE;
    bruceConfig.secColor = TFT_WHITE;
    bruceConfig.bgColor = TFT_BLACK;

    // Normal polarity (SSD1306 0xA6). DEFAULT_COLOR_INVERTED is 1 for Bruce's color panels,
    // which turns this 1-bit OLED into a lit background with dark glyphs.
    bruceConfig.colorInverted = 0;
    tft.invertDisplay(false);

    // Module is mounted upside-down on the SuperMini board: rotate the UI by 180 degrees.
    // Forced here as well, so a stale config file cannot override it.
    bruceConfigPins.rotation = 2;
    tft.setRotation(2);

    // 128x64 mono: the grid main menu is unreadable; always use the list (carousel) layout.
    bruceConfig.mainMenuStyle = MAIN_MENU_CAROUSEL;
#endif

    // GPIO6 is the OK/SEL button: a stale saved pins config must not keep any optional
    // module pin on it (those pins are driven as outputs by RF/IR/RFID functions).
    if (bruceConfigPins.irTx == BTN_SEL) bruceConfigPins.irTx = 10;
    if (bruceConfigPins.irRx == BTN_SEL) bruceConfigPins.irRx = 4;
    if (bruceConfigPins.rfTx == BTN_SEL) bruceConfigPins.rfTx = 3;
    if (bruceConfigPins.rfRx == BTN_SEL) bruceConfigPins.rfRx = 5;
    if (bruceConfigPins.buzzer == BTN_SEL) bruceConfigPins.buzzer = -1;
    auto releaseButtonPin = [](BruceConfigPins::SPIPins &bus) {
        if (bus.sck == BTN_SEL) bus.sck = GPIO_NUM_4;
        if (bus.miso == BTN_SEL) bus.miso = GPIO_NUM_3;
        if (bus.mosi == BTN_SEL) bus.mosi = GPIO_NUM_5;
        if (bus.cs == BTN_SEL) bus.cs = GPIO_NUM_7;
        if (bus.io0 == BTN_SEL) bus.io0 = GPIO_NUM_NC;
        if (bus.io2 == BTN_SEL) bus.io2 = GPIO_NUM_NC;
    };
    releaseButtonPin(bruceConfigPins.outer_bus);
    releaseButtonPin(bruceConfigPins.PN532_bus);
    releaseButtonPin(bruceConfigPins.CC1101_bus);
}

/***************************************************************************************
** Function name: _late_setup_gpio()
** Description:   runs after the input task exists
***************************************************************************************/
void _late_setup_gpio() {}

/***************************************************************************************
** Function name: _setBrightness
** Description:   SSD1306 has only 1-bit pixels; brightness is done in software by Bruce's
**                dimmer. Default contrast (CFG 0x81 0xCF) is fine, so nothing to do here.
***************************************************************************************/
void _setBrightness(uint8_t brightval) {
    (void)brightval;
    // If your panel is too bright/dim in a dark room, lower the contrast register:
    // if (brightval < 100) tft.printf(...)  -- not needed for the default build.
}

/*********************************************************************
** Function: InputHandler
** Handles PrevPress, NextPress, SelPress, AnyKeyPress and EscPress
** using the 3-button HAL (Prev+Next together = Esc).
**********************************************************************/
void InputHandler(void) { hal_buttons_poll_3(buttonsCfg()); }

/*********************************************************************
** Function: getBattery / isCharging
** SuperMini has no battery fuel gauge; leave the weak defaults (no battery icon values).
**********************************************************************/
