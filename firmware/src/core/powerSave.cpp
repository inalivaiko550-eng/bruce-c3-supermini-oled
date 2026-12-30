#include "powerSave.h"
#include "display.h"
#include "settings.h"

/* Check if it's time to dim / put the display to sleep.
 * dimmerSet is the total timeout in seconds before the screen turns off
 * (default 120s = 2 minutes, 0 = disabled). The display dims 5s before that. */
#define SCREEN_DIM_LEAD_MS 5000

void fadeOutScreen(int startValue) {
    for (int brightValue = startValue; brightValue >= 0; brightValue -= 1) {
        setBrightness(max(brightValue, 0), false);
        delay(5);
    }
    turnOffDisplay();
}

void checkPowerSaveTime() {
    if (bruceConfig.dimmerSet == 0) return;

    unsigned long elapsed = millis() - previousMillis;
    int startDimmerBright = bruceConfig.bright / 3;
    unsigned long offAtMs = (unsigned long)bruceConfig.dimmerSet * 1000UL;
    unsigned long dimAtMs = offAtMs > SCREEN_DIM_LEAD_MS ? offAtMs - SCREEN_DIM_LEAD_MS : offAtMs;

    if (elapsed >= offAtMs && !isScreenOff && !isSleeping) {
        isScreenOff = true;
        fadeOutScreen(dimmer ? startDimmerBright : bruceConfig.bright);
    } else if (elapsed >= dimAtMs && !dimmer && !isSleeping && !isScreenOff) {
        dimmer = true;
        setBrightness(startDimmerBright, false);
    }
}

void sleepModeOn() {
    isSleeping = true;
    setCpuFrequencyMhz(80);

    int startDimmerBright = bruceConfig.bright / 3;

    fadeOutScreen(startDimmerBright);

    panelSleep(true); //  power down screen

    // Do NOT touch the task watchdogs here. The Arduino loopTask is not subscribed
    // to the TWDT by default; the old enableLoopWDT() in sleepModeOff() subscribed
    // it, but loop() never returns (mainMenu.begin() loops forever), so the 5 s
    // task watchdog fired right after every wake-up and rebooted the device.
    delay(200);
}

void sleepModeOff() {
    isSleeping = false;
    setCpuFrequencyMhz(CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);

    panelSleep(false); // wake the screen back up

    getBrightness();
    // Waking up is user activity: restart the dimmer countdown, otherwise the
    // screen would go straight back to "off" on the next checkPowerSaveTime().
    previousMillis = millis();
    isScreenOff = false;
    dimmer = false;
    delay(200);
}
