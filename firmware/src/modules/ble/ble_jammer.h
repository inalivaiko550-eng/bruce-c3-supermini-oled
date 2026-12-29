#pragma once

// Native BLE advertising jammer (uses the ESP32-C3 built-in BLE radio via NimBLE).
// Starts immediately, floods randomized BLE advertisements with a rotating random MAC
// and stops on SEL or ESC.
void bleJammerMenu();
