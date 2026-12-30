# Оверлей прошивки Bruce для ESP32-C3 SuperMini + SSD1306 128×64

Здесь лежат **только изменённые и новые** файлы относительно upstream
[BruceDevices/firmware](https://github.com/BruceDevices/firmware), коммит `2b6ba4d` («1.17»).

## Как собрать

```bash
git clone --recursive https://github.com/BruceDevices/firmware.git bruce-fw
cd bruce-fw
git checkout 2b6ba4d
git submodule update --init --recursive
# скопировать файлы оверлея поверх (кроме README.md, OVERLAY_README.md и .bin)
xcopy /E /Y ..\firmware\* .
# удалить из bruce-fw лишние OVERLAY_README.md и .bin, если они туда попали
pio run -e ESP32-C3-SuperMini-OLED
```

Готовый образ: `.pio/build/ESP32-C3-SuperMini-OLED/firmware.bin` (он же `Bruce-ESP32-C3-SuperMini-OLED.bin` в корне репозитория).

## Что изменено (кратко)

| Область | Файлы |
|---|---|
| Плата/сборка | `boards/ESP32-C3-SuperMini-OLED/*`, `custom_4Mb_c3.csv`, `platformio.ini`, `patch.py` (фикс `libnet80211` для esp32c3) |
| Дисплей/UI | `src/core/display.*`, `menu_items/*`, `theme.cpp`, `lib/DisplayDrivers/src/backends/lovyan.*` (LovyanGFX I2C SSD1306 128x64, 1-bit UI), `src/core/scrollableTextArea.cpp` |
| Кнопки/ввод | `src/hal/inputs/buttons.cpp`, `include/MenuItemInterface.h`, `src/core/mykeyboard.cpp` |
| Заставка Эллен | `src/core/ellen_boot_gif.h`, `lib/AnimatedGIF/*` (вендор 2.2.3), `src/core/startup_app.cpp`, `src/core/config.*`, `src/core/menu_items/ConfigMenu.*` |
| Wi-Fi (EU, thermal guard, анонимность) | `src/core/wifi/wifi_common.*`, `src/modules/wifi/*`, `src/core/menu_items/WifiMenu.*`, `src/core/serial_commands/wifi_commands.cpp`, `src/modules/wifi/wifi_recover_wordlist.h` |
| BLE (Jammer/Spam/Sniffer, анонимность) | `src/modules/ble/*`, `src/core/menu_items/BleMenu.cpp` |
| Bad BLE (BLE HID-клавиатура, сборка 7) | `lib/Bad_Usb_Lib/*` (LED-отчёт/NumLock, `advertiseOnDisconnect`, фикс `press()` для keypad), `src/modules/badusb_ble/ducky_typer.*` (`/BadUSB`, фикс `GUI SPACE`, `ALTSTRING`), `src/core/menu_items/BleMenu.cpp`, `ConfigMenu.cpp`, `src/core/config.*` (key delay 50 мс), `src/core/serial_commands/storage_commands.cpp` (`storage write` в LITE) |
| Выбор ПК в Bad BLE (сборка 8) | `src/modules/ble/ble_spam.{h,cpp}` (`BleSpamScanDevice`/`BleSpamTargetProfile`/`bleSpamScanRun(title)` в заголовке, `bleSpamGetScanDevices()`, `bleSpamGetBondedPeers()` — NVS-бонды NimBLE), `src/modules/badusb_ble/ducky_typer.cpp` (`badbleSelectPc()`: `Paired PC` → Windows-ПК → `All devices` / `Any PC` / `Rescan`, подпись `Wait <цель>`), `scripts/BadUSB/*` (пранк-скрипты `dir_c`, `matrix`, `cmd_spam`, `notepad_spam`, `rickroll`, `lock`, `logoff`, `reboot`, `shutdown`) |
| Swift Pair и экран ожидания (сборка 9) | `lib/Bad_Usb_Lib/BleKeyboard.cpp` (реклама: flags + appearance `0x03C1` + `0x1812` + Microsoft Swift Pair `0x0006` `03 00 80 <имя>`; имя в scan response), `src/modules/badusb_ble/ducky_typer.{h,cpp}` (`printStatusBadUSBBLE` по центру во всю ширину с переносом, `printBadBLEPairHint` — `Pair: <BLE name>` на экране ожидания) |
| Сброс бондов (сборка 10) | `src/modules/badusb_ble/ducky_typer.cpp` (`badbleForgetBonds()` — `deleteAllBonds()` с кратким подъёмом BLE-хоста, пункт `Forget paired` в `badbleSelectPc()` при наличии NVS-бондов, затем пересканирование) |
| Стабильность (сборка 11) | `src/core/powerSave.cpp` (WDT убран из `sleepModeOn/Off`, сброс таймеров диммера после пробуждения), `src/core/display.cpp` (реальные `0xAE`/`0xAF` для SSD1306, `checkDisplayHealth()` — отложенные off/wake и refresh конфигурации + кадра раз в 10 с, `wakeUpScreen()` восстанавливает панель), `include/globals.h` (`checkDisplayHealth()` в `check()`), `lib/DisplayDrivers/src/backends/lovyan.cpp` (`tft_display::native()` возвращает `this`), `src/main.cpp` (`[RESET]` + `/reset.log`: причина сброса и uptime прошлой сессии в RTC-памяти) |
| IR | `src/modules/ir/*` |
| Прочее | `src/core/powerSave.cpp`, `src/core/settings.*`, `src/core/config.*`, `src/core/serial_commands/cli.cpp`, `src/core/serial_commands/storage_commands.cpp`, `src/core/sd_functions.cpp`, `src/main.cpp`, `src/modules/pwnagotchi/*`, `src/core/USBSerial/USBSerial.h`, `lib/RTC/cplus_RTC.h`, `lib/utility/AXP192.h` |

Полное описание возможностей и отличий — в корневом `README.md` и `boards/ESP32-C3-SuperMini-OLED/README.md`.
