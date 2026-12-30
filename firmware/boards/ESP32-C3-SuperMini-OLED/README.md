# Bruce для ESP32-C3 SuperMini + SSD1306 128×64 (I2C)

Кастомный борд для официального [BruceDevices/firmware](https://github.com/BruceDevices/firmware) (main):
ESP32-C3 SuperMini (4 МБ flash, без PSRAM, RISC-V одноядерный) с монохромным OLED SSD1306 128×64 на I2C.
Диск: `D:\bruce_c3\firmware`, готовый образ: `D:\bruce_c3\Bruce-ESP32-C3-SuperMini-OLED.bin`.

## Что собрано

| Параметр | Значение |
|---|---|
| Env PlatformIO | `ESP32-C3-SuperMini-OLED` (`boards/ESP32-C3-SuperMini-OLED/`) |
| Образ | `Bruce-ESP32-C3-SuperMini-OLED.bin`, 2 543 376 Б (0x26CF10), прошивать по адресу **0x0** |
| Внутри | bootloader 0x0 + partition table 0x8000 + app 0x10000 (firmware.bin 2 477 840 Б / 0x25CF10) |
| Флеш | 4 МБ, DIO, 80 МГц; разделы: nvs 24K, factory 3776K (0x10000..0x3C0000), spiffs/LittleFS 256K (0x3C0000..0x400000) |
| RAM | 71 028 Б из 327 680 (21.7%), Flash 59.3% (2 292 318 Б из 3 866 624) |
| SHA256 образа | `5C92325378A1659BAFF4D30EC6A5BD027C1B70811D9B1F0A2AD923360F441483` |
| Бэкап | `D:\bruce_c3\Bruce-ESP32-C3-SuperMini-OLED.prev.bin` — предыдущая прошивка (сборка 10: 2 541 344 Б, SHA256 `115B298D3C0BD4BE68BA7F69E94626214897BBB8E74742344810E54CB39D246B`) |
| Сборка | `env_light` (`LITE_VERSION=1`, урезанные IR-протоколы, без JS, + `ENABLE_BADBLE=1` Bad BLE) + LovyanGFX 1.3.2 (`Panel_SSD1306`, `Bus_I2C`) |

Стоковая `custom_4Mb.csv` (factory 2.44 МиБ) не вмещала прежние разросшиеся сборки,
поэтому добавлена `custom_4Mb_c3.csv` с увеличенным factory (3.69 МиБ) и LittleFS 256 КБ.
`board_upload.maximum_size = 3866624` — теперь переполнение раздела ловится при сборке.

## Распиновка (по умолчанию в этой сборке)

| Что | GPIO | Примечание |
|---|---|---|
| OLED SDA | GPIO8 | адрес I2C `0x3C`, I2C0, 400 кГц |
| OLED SCL | GPIO9 | |
| OLED VCC | 3V3 | |
| OLED GND | GND | |
| Кнопка PREV (UP) | GPIO1 → GND | внутренняя подтяжка |
| Кнопка NEXT (DOWN) | GPIO0 → GND | внутренняя подтяжка |
| Кнопка SEL (OK) | GPIO6 → GND | внутренняя подтяжка |
| Удержание SEL (~0.6 с) | — | = Esc / Назад |
| PREV + NEXT вместе | — | = Esc / Назад |
| USB | GPIO18/19 | нативный USB-CDC (Serial) |

Опциональные внешние модули (можно переназначить в `Config → Set Device pins`):

| Модуль | Пины по умолчанию |
|---|---|
| IR TX / RX | GPIO10 / GPIO4 |
| SD-шина (SPI, опционально): SCK/MISO/MOSI/CS | GPIO4 / GPIO3 / GPIO5 / GPIO7 |
| UART (BadUSB): RX/TX | GPIO20 / GPIO21 |
| Buzzer | не назначен (`-1`; можно назначить на свободный GPIO) |

## Состав меню (сборка вычищена под C3)

Главное меню: **WiFi**, **BLE**, **IR**, **Files**, **Others**, **Config** (Files оставлен —
через него смотрятся пароли/хендшейки в LittleFS и WebUI).

- **WiFi:** AP info, Wifi Atks (deauth/beacon/handshake-сниффер), **Evil WiFi** (Evil Portal + Evil Portal Auto), NetCut, Wireguard,
  Responder, Brucegotchi, **Sniffer**, **WiFi Pass Recovery**, Config.
- **BLE:** **Bad BLE** (сначала выбор ПК: `Select PC`), **BLE Keyboard**, `Disconnect` (когда ПК подключён), BLE Spam, **BLE Sniffer**, **BLE Jammer**.
- **IR**, **Files** (LittleFS/WebUI/Connect/Mass Storage), **Others** (QRCodes; остальное скрыто как неподдерживаемое на C3),
  **Config** (Display & UI, Custom, System Config, Power, About).
- **Почищено в меню (128×64, моно):** из `Config → Display & UI` убраны `Brightness`, `Orientation`
  (поворот жёстко = 2), `UI Color`, `UI Theme`, `Menu Layout` (сетка на 128×64 нечитаема — всегда список),
  остался только `Screen Off`; в `Config → System Config → Advanced → Set Device pins` остались
  `I2C Finder` и `UART Pins` (убраны `SDCard Pins`, `BadUSB Pins`, `Buzzer Pin`, `Mic Pins`); `Toggle BLE API`
  скрыт в LITE, а `BadUSB/BLE` (Keyboard Layout, Key Delay, Show Output) возвращён в сборке 7 вместе с Bad BLE; из `Others` убран `Megalodon`. **Brucegotchi оставлен** (`WiFi → Brucegotchi`).
  В `env_light.lib_deps` (`platformio.ini`) убраны неиспользуемые PN532, MFRC522v2, ESP-ChameleonUltra, RF24,
  SmartRC-CC1101, TinyGPSPlus, FFT и Adafruit BusIO (FFT-инклюд в `mic.h` под `#if defined(HAS_MICROPHONE)`).
- **Убрано полностью** (код исключён из сборки через `build_src_filter`, ссылки вычищены из core):
  NFC/RFID (PN532/ST25R3916/MFRC522), CC1101/RF (SubGHz), NRF24, FM (Si4713), GPS, LoRa, Ethernet/W5500,
  Scripts (JS), Clock-меню, Connect-меню, WireTools, игра Megalodon (`tururururu.cpp`).
  Удалены пункты `Subghz Tx` и `Wigle/WDG Upload` в Files, RF/RFID-команды в Serial CLI, RF-шорткаты.
  Исправлен `storage free littlefs`: раньше печатал мусор (1070298280 для всех строк) из-за
  `%llu` + передачи `va_list` в `printf` в `USBSerial::vprintf`; теперь показывает реальные байты
  (`Total 262144 / Used ~61440 / Free ~200704`).

GPIO11–17 заняты флеш-памятью, GPIO18/19 — USB, GPIO20/21 — UART0. GPIO8/9 отданы OLED
(LovyanGFX ставит свой I2C-мастер; у C3 всего один I2C-контроллер, поэтому `i2c_bus`/`sys_i2c`
в прошивке не назначены). GPIO9 — strapping-пин BOOT, кнопка BOOT на плате уже есть.
Если OLED у вас подключён к другим пинам — поменяйте `TFT_SDA`/`TFT_SCL` в
`ESP32-C3-SuperMini-OLED.ini` (любые свободные GPIO, например 3/5) и пересоберите.
Если кнопок всего 2 — поправьте `interface.cpp` (`hal_buttons_init`/`hal_buttons_poll_*`).

## Новое в сборке 29.12.2026

- **Защита от перегрева везде.** Общий guard `deauthThermalGuard()` (`modules/wifi/deauther.cpp`): раз в секунду читает температуру чипа;
  при **≥65 °C** принудительно тормозит цикл (200 мс), при **≥78 °C** уходит в паузу до 25×100 мс с ранним выходом по Esc.
  Подключён в deauth/flood, Evil Portal/Auto, WiFi Sniffer, Brucegotchi, BLE Spam/Jammer, WiFi Atks (beacon), NetCut, Pwnagotchi spam,
  TV-B-Gone, Custom IR, IR Jammer и WiFi Pass Recovery (там свой порог). Атаки и зарядку одновременно не включать.
- **Гифка Эллен на boot.** Встроенный монохромный GIF 128×64 (12 кадров, ~1.3 с за проход) лежит в `src/core/ellen_boot_gif.h`
  и играется прямо из flash (`AnimatedGIF::openFLASH`, без файла в LittleFS и без копии в RAM); любая кнопка — пропуск.
  Библиотека `AnimatedGIF` 2.2.3 вендорена в `lib/AnimatedGIF`. В логе загрузки: `[GIF] 128x64 frames=12 err=0` и `[BOOT] Ellen GIF played`.
  (В первой сборке 29.12 гифка была полностью чёрной из-за ошибки генератора: `Image.convert("P")` оставлял белым индекс 255, а палитра была на 2 цвета;
  теперь `tools/make_ellen_boot.py` пишет индексы 0/1 явно, гифка перегенерирована.)
- **Config → Custom:**
  - `Boot Anim` — `Ellen` (по умолчанию), `Custom file` (`/boot.jpg` или `/boot.gif` в LittleFS/SD/теме; если файла нет — откат на Эллен),
    `Off` (статичный сплэш 1.5 с).
  - `Boot Text` — своя надпись до 20 символов (рисуется на сплэше; в режиме Эллен после гифки показывается 1.2 с).
  - `Anon Attacks` — вкл/выкл (по умолчанию **ON**).
- **Анонимность атак.** При `anonAttacks=true`: случайный MAC/hostname/SSID у Wi‑Fi-атак и Evil Portal, скрытая служебная AP,
  случайный MAC у BLE Jammer и BLE Spam (каждый пакет), случайный static-адрес у BLE Sniffer/сканера, `init("")` без имени устройства.
  Настройка доступна и из CLI: `settings anonAttacks 0|1`.
- **Автосон дисплея.** По умолчанию **120 с** (было 60); `Config → Screen Off` — ползунок `0..600` с шагом 10 с (0 = не гасить),
  за 5 с до выключения экран тускнеет. Старый `/bruce.conf` мигрирует автоматически (`configVersion 2`, `dimmerSet=120`).
  CLI: `settings dimmerSet <сек>` (999 → 600).
- **BLE Spam — два режима на выбор:** `Scan & Target` и `Mass Spam`; в конце **каждого** списка устройств есть пункт `Random / All`
  (спам всех устройств/пресетов этого типа вперемешку, случайный каждый пакет), Apple-атаки включены и в LITE.
  - **Scan & Target**: 5-секундный скан BLE (ESC — отмена), список ближайших устройств (имя или MAC + RSSI, сильнейшие сверху,
    в конце списка `Rescan`). Выбираешь устройство — прошивка определяет платформу по manufacturer data / Fast Pair UUID / имени / OUI
    и сама запускает подходящий профиль: Apple → `Apple Pairing Prompt` (случайные AirPods/Beats каждый пакет),
    Android → `Android Device Alert`, Samsung → `Samsung BLE Spam` (случайные Galaxy Buds/Watch), Windows → `Windows Swift Pair`.
    Если платформа не распознана — предлагается вручную выбрать тип атаки. Имя цели показывается в конфиге/на экране запуска.
  - **Mass Spam**: выбор типа (`Apple Pairing Prompt`, `Apple Action Modal`, `Apple Not Your Device`, `Android Device Alert`,
    `Windows Swift Pair`, `Samsung BLE Spam`, `BLE Beacon Spam`) → список устройств/пресетов этого типа, где **последним пунктом всегда `Random / All`**:
    - `Apple Pairing Prompt` / `Apple Not Your Device` — 27 устройств (AirPods/Beats/AirTag) + `Random / All` (случайное устройство каждый пакет);
    - `Apple Action Modal` — 12 модалов + `Random / All`;
    - `Android Device Alert` — выбор бренда (24 пункта): `All Brands (Random)` (смесь всех брендов и вендорских payload'ов каждый пакет),
      `Samsung` (EasySetup Buds/Watch + Fast Pair), `Google Pixel`, `Xiaomi` (Quick Connect + Fast Pair), `Redmi`, `POCO`,
      `Realme`, `OPPO`, `OnePlus`, `Vivo` (TWS-пейлоад 0x0837/0x8486 с удержанием модели 3–5 с + геймпад), `iQOO`, `Nokia`,
      `Tecno / Infinix` (oraimo), `Alcatel / TCL`, `ZTE / Nubia`, `Motorola`, `Nothing`, `Honor / Huawei` (Super Device + Fast Pair),
      `Sony`, `JBL`, `Bose`, `Anker / soundcore`, `LG`, `Generic Android`. У каждого бренда свои Fast Pair model ID (Android-попап
      «New device nearby» показывают устройства с Google Play Services); у брендов без публичных Fast Pair ID (ZTE/Nubia, Generic)
      идёт общий пул Fast Pair;
    - `Windows Swift Pair` — 7 версий: `Win 11 SwiftPair`, `Win 10 SwiftPair` (реальные Swift Pair-попапы, случайные имена
      Surface/Windows/Xbox каждый пакет), `Win 8.1 BLE list`, `Win 8 BLE list` (именованный BLE-реклама, устройство видно в списке
      Bluetooth без попапа), `Win 7 (no BLE)`, `Win Vista (no BLE)`, `Win XP (no BLE)` (нативного BLE-стека в этих ОС нет — идёт
      именованный BLE-beacon); затем `Random / All` (смесь всех версий и пресетов), 6 пресетов, сохранённые свои имена и `+ Add New Custom Name`;
    - `Samsung BLE Spam` — Galaxy Buds, Galaxy Watch, Generic Samsung, `Random / All` (случайно Buds/Watch каждый пакет);
    - `BLE Beacon Spam` — 5 пресетов, `Random / All` (случайное имя beacon каждый пакет), сохранённые свои имена и `+ Add New Custom Name`.
    Дальше конфиг (Adv ms, Gap ms, TX Power, MAC Rand) → запуск. Конкретный пресет спамит только себя, `Random / All` — все устройства этого типа по очереди/случайно.
  - **Важно:** BLE-реклама (legacy ADV) — широковещательная, поля «кому» у неё нет. Поэтому `Scan & Target` реально сканирует и выбирает
    конкретное устройство-цель, но пакет соответствующего платформе профиля физически слышат все устройства этой платформы в радиусе;
    отправить popup-рекламу ровно одному телефону стандартным BLE нельзя (для этого нужна бы была connectable-атака, а не popup-спам).
    Для отладки в serial выводятся строки `[BLESPAM] scan: ...`, `[BLESPAM] dev ...`, `[BLESPAM] target ...`, `[BLESPAM] run start/stop ...`.
  - **Ограничения Windows-режимов:** Swift Pair-попап есть только в Windows 10 (1703+) и 11; Windows 8/8.1 BLE поддерживают,
    но Swift Pair там нет (устройство просто появляется в списке Bluetooth); в Windows XP/Vista/7 нативного BLE-стека нет,
    поэтому пункты `Win 7 / Vista / XP` шлют только именованный BLE-beacon (его увидят BLE-сканеры/телефоны, но не сама ОС).

## Новое в сборке 7 (29.12.2026): Bad BLE

- **BLE HID-клавиатура в LITE.** В сборку добавлен флаг `-DENABLE_BADBLE=1` (`boards/ESP32-C3-SuperMini-OLED/ESP32-C3-SuperMini-OLED.ini`): гейты
  `#if !defined(LITE_VERSION) || defined(ENABLE_BADBLE)` в `ducky_typer.h/.cpp`, пункты `BLE → Bad BLE` и `BLE → BLE Keyboard`
  (+ `Disconnect`, когда ПК подключён), в `Config → System Config → Advanced` снова виден `BadUSB/BLE` (Keyboard Layout, Key Delay, Show Output).
  USB BadUSB на ESP32-C3 невозможен (у C3 нет USB OTG HID, только USB-Serial/JTAG), поэтому Bad BLE работает по Bluetooth BLE.
- **Скрипты:** DuckyScript-файлы `*.txt` из `/BadUSB` (если папки нет — из корня LittleFS); меню `Bad BLE → LittleFS → файл`.
  Заливка по Serial CLI (работает и в LITE): `storage write /BadUSB/name.txt <размер>` → текст → строка `EOF`
  (`_readFileFromSerialLite` в `storage_commands.cpp`; `writeByte`/Ymodem остались только для полной сборки). Примеры — в `scripts/BadUSB/`.
- **Независимость от раскладки ПК:** `ALTSTRING <текст>` печатает ASCII-латиницу Alt-кодами цифровой клавиатуры — работает и при русской,
  и при английской раскладке (на ПК проверено: `ALTSTRING cmd` в окне «Выполнить» даёт `cmd`). `ALTCHAR`/`ALTCODE` — одна буква/код.
  `BleKeyboard::ensureNumLockOn()` сам включает NumLock, если хост сообщил в LED-отчёте, что он выключен (LED-отчёт теперь логируется
  только при изменении: `BRUCE KEYBOARD: LED report 0x01 (numlock=1)`). `sendAltString` на время Alt-кодов снижает задержку отчётов до 20 мс
  (~0.3–0.4 с/символ), затем возвращает `badUSBBLEKeyDelay`.
- **Исправления BLE-стека:**
  - `BleKeyboard::begin()` вызывает `advertiseOnDisconnect(true)` — после обрыва связи реклама перезапускается и ПК может переподключиться сам;
  - `BleKeyboard::press()`: коды `KEY_KP_ENTER`/`KEY_KP_1..KEY_KP_7` (0xE0..0xE7) больше не перехватываются веткой «raw HID modifier» —
    все `0x88..0xEB` из `keys.h` маппятся в HID usage `k - 0x88`, поэтому цифры цифровой клавиатуры реально доходят до хоста;
  - `onDisconnect` сбрасывает `m_subCount`, когда подключений не осталось;
  - `badUSBBLEKeyDelay` по умолчанию 50 мс (было 10), `validateBadUSBBLEKeyDelay()` клампит 50..500 — BLE HID не теряет клавиши на 10 мс;
  - `findDuckyCommand`/`findDuckyCombination` больше не используют общий статический кэш (указатели алиасились, и `GUI SPACE` нажимал только `SPACE`).
- **Проверено на реальной плате (COM11 + Windows):** спаривание BLE (bleak `pair()`), появление «Клавиатура HID» в Windows, авто-переподключение
  и подписка на уведомления; `GUI SPACE` в `t1.txt` переключил раскладку Run-диалога 0x0419 → 0x0409 и напечатал `cmd`;
  `demo.txt` на русской раскладке: `GUI r` → `ALTSTRING cmd` → `ENTER` → `color 2 & dir /c` → `start notepad` — открылись cmd и Блокнот.
- **Нюанс:** полный образ по `0x0` стирает NVS (ключи спаривания BLE). После перепрошивки удалите старое устройство в Windows
  (Параметры → Bluetooth) и спарьте заново.

## Новое в сборке 8 (29.12.2026): выбор ПК в Bad BLE и пранк-скрипты

- **Выбор компьютера.** При запуске `BLE → Bad BLE` прошивка сначала сканирует BLE (~5 с, ESC — отмена; `bleSpamScanRun()`
  в `src/modules/ble/ble_spam.cpp` — общий классификатор платформ с BLE Spam `Scan & Target`) и открывает меню `Select PC`:
  - `Paired PC xx:xx` — компьютеры, уже спаренные с BLE-клавиатурой Bruce (NVS-бонды NimBLE: `getNumBonds()`/`getBondedAddress()`,
    до 3 штук). Windows-ПК сам по BLE не рекламируется, поэтому после первого спаривания свой компьютер виден здесь;
  - найденные рядом Windows-ПК (Microsoft manufacturer data 0x0006 / Swift Pair, имена `Windows/Surface/Laptop/Desktop/ThinkPad`) — с RSSI;
  - `All devices >` — все найденные BLE-устройства с меткой платформы (`Win/Apple/Andr/Sams/?`), `Any PC` — не привязываться к имени
    (ждать любой подключившийся ПК, на экране `Waiting Victim`), `Rescan` — повторить скан.
  Выбранный ПК показывается на экране ожидания подключения (`Wait <имя>`). BLE-реклама широковещательная, поэтому выбор ПК — это
  подпись/ориентир, а не адресная доставка: подключиться может любой спаренный хост.
- **Пранк-скрипты в `/BadUSB`** (вместо `demo/lock/reboot/shutdown`): `dir_c.txt` (`cmd /k color 2 & dir /c`), `matrix.txt`
  (`cmd /k color 0a & tree /f`), `cmd_spam.txt` (10 окон cmd), `notepad_spam.txt` (12 Блокнотов), `rickroll.txt`,
  `lock.txt`, `logoff.txt`, `reboot.txt`, `shutdown.txt`; все на `ALTSTRING` (не зависят от раскладки ПК). Примеры — в `scripts/BadUSB/`.
- **Проверено на реальной плате (COM11 + Windows, сборка без `Paired PC`):** скан нашёл 9–10 BLE-устройств и определил Windows-ПК;
  в меню `Select PC` выбран Windows-ПК → `LittleFS` → `dir_c.txt` → спаривание (bleak `pair()`) → `SEL` → на ПК открылось
  `cmd.exe /k color 2 & dir /c` на русской раскладке. Список `Paired PC` (NVS-бонды) добавлен в финальной пересборке и прошит без повторного теста.
- **Файлы:** `src/modules/ble/ble_spam.h` — `BleSpamScanDevice`/`BleSpamTargetProfile`/`bleSpamScanRun(title)` вынесены в заголовок,
  добавлены `bleSpamGetScanDevices()` и `bleSpamGetBondedPeers()`; `src/modules/badusb_ble/ducky_typer.cpp` — `badbleSelectPc()`
  и подпись `Wait <цель>` в `ducky_startKb`.

## Новое в сборке 9 (30.12.2026): спаривание с чужим Windows 10 (Swift Pair) и читаемый экран ожидания

- **Swift Pair в рекламе BLE-клавиатуры.** В `BleKeyboard::begin()` (`lib/Bad_Usb_Lib/BleKeyboard.cpp`) пакет рекламы теперь:
  flags `0x06` + appearance `0x03C1` (клавиатура) + HID UUID `0x1812` + **Microsoft Swift Pair** (manufacturer data `0x0006`,
  `03 00 80` + имя устройства, до 13 байт) — всего ≤ 31 байта. Имя устройства (`BLE name`, по умолчанию `jbl flip 3`)
  перенесено в scan response (активный скан). На Windows 10 (1703+) и 11 при запуске `Bad BLE` всплывает системное уведомление
  «Новое устройство: <имя>» с кнопкой «Подключить» — спаривать не нужно вручную через Параметры → Bluetooth.
  Раньше имя было в основном пакете рекламы, а Swift Pair-данных не было: чужой ПК видел клавиатуру в списке «Добавить устройство»,
  но сам не подключался, и на экране Bruce оставалось `Waiting Victim`.
- **Экран ожидания подключения.** `printStatusBadUSBBLE()` больше не обрезает статус до ~10 символов (старый сдвиг x=55 px):
  статус рисуется по центру всей ширины (до 20 символов в строке, длинный переносится на вторую строку).
  Под статусом выводится подсказка `Pair: <BLE name>` — что именно искать/подключать на ПК (`printBadBLEPairHint()`).
- **Проверено на реальной плате (COM11 + Windows 10 22H2):** после прошивки NVS стёрт, старый бонд Windows удалён (`unpair_async`),
  повторный скан bleak видит в рекламе `service_uuids: 00001812-…`, `manufacturer_data 0x0006: 03 00 80 6a 62 6c …` («jbl flip 3»),
  имя в scan response; `Any PC` → `LittleFS` → скрипт → `pair()` проходит, `Client subscribed`, LED-отчёт `numlock=1`,
  Windows показывает `paired: True, conn: 1` и переподключается сам.
- **Файлы:** `lib/Bad_Usb_Lib/BleKeyboard.cpp` (Swift Pair + scan response), `src/modules/badusb_ble/ducky_typer.cpp`
  (`printStatusBadUSBBLE` по центру, `printBadBLEPairHint`, подсказка `Pair: <имя>` в `ducky_setup`), `ducky_typer.h`.

## Новое в сборке 10 (30.12.2026): `Forget paired` — сброс устаревших бондов BLE

- **Причина «ждёт подключения» на своём ПК:** если в Windows удалить устройство `jbl flip 3` (или переустановить Windows),
  а в NVS Bruce остался старый бонд, Windows при повторном спаривании предлагает новые ключи, а Bruce помнит старые —
  спаривание не проходит, и клавиатура бесконечно висит на `Waiting Victim`. Проверено: бонды в NVS переживают перезагрузку
  (`[BLESPAM] bonded peers: 1`, `Paired PC e4:48`), авто-переподключение Windows после перезагрузки Bruce работает
  (`lib connected` → `Paired successfully` → `Client subscribed` → `LED report 0x01`), т.е. ломается именно рассинхрон бондов.
- **Решение:** в меню `Select PC` при наличии спаренных ПК появился пункт **`Forget paired`** — удаляет все бонды NimBLE
  (`NimBLEDevice::deleteAllBonds()`, хост BLE поднимается на время операции и снова деинициализируется), затем сразу
  пересканирует и показывает список без `Paired PC`. После этого на ПК нужно удалить `jbl flip 3` (если он там ещё есть)
  и спарить заново — по Swift Pair-уведомлению или через Параметры → Bluetooth. LittleFS/скрипты не затрагиваются.
- **Проверено на реальной плате (COM11 + Windows 10 22H2):** `Forget paired` → `[BADBLE] forgot 1 paired PC(s), ok=1`,
  повторный скан `bonded peers: 0`; чистое спаривание `pair()` → `paired ok` / `subscribed`; после сброса платы
  `Paired PC e4:48` → авто-подключение Windows без нажатий на ПК.
- **Файлы:** `src/modules/badusb_ble/ducky_typer.cpp` (`badbleForgetBonds()`, пункт `Forget paired` в `badbleSelectPc()`).

## Новое в сборке 11 (30.12.2026): ребут после Sleep и чёрный экран

- **Ребут после `Config → Power → Sleep` (подтверждено на плате).** Симптом: после пробуждения из Sleep
  через ~5 с в Serial `E task_wdt: Task watchdog got triggered ... Rebooting...`, затем
  `rst:0xc (RTC_SW_CPU_RST),boot:0xf (SPI_FAST_FLASH_BOOT)` — устройство уходило в ребут-цикл при каждом
  пробуждении. Причина: `sleepModeOff()` вызывал `enableCore0WDT()/enableLoopWDT()/feedLoopWDT()`;
  `loopTask` кормит WDT только перед `loop()`, а `loop()` в Bruce не возвращается (`mainMenu.begin()` —
  бесконечный цикл), поэтому через 5 с (`CONFIG_ESP_TASK_WDT_TIMEOUT_S=5`, PANIC=y) срабатывал task WDT panic.
  **Исправление:** `sleepModeOn()/sleepModeOff()` больше не трогают WDT; `sleepModeOff()` дополнительно
  сбрасывает `previousMillis`/`isScreenOff`/`dimmer`, чтобы экран не гас сразу после пробуждения.
  Проверено: Sleep → пробуждение → +12 с, `resets=0`, меню на месте.
- **Чёрный экран SSD1306.** В сборке 10 `tft.setSleepMode()` только ставил флаг, `panelSleep()`/`turnOffDisplay()`
  для OLED не слали в панель ничего, `wakeUpScreen()` не перерисовывал кадр — при просадке питания (BLE/Wi‑Fi TX)
  или I2C-глитче контроллер SSD1306 мог потерять регистры/GDDRAM и остаться чёрным до перезагрузки.
  **Исправление:** `src/core/display.cpp` — реальные `0xAE`/`0xAF` в `panelSleep()`, а `checkDisplayHealth()`
  (из `check()`, только в main-задаче: `Bus_I2C` не потокобезопасен) обрабатывает отложенные off/wake от
  input-задачи и раз в 10 с пересылает конфигурацию SSD1306 (start line, remap, COM scan, scroll off,
  display-on-resume, clock, mux 1/64, offset, horizontal addressing, charge pump, COM pins, invert, contrast)
  и полный кадр 128×64 через `Panel_SSD1306::display(0,0,w,h)`; `tft_display::native()` в
  `lib/DisplayDrivers/src/backends/lovyan.cpp` теперь возвращает `this`. Диммер (120 с) реально гасит экран
  (`0xAE`), первое нажатие будит, перерисовывает кадр и не превращается в клик. Периодический refresh
  проверен циклами Bad BLE (8 циклов: heap стабилен 164.6–165.5 КБ, ребутов нет).
- **Журнал причин сброса.** `src/main.cpp` + `include/globals.h`: при загрузке в Serial и в `/reset.log`
  (LittleFS, ротация при >900 Б) пишется `boot=N reason=... (код) rom=... (код) prev_uptime=...s heap=...`
  (RTC-память хранит счётчик загрузок и uptime прошлой сессии, обновляется раз в 10 с из `resetLogTick()`).
  `storage read /reset.log` по Serial CLI или `cat /reset.log`. `POWERON` — включение питания, `BROWNOUT` —
  просадка питания (батарея/кабель/boost), `TASK_WDT`/`INT_WDT` — зависание, `PANIC` — исключение,
  `SW_RESTART` — `ESP.restart()`, `USB_UART` — сброс при открытии COM-порта (норма при прошивке/мониторе).
  Проверено на плате: `power reboot` → `reason=SW_RESTART(3) rom=12(SW_CPU)` в логе.
- **Проверено на реальной плате (COM11, сборка 11):** загрузка, `[RESET]` в Serial и `/reset.log`,
  Sleep → wake без ребута, `power reboot` → `SW_RESTART` в логе, диммер 5 с (гаснет, ребутов нет),
  8 циклов `Bad BLE → Select PC → Esc` (heap без утечек, меню Main Menu), спаривание с Windows 10 22H2
  после прошивки (`paired: True, conn: 1`, `bonded peers: 1`, `Paired PC e4:48`), Esc при активном BLE.
- **Файлы:** `src/core/powerSave.cpp`, `src/core/display.cpp`, `include/globals.h`, `src/main.cpp`,
  `lib/DisplayDrivers/src/backends/lovyan.cpp`.

## Прошивка

1. Перевести плату в загрузчик: зажать **BOOT** (GPIO9), подключить USB-C, отпустить BOOT.
   В диспетчере устройств появится COM-порт (`COMx`). Если порт не появился — драйверы USB-Serial/JTAG
   (Windows 10/11 обычно ставит сам) или попробуйте другой кабель (нужен data-кабель).
2. Прошить (одной командой или скриптом):

```powershell
# вариант 1: готовый скрипт (порт обязателен)
powershell -ExecutionPolicy Bypass -File D:\bruce_c3\flash_bruce_c3.ps1 -Port COM5

# вариант 2: вручную (сброс/частота по умолчанию, 460800 надёжнее 921600)
C:\Users\IVAN\.platformio\penv\Scripts\esptool.exe --chip esp32c3 --port COM5 --baud 460800 write_flash -z --flash_mode dio --flash_freq 80m --flash_size 4MB 0x0 D:\bruce_c3\Bruce-ESP32-C3-SuperMini-OLED.bin
```

3. После прошивки — RESET или передёрнуть USB. При первом старте Bruce создаст LittleFS.
4. Управление: PREV/NEXT листают, SEL — выбор/вход, удержание SEL (~0.6 с) или PREV+NEXT — назад/Esc.

Экраны Bluetooth (BLE Spam: списки атак/устройств, конфиг, запуск, стоп; BLE Sniffer: статус, список пакетов, детали)
переведены на компактную монохромную раскладку 128×64: статусбар 12 px, заголовок 6×16, строки 6×8, без перекрытий и «серых» пикселей.
В BLE Spam: PREV/NEXT — выбор, SEL — вход/старт/стоп, ESC — назад; в конфиге SEL — редактировать/подтвердить, PREV/NEXT — менять значение, ESC — отмена.

**BLE Jammer** (`BLE → BLE Jammer`, встроенное радио, без NRF24) — стартует сразу при входе:
непрерывный flood BLE-рекламой с рандомным MAC и случайными данными каждый пакет
(минимальный интервал рекламы 20 мс, TX 9 dBm), встроенный thermal guard (≥65 °C тормозит, ≥78 °C остывает).
Моно-экран: заголовок `BLE JAMMER`, строки `Pkts`, `Rate`, `Temp`, футер `SEL/ESC=Stop`; выход — SEL или ESC.

**WiFi Pass Recovery** (`WiFi → WiFi Pass Recovery`, теперь и в LITE) — офлайн-подбор пароля WPA
по `.pcap` из `/BrucePCAP/handshakes` (их пишет WiFi Sniffer/Brucegotchi) со словарём из `/wordlists`.
При первом входе прошивка сама создаёт `/wordlists/default.txt` — встроенный список топ-1000
популярных паролей (длина 8–63, под WPA), так что меню не пустое; свои словари (`.txt/.lst/.csv`)
можно докладывать в `/wordlists` через Files/WebUI. Если в `/BrucePCAP/handshakes` ещё нет `.pcap`,
показывается сообщение `No PCAP! Capture via WiFi Sniffer first` (сначала снимите рукопожатие в
`WiFi → Sniffer` или `WiFi → Brucegotchi`).
На C3 CPU поднимается только до 160 МГц (не 240), после выхода возвращается к штатной частоте.
Моно-экран: `SSID`, `Tries/rate`, `Elapsed`, футер `SEL=Abort`; если SSID не найден в pcap — клавиатура `Enter SSID:`.
При успехе — экран `PASSWORD FOUND` (пароль в 1–2 строки по 20 симв., длинный показывается началом/хвостом),
полный пароль дописывается в `/BrucePCAP/recovered.txt` (LittleFS, смотреть в Files → LittleFS → BrucePCAP).
`NO MATCH` — если словарь кончился; выход по любой кнопке, при отмене — без лишних окон.

Wi‑Fi Sniffer и Brucegotchi возвращены в LITE-сборку (`Wi‑Fi → Sniffer`, `Wi‑Fi → Brucegotchi`) и тоже
переведены на компактный монохромный экран 128×64. Wi‑Fi Sniffer: статусбар, заголовок «WIFI SNIFFER» + канал,
режим/счётчики пакетов/EAPOL/HS/beacon, футер; NEXT/PREV — канал, SEL — меню (новый файл, режим захвата,
deauth, сброс счётчиков, выход), ESC — выход. Brucegotchi: морда 6×16, фраза в 2 строки, строка
CH/HS/AP/F, футер; SEL — меню (Find friends, Pwngrid spam, All Ch, Main Menu), ESC — выход.
В меню захвата/спама действуют те же PREV/NEXT/SEL/ESC.

**Evil WiFi** (`WiFi → Evil WiFi`) — подменю из двух пунктов:
- **Evil Portal** — ручной режим (как раньше): выбор Custom Html/Default, SSID (свой или из `Add Evil Wifi`),
  шлюз, затем точка и моно-экран портала.
- **Evil Portal Auto** — автоматический перехват Wi‑Fi пароля без лишних меню и без ввода со стороны жертвы:
  1. сканирует эфир и показывает **список сетей на выбор** (самые сильные сверху, `#` = с паролем,
     рядом RSSI и канал; PREV/NEXT — выбор, SEL — старт, ESC — отмена/выход). Выбранную сеть клонирует
     её SSID/каналом открытой точкой и шлёт deauth от BSSID настоящей сети по кругу (broadcast + **адресно**
     каждому клиенту, чей MAC замечен в эфире на этом BSSID: современные телефоны часто игнорируют
     broadcast-deauth). Кадры отправляются по одному раз в 30 мс (`en_sys_seq=true`, при нехватке
     TX-буферов — короткий ретрай и пропуск), поэтому `TX err` больше не растёт лавиной. Экран в фазе 0:
     `Deauth:ON HS:wait`, ниже `Clients:0 HS...` → `Kick N cl` (появились клиенты на 2.4 ГГц BSSID)
     или `TX err N` (драйвер реально не отправил deauth);
  2. параллельно слушает эфир в promiscuous-режиме и ловит WPA 4-way handshake (M1/M2/M3/M4) от телефона,
     который автоматически переподключается к настоящей сети; сохраняет в
     `/BrucePCAP/handshakes/HS_<MAC>_<SSID>.pcap` (экран: `Deauth:ON HS:wait → M1 → OK`); запись в pcap
     дожидается всех пришедших слотов (M1/M2/M3), только потом запускается крак;
  3. как только пойман M1+M2 (или M2+M3), в фоне (не блокируя портал) перебирает встроенный словарь
     `/wordlists/default.txt` (топ-1000 WPA-паролей; создаётся автоматически при первом входе); экран
     показывает `Crack 123/1000` и `Trying N pw/s`. Скорость на C3 — примерно **7 паролей/с**
     (топ-1000 перебирается ~2.5 минуты). M2 от современных телефонов может быть длиннее 256 байт
     (RSN IE в key data) — буфер EAPOL в кракере увеличен до 512 байт, иначе MIC считался неверно;
  4. пароль найден → точка перезапускается как WPA2-клон с настоящим паролем (SSID/канал те же) — телефон
     с сохранённой сетью подключается к ней сам, без ввода пароля; пароль показывается попапом `PASSWORD!`,
     строкой `Pass: ...` на экране и дописывается в `/BrucePCAP/recovered.txt`; при следующем запуске
     Evil Portal Auto на эту сеть пароль берётся из `recovered.txt` и WPA2-клон поднимается сразу;
  5. если пароль не найден в словаре (или сеть не WPA2) — остаётся открытый клон + captive portal:
     подключившиеся вручную видят страницу «Router Update» и вводят пароль Wi‑Fi; пароль показывается
     попапом `CAPTURED!` (полный пароль, `AnyKey=OK`, гаснет через 10 с) и пишется в
     `/BruceEvilCreds/default_creds_1.csv` (`password: ...`).
**Важные ограничения:**
- **Только 2.4 ГГц.** ESP32-C3 не имеет 5 ГГц радио. Если телефон подключён к той же сети на 5 ГГц
  (роутер раздаёт один SSID на 2.4+5 ГГц) или к другому BSSID/репитеру на другом канале — deauth с C3
  до него не доходит, handshake не ловится, и телефон остаётся в настоящей сети. Для проверки нужно
  отключить 5 ГГц на роутере или выбрать сеть, где телефон сидит именно на 2.4 ГГц (на экране должно
  появиться `Kicking 1 client`, затем `HS:M1 → OK`).
- **Автоподключение к открытому клону не работает** на Android/iOS/Windows: они видят смену защиты
  WPA2→Open у сохранённой сети и не подключаются сами. Автоподключение к клону возможно только после
  взлома пароля (п. 4, WPA2-клон с настоящим паролем) и только если пароль есть в словаре; иначе — ручное
  подключение к открытому клону и страница входа.
- **Проверка на реальном хендшейке** (сеть `#lesnaya`, M1+M2+M3, M2 = 271 байт): исправленный кракер
  перебрал встроенный топ-1000 за ~145 с (~7 паролей/с на C3), совпадения нет — пароль не из топ-1000.
  Топ-10000 на C3 занял бы ~25 минут, поэтому словарь оставлен компактным; для реального взлома
  используйте свой словарь в `/wordlists/` (или офлайн на ПК: hcxpcapngtool + hashcat по pcap из
  `/BrucePCAP/handshakes/`).
- Сети WPA3/SAE и WPA2 с обязательным PMF (802.11w) игнорируют классический deauth — для них остаётся
  только ручной сценарий с открытым клоном.
Если рядом нет сетей — точка поднимется как `Free Wifi` без deauth. `SEL` — пауза/включить deauth,
`ESC → View Creds / Exit Portal`. Ручной Evil Portal (Custom Html, выбор SSID, Deauth+Clone+Verify) остался
в `WiFi → Wifi Atks → <сеть>`.

Evil Portal переведён на монохромный экран 128×64 (AP, число жертв/статус deauth, последняя строка перехвата,
`SEL=Deauth`, `ESC=Menu`), а «View File» / `ScrollableTextArea` и `File Info` получили моно-раскладку
(заголовок 6×16, 3 строки 6×8, прокрутка NEXT/PREV, выход SEL/ESC). Логины сохраняются в
`/BruceEvilCreds/<шаблон>_creds.csv` на LittleFS: смотреть через `ESC → View Creds` во время портала или
`File → LittleFS → BruceEvilCreds → файл → View File`; также доступны по `http://172.0.0.1/creds` с телефона,
подключённого к точке портала (если включён `allowGetCreds`).

Веб-флешер (Chrome/Edge) тоже подойдёт: файл `Bruce-ESP32-C3-SuperMini-OLED.bin` целиком по адресу `0x0`.
Если прошивка не стартует — стереть флеш (`esptool.exe --chip esp32c3 --port COMx erase_flash`) и прошить снова.
Если запись обрывается на 460800 (`PermissionError`/`device not working` у native USB CDC) — прошивать на `--baud 115200`.

## Пересборка

```powershell
cd D:\bruce_c3\firmware
C:\Users\IVAN\.platformio\penv\Scripts\pio.exe run -e ESP32-C3-SuperMini-OLED
# если firmware.bin не менялся и post-скрипт не пересобрал итоговый образ:
C:\Users\IVAN\.platformio\penv\Scripts\pio.exe run -e ESP32-C3-SuperMini-OLED -t build-firmware
```

Образ: `D:\bruce_c3\firmware\Bruce-ESP32-C3-SuperMini-OLED.bin` (копировать в `D:\bruce_c3\`).
Первая сборка качает тулчейн и библиотеки (~10 мин), инкрементальная — 1–3 мин.

### Правки, которые понадобились для C3 (в форке `D:\bruce_c3\firmware`)

- `patch.py` — `esp32c3` (и другие RISC-V) отнесены к тулчейну `toolchain-riscv32-esp` (раньше искался xtensa-objcopy).
- `lib/utility/AXP192.h`, `lib/RTC/cplus_RTC.h` — `&Wire1` заменён на `&Wire`, когда у чипа один общий I2C-контроллер (`SOC_HP_I2C_NUM < 2`).
- `custom_4Mb_c3.csv` — новая таблица разделов (factory 0x3B0000, spiffs 0x40000).
- `boards/ESP32-C3-SuperMini-OLED/` — `.ini`, `interface.cpp`, этот README.
- `ESP32-C3-SuperMini-OLED.ini` → `build_src_filter` — исключены `modules/{rf,NRF24,fm,rfid,gps,ethernet,lora}`,
  меню `RFMenu/NRF24/FMMenu/RFIDMenu/GpsMenu/LoRaMenu/EthernetMenu/ScriptsMenu/ClockMenu/ConnectMenu/WireToolsMenu`
  и `serial_commands/{rf_commands,rfid_commands}`; из core убраны их include/пункты/настройки/пины.
- `modules/ble/ble_jammer.{h,cpp}` — новый нативный BLE Jammer; `modules/wifi/wifi_recover.cpp` — включён в LITE и переведён на моно-UI;
  `modules/wifi/wifi_recover_wordlist.h` — встроенный дефолтный словарь (топ-1000, SecLists `Pwdb_top-10000.txt`, MIT),
  при входе в WiFi Pass Recovery автоматически пишется в `/wordlists/default.txt`, если его ещё нет.
- 29.12: `lib/AnimatedGIF` (вендор 2.2.3, строки `bitbank2/AnimatedGIF` в `platformio.ini` закомментированы), `src/core/ellen_boot_gif.h`
  и `tools/make_ellen_boot.py`; `display.{h,cpp}` (`showGif(data,size)`, `openFLASH`), `main.cpp` (`bootPlayEllenGif`, `bootAnim`, `customBootText`).
- 29.12: `deauther.{h,cpp}` (`deauthThermalGuard`), `wifi_common.{h,cpp}` (anon helpers), `evil_portal.{h,cpp}` (`applyApIdentity`),
  `wifi_atks.cpp`, `ble_sniffer.cpp`, `ble_spam.cpp` (Scan & Target + Mass Spam, Apple в LITE, анонимность, thermal guard),
  `TV-B-Gone.cpp`, `custom_ir.cpp`, `ir_jammer.cpp`, `pwnagotchi*`, `netcut.cpp`, `wifi_recover.cpp` (thermal guard).
- 29.12: `config.{h,cpp}` (`bootAnim`, `customBootText`, `anonAttacks`, `configVersion=2`), `powerSave.cpp`/`settings.cpp`/`ConfigMenu.*`
  (автосон 120 с по умолчанию, ползунок `Screen Off`, меню `Custom`), `serial_commands/settings_commands.cpp`.
- 29.12 (сборка 5): чистка меню под 128×64 — `ConfigMenu.cpp` (`Display & UI`: только `Screen Off`; `Pins Setup`: только
  `I2C Finder` и `UART Pins`), `OthersMenu.cpp` (без `Megalodon`), `interface.cpp` (поворот = 2 и список главного меню
  форсируются), `build_src_filter` без `tururururu.cpp`/`timer.cpp`, `platformio.ini` `env_light.lib_deps` без
  PN532/MFRC522v2/ChameleonUltra/RF24/SmartRC-CC1101/TinyGPSPlus/FFT/Adafruit BusIO, `mic.h` (`<fft.h>` под `HAS_MICROPHONE`).
  Brucegotchi не тронут. Батарейный делитель/ADC не добавлялись (плата остаётся rev 1.0).
- 29.12 (сборка 7, Bad BLE): `lib/Bad_Usb_Lib/{Bad_Usb_Lib.h,BleKeyboard.h,BleKeyboard.cpp}` (HID LED-отчёт/NumLock,
  `ensureNumLockOn`, `advertiseOnDisconnect`, фикс `press()` для keypad), `src/modules/badusb_ble/ducky_typer.{h,cpp}`
  (гейты `ENABLE_BADBLE`, `/BadUSB` с фолбэком на `/`, фикс кэша `findDuckyCommand/findDuckyCombination`, `ALTSTRING`/`ALTCHAR`/`ALTCODE`),
  `src/core/menu_items/BleMenu.cpp`, `ConfigMenu.cpp`, `src/core/config.{h,cpp}` (key delay 50 мс, кламп 50..500),
  `src/core/serial_commands/storage_commands.cpp` (`storage write` в LITE), `ESP32-C3-SuperMini-OLED.ini` (`-DENABLE_BADBLE=1`).

### Про окружение PlatformIO

Диск C: был забит в ноль — `C:\Users\IVAN\.platformio` перенесён на `D:\platformio`
(папки `packages`, `platforms`, `tools`, `dist`, `python3` — через junction, старые пути работают).
Temporary-каталоги компилятора на C: — на момент сборки свободно ~9 ГБ.

## Важно

- Сборка 11 (30.12.2026) прошита на плату и проверена: ребут после Sleep устранён (Sleep → wake → +12 с, resets=0),
  SSD1306 восстанавливается после сбоев и реально гаснет по диммеру, `[RESET]`/`/reset.log` пишут причину сброса
  (`power reboot` → `SW_RESTART`). Образ: 2 543 376 Б, SHA256 `5C92325378A1659BAFF4D30EC6A5BD027C1B70811D9B1F0A2AD923360F441483`.
  Если ребуты повторятся — посмотреть `/reset.log` (`storage read /reset.log`): `BROWNOUT` укажет на просадку питания
  (батарея/кабель/boost), `PANIC`/`WDT` — на программный сбой.
- Сборка 7 (Bad BLE, 29.12.2026, вечер) прошита на плату и проверена на Windows: спаривание BLE HID, `GUI SPACE` (Win+Space) и
  `ALTSTRING`-скрипты на русской раскладке (см. раздел «Новое в сборке 7»). Образ: 2 536 304 Б, SHA256 `8A6A0ECFBBF0F3D3E3C18488CEE9DFC87868080133BBCC504CA1CED831BF64F5`.
- Сборка 29.12 (вечер, с фиксом гифки и `Random / All`) прошита на реальную плату (ESP32-C3 SuperMini + SSD1306, COM11) и проверена:
  загрузка до главного меню, `[GIF] 128x64 frames=12 err=0`, `[BOOT] Ellen GIF played` (гифка реально рисуется, не чёрная),
  миграция конфига (`configVersion 2`, `dimmerSet 120`, `bootAnim 0`, `anonAttacks true`), CLI `settings dimmerSet 180/999/120` → `180/600/120`, `ls /`.
  Через serial-навигацию (`nav`/`options`) проверены: `BLE Spam → Scan & Target` (скан нашёл 9 устройств, выбор сильнейшей цели Windows → автопрофиль,
  запуск, 326 пакетов за ~2.2 с, штатный стоп), `BLE Spam → Mass Spam → Apple Pairing Prompt → AirPods Pro` (type 0 dev 0, 304 пакета за ~2 с, стоп без падений),
  `Windows Swift Pair → Generic Swift Pair` (type 4 dev 0, 302 пакета за ~2 с) и пункт `Random / All` (последний в списке устройств) у всех 7 типов:
  Apple Pairing (type 0 dev 27, 303–352 пакета), Apple Action (type 1 dev 12, 323), Apple Not Your Device (type 2 dev 27, 326),
  Android (type 3 dev 2, 325), Windows Swift Pair (type 4 dev 6, 326), Samsung (type 5 dev 3, 326), BLE Beacon (type 6 dev 5, 327) — все со штатным стопом
  и возвратом в главное меню без падений. Проверено также: компиляция,
  размеры, таблица разделов, корректность образа (esptool image_info: ESP32-C3, 4MB, DIO, 80m), соответствие конфига OLED инструкции `lib/DisplayDrivers/README.md`.
- Если экран перевёрнут — поворот жёстко задан в `interface.cpp` (`bruceConfigPins.rotation = 2`), пункт Orientation из меню убран.
- Из-за `LITE_VERSION=1` часть тяжёлых функций урезана (IR-протоколы, без JS-интерпретатора, без аудио-библиотек) — это осознанный выбор ради 4 МБ флеша без PSRAM.
- Запасной готовый вариант (чужая сборка «Bruce 1.17 Pocket Port», beta):
  `D:\bruce_c3\Bruce-ESP32-C3\BrucOled-beta.bin` (~1.9 МБ), прошивается так же по `0x0`;
  распиновка может отличаться (см. `images/wiring-diagram.jpg` в той же папке).
