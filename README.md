# Bruce C3 «Ellen Edition» — ESP32-C3 SuperMini + SSD1306 128×64

Первая версия (v1.0) кастомной сборки [Bruce Firmware](https://github.com/BruceDevices/firmware) под **ESP32-C3 SuperMini** с монохромным OLED **SSD1306 128×64**, тремя кнопками, IR-трактом, кастомным корпусом в стиле Flipper и собственной платой-носителем с рисунком Эллен на тыльной шелкографии.

> ⚠️ Только для собственных устройств и обучения. Wi-Fi-атаки (deauth, Evil Portal и т.п.) в ряде стран ограничены законом — применяйте только к своей технике и в тестовых лабораториях.

## Что внутри

| Папка | Что там |
|---|---|
| `firmware/` | Оверлей прошивки: изменённые и новые файлы поверх upstream Bruce `2b6ba4d` (1.17). См. `firmware/OVERLAY_README.md`. |
| `firmware/Bruce-ESP32-C3-SuperMini-OLED.bin` | Готовый образ (2 543 376 Б, сборка 11) — прошит и проверен на ESP32-C3 SuperMini. |
| `scripts/BadUSB/` | Пранк-скрипты для Bad BLE (`dir_c`, `matrix`, `cmd_spam`, `notepad_spam`, `rickroll`, `lock`, `logoff`, `reboot`, `shutdown`): латиница через `ALTSTRING`, не зависит от раскладки ПК. |
| `hardware/` | KiCad-проект платы-носителя «Ellen Edition», герберы, BOM, DRC, рендеры, скрипты генерации. |
| `case/` | Параметрический корпус Flipper 46×90×15 мм (Python → чертежи PDF/PNG). |
| `tools/make_ellen_boot.py`, `ellen_boot/` | Генератор встроенной GIF-заставки Эллен 128×64 (12 кадров). |
| `docs/` | Рендеры платы и корпуса. |

## Возможности прошивки

- **Экран:** SSD1306 128×64 по I2C (SDA = GPIO8, SCL = GPIO9), статусбар, заголовок 6×16, список 6×8, инверсия выбранной строки, футер.
- **Кнопки:** PREV/UP = GPIO1, NEXT/DOWN = GPIO0, SEL/OK = GPIO6 (все на GND, внутренние подтяжки). Esc = PREV+NEXT или удержание SEL ~600 мс. **GPIO19 не используется.**
- **Заставка Эллен:** встроенный моно GIF 128×64 (12 кадров, 110 мс/кадр, ~1.3 с), любая кнопка — пропуск. Config → Custom → Boot Anim: Ellen / Custom file (`/boot.gif` или `/boot.jpg` в LittleFS) / Off.
- **Главное меню:** WiFi, BLE, IR, Files, Others, Config.
- **Чистка меню (сборка 5):** в `Config → Display & UI` только `Screen Off` (убраны Brightness, Orientation, UI Color, UI Theme, Menu Layout — сетка на 128×64 нечитаема, всегда список); в `Pins Setup` только `I2C Finder` и `UART Pins`; из `Others` убран Megalodon; `BadUSB/BLE` скрыт в LITE (в сборке 7 возвращён вместе с Bad BLE); **Brucegotchi оставлен**. Из `lib_deps` убраны неиспользуемые PN532, MFRC522v2, ChameleonUltra, RF24, SmartRC-CC1101, TinyGPSPlus, FFT, Adafruit BusIO. Контроль батареи в прошивку не добавлялся (плата rev 1.0 без делителя).
- **Bad BLE (сборка 7):** в `BLE` появились `Bad BLE` (DuckyScript-скрипты из `/BadUSB/*.txt`), `BLE Keyboard` (интерактивная BLE-клавиатура) и `Disconnect` (когда ПК подключён). Работает как BLE HID-клавиатура: ПК (Windows/Android/iOS/macOS/Linux) нужно один раз спарить с устройством (в Windows: Параметры → Bluetooth → добавить устройство; имя — `BLE name` в `Config → System Config → Advanced`). Включено в LITE флагом `-DENABLE_BADBLE=1`. **USB BadUSB на ESP32-C3 невозможен** — у C3 нет USB OTG HID (только USB-Serial/JTAG), поэтому только Bad BLE по Bluetooth.
  - **Скрипты и раскладка:** `STRING` печатает по текущей раскладке ПК (в русской получается кириллица), `GUI SPACE` (Win+Space) переключает раскладку, но это тумблер. Чтобы латиница вводилась **независимо от раскладки**, в скриптах используется `ALTSTRING <текст>` — Alt-коды цифровой клавиатуры (работают и в RU, и в EN; NumLock включается сам по LED-отчёту хоста, ~0.3–0.4 с/символ). Есть также `ALTCHAR`/`ALTCODE` (одна буква/код). Пример: `GUI r` → `DELAY 900` → `ALTSTRING cmd` → `ENTER`.
  - **Загрузка скриптов** (Serial CLI, работает и в LITE): `storage write /BadUSB/name.txt <размер>` → построчно текст скрипта → строка `EOF`. Готовые примеры — в `scripts/BadUSB/`.
  - **Выбор ПК и пранк-скрипты (сборка 8):** при запуске `Bad BLE` прошивка ~5 с сканирует BLE, определяет платформу (Windows / Apple / Android / Samsung, тот же классификатор, что в BLE Spam `Scan & Target`) и показывает список: сначала **спаренные с Bruce компьютеры** (`Paired PC …` — адреса из NVS-бондов NimBLE), затем найденные рядом **Windows-ПК**; ниже `All devices >` (все устройства с меткой платформы), `Any PC` (ждать любой подключившийся ПК) и `Rescan`. Выбранный ПК показывается на экране ожидания (`Wait <имя>`); BLE-реклама широковещательная, поэтому реально подключиться может любой спаренный хост. Скрипты в `/BadUSB` заменены на пранки с говорящими именами: `dir_c.txt` (`cmd /k color 2 & dir /c`), `matrix.txt` (`color 0a & tree /f`), `cmd_spam.txt` (10 окон cmd), `notepad_spam.txt` (12 Блокнотов), `rickroll.txt`, `lock.txt`, `logoff.txt`, `reboot.txt`, `shutdown.txt`. Сам Windows-ПК по BLE обычно не рекламируется, поэтому свой компьютер виден в списке после первого спаривания (`Paired PC`).
- **Спаривание с чужим Windows 10/11 (сборка 9):** в рекламу BLE-клавиатуры (`BleKeyboard::begin()`) добавлен **Microsoft Swift Pair** (manufacturer data `0x0006`, `03 00 80` + имя устройства) вместе с HID UUID `0x1812` и appearance клавиатуры; имя (`BLE name`) перенесено в scan response. На Windows 10 (1703+) и 11 при запуске `Bad BLE` появляется системное уведомление «Новое устройство: `<имя>`» с кнопкой «Подключить» — без ручного поиска в Параметрах → Bluetooth. Экран ожидания теперь пишет статус по центру во всю ширину (раньше `Waiting Victim` обрезалось до `Waiting Vi`) и показывает подсказку `Pair: <BLE name>` — что подключать на ПК. На своём ПК (Windows 10 22H2) проверено: в рекламе видны `0x1812` и Swift Pair-данные `0x0006: 03 00 80 + имя`, спаривание и подписка проходят.
- **Сброс устаревших бондов (сборка 10):** в `Select PC` при наличии спаренных ПК есть пункт `Forget paired` — удаляет все бонды NimBLE (`deleteAllBonds()`) и пересканирует. Нужен, если на ПК устройство удалили, а Bruce помнит старые ключи: тогда повторное спаривание не проходит и клавиатура бесконечно ждёт подключения. После `Forget paired` удалить `jbl flip 3` на ПК (если ещё есть) и спарить заново. Бонды в NVS переживают перезагрузку, авто-переподключение Windows к спаренному Bruce проверено.
- **Стабильность: ребут после Sleep и чёрный экран (сборка 11):**
  - **Ребут после выхода из `Config → Power → Sleep`.** `sleepModeOff()` включал loop-WDT (`enableLoopWDT()`), а `loop()` в Bruce не возвращается (`mainMenu.begin()` — бесконечный цикл), поэтому через 5 с после пробуждения срабатывал `task_wdt: Task watchdog got triggered` → `Rebooting...`. WDT из `sleepModeOn()/sleepModeOff()` убран, после пробуждения сбрасываются таймеры диммера/экрана и CPU возвращается на штатную частоту. Проверено на плате: Sleep → пробуждение → +12 с без ребута.
  - **Чёрный экран SSD1306.** Раньше `panelSleep()`/`turnOffDisplay()` для OLED ничего не слали в панель (только ставили флаг), а `wakeUpScreen()` не перерисовывал кадр; при просадке питания/I2C-глитче контроллер SSD1306 терял регистры и оставался чёрным до перезагрузки. Теперь `panelSleep()` шлёт реальные `0xAE`/`0xAF`, а `checkDisplayHealth()` (вызывается из `check()`, только в main-задаче, т.к. `Bus_I2C` не потокобезопасен) раз в 10 с пересылает конфигурацию SSD1306 + полный кадр (0xAF, адресация, contrast, invert, `display(0,0,128,64)`), так что панель сама восстанавливается из любого сбоя. Диммер (120 с) теперь реально гасит экран (`0xAE`), первое нажатие будит и перерисовывает кадр, не проглатываясь как клик.
  - **Журнал причин сброса.** При каждой загрузке в Serial пишется `[RESET] boot=N reason=... (код) rom=... (код) prev_uptime=...s heap=...`, и та же строка дописывается в `/reset.log` в LittleFS (ротация после ~900 Б; смотреть `storage read /reset.log` или `cat /reset.log` по Serial CLI). Причины: `POWERON`, `BROWNOUT` (просадка питания — батарея/кабель/boost), `TASK_WDT`/`INT_WDT`, `PANIC`, `SW_RESTART`, `USB_UART` (сброс при открытии COM-порта) и т.д. Если после обновления ребуты продолжатся — по `/reset.log` сразу видно, аппаратная это просадка (`BROWNOUT`) или программный сбой.
- **WiFi (LITE-сборка, EU):** регион EU (каналы 1–13, TX ≤ 13 дБм), deauth/beacon/evil portal/netcut/sniffer/recover и др. Встроенный `deauthThermalGuard()`: при ≥65 °C — пауза 200 мс, при ≥78 °C — до 25×100 мс с выходом по Esc (подключён во все атаки/сканеры).
- **BLE:** Jammer, Spam (Scan & Target / Mass Spam, 7 типов + `Random / All`, ручной выбор профиля или авто по платформе), Sniffer. В `Android Device Alert` — выбор бренда: All Brands, Samsung, Google Pixel, Xiaomi, Redmi, POCO, Realme, OPPO, OnePlus, Vivo, iQOO, Nokia, Tecno/Infinix, Alcatel/TCL, ZTE/Nubia, Motorola, Nothing, Honor/Huawei, Sony, JBL, Bose, Anker/soundcore, LG, Generic Android (у каждого бренда свои Fast Pair model ID + Samsung EasySetup, Xiaomi Quick Connect, vivo/iQOO TWS и геймпады). В `Windows Swift Pair` — версии `Win 11 SwiftPair`, `Win 10 SwiftPair`, `Win 8.1 BLE list`, `Win 8 BLE list`, `Win 7`, `Vista`, `XP` + `Random / All`, пресеты и свои имена. Swift Pair-попапы работают в Windows 10 (1703+) и 11; в Windows 8/8.1 BLE есть, но без Swift Pair (устройство видно в списке Bluetooth); в XP/Vista/7 нативного BLE-стека нет — это только именованный BLE-beacon.
- **IR:** передатчик GPIO10 (через ключ Q1 на IR-светодиод), приёмник TSOP38238 на GPIO4; TV-B-Gone, Custom IR, Jammer.
- **Анонимность:** `anonAttacks` (по умолчанию вкл.) — случайные MAC/hostname/SSID в Wi-Fi атаках/Evil Portal, BLE Jammer/Spam/Sniffer. CLI: `settings anonAttacks 0|1`.
- **Автосон:** по умолчанию 120 с (0…600, шаг 10), диммер за 5 с; в Config → «Screen Off». Миграция старого `/bruce.conf` (`dimmerSet == 60` → 120 с). На SSD1306 по таймауту экран реально гаснет (`0xAE`), первое нажатие любой кнопки будит и перерисовывает экран (в сборке 11).
- **Файлы:** SD-слота на этой плате нет → LittleFS 256 КБ (Files работает с внутренней памятью; SD-шина опционально GPIO4/3/5/7, но не распаяна).
- **Прочее:** UART RX/TX = GPIO20/21 (свободные пины выведены на гнёзда), NRF24/CC1101/SD не паяются.

## Распиновка ESP32-C3 SuperMini

| Функция | GPIO |
|---|---|
| PREV / UP | 1 |
| NEXT / DOWN | 0 |
| SEL / OK | 6 |
| OLED SDA / SCL | 8 / 9 |
| IR TX / IR RX | 10 / 4 |
| UART RX / TX | 20 / 21 |
| Свободные / тест-пады | 2, 3, 5, 7, 20, 21 |
| Питание | 5V (от boost 5 В), 3V3, GND |
| **Не использовать** | **19** |

## Прошивка готового образа

Windows, PowerShell (порт COM11 заменить на свой):

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\esptool.exe" --chip esp32c3 --port COM11 --baud 115200 `
  write_flash -z --flash_mode dio --flash_freq 80m --flash_size 4MB `
  0x0 firmware\Bruce-ESP32-C3-SuperMini-OLED.bin
```

Или в Arduino IDE / Flash Download Tool: адрес `0x0`, режим DIO, 80 МГц, 4 МБ. После прошивки ESP перезагружается, через ~3 с появляется главное меню (перед ним — заставка Эллен).

SHA256 образа: `5C92325378A1659BAFF4D30EC6A5BD027C1B70811D9B1F0A2AD923360F441483`.

> ⚠️ Полный образ по адресу `0x0` стирает NVS, где хранятся ключи спаривания BLE. После перепрошивки, если ПК помнит старое устройство, отвяжите его в Windows (Параметры → Bluetooth → удалить устройство) и спарьте заново.

## Сборка прошивки из исходников

Нужны: git, Python 3, PlatformIO (`pio`), подтянутые сабмодули upstream.

```bash
git clone --recursive https://github.com/BruceDevices/firmware.git bruce-fw
cd bruce-fw
git checkout 2b6ba4d
# скопировать содержимое firmware/ из этого репозитория поверх (кроме OVERLAY_README.md и .bin)
cp -r ../bruce-c3-supermini-oled/firmware/* .
pio run -e ESP32-C3-SuperMini-OLED
# результат: .pio/build/ESP32-C3-SuperMini-OLED/firmware.bin (он же Bruce-ESP32-C3-SuperMini-OLED.bin)
```

На Windows удобнее `xcopy /E /Y firmware\* bruce-fw\` (предварительно удалив из `firmware\` файлы `OVERLAY_README.md` и `.bin`, чтобы не мусорить). Подробности по оверлею — в `firmware/OVERLAY_README.md`.

## Аппаратная часть

### Плата-носитель «Ellen Edition» (`hardware/`)

- 41 × 85 мм, 2 слоя, 1.6 мм, R2.5; лицо — гнёзда OLED / ESP32-C3 SuperMini / TP4056 и 3 кнопки, тыл — boost MT3608 (5 В из 3.0–4.2 В LiPo), ключ IR-светодиода, TSOP38238, выключатель MSK12C02, тест-пады.
- На тыльной шелкографии под аккумулятором — пиксельная Эллен 128×64 (кадр 0 заставки, 32 × 16 мм, зеркально по X, читается с тыла).
- KiCad 10: `hardware/BruceC3_Ellen.kicad_pcb` (+ `.kicad_pro`), герберы в `hardware/gerbers/`, BOM `hardware/bom.csv` и человекочитаемый `hardware/BOM.md` (23 позиции + список закупки), отчёт DRC `hardware/drc_report.json` (0 ошибок, 0 неподключённых, 20 косметических предупреждений по шелкографии).
- Подробная сборка, питание и распиновка — `hardware/README.md`.

### Релиз v1.0.0

В [Releases](https://github.com/inalivaiko550-eng/bruce-c3-supermini-oled/releases/tag/v1.0.0) лежат:
- `Bruce-ESP32-C3-SuperMini-OLED.bin` — прошивка (сборка 11: Bad BLE, выбор ПК, пранк-скрипты, Swift Pair, `Forget paired`, фикс ребута после Sleep, восстановление SSD1306 и журнал сбросов `/reset.log`);
- `BruceC3_Ellen.kicad_pcb` и `BruceC3_Ellen.kicad_pro` — проект платы KiCad 10;
- `BruceC3_Ellen_v1.0_gerbers.zip` — герберы + drill для заказа платы;
- `BOM.md` / `BOM.csv` — перечень компонентов;
- `BruceC3_Ellen_v1.0_hardware.zip` — всё железо, корпус, заставка и скрипты одним архивом.

### Корпус (`case/`)

- Flipper-корпус 46 × 90 × 15 мм: стенки 2.5 / 1.5 / 1.5 мм, полость 41 × 85 × 12 мм, внутренние углы R3.5; аккумулятор LiPo 40 × 20 × 6 мм (~500 мА·ч) спереди, TP4056 Type-C с защитой 17 × 26 мм.
- Чертёж: `case/Bruce_C3_case_sheet2.png` / `.pdf`, генерация: `python case/make_case.py`.
- **Пока не вырезаны:** окно под IR-светодиод D1 в задней крышке (~Ø3.2 мм, X ≈ 4.0, Y ≈ 7.7 в координатах корпуса), окно под TSOP38238 в верхней стенке (~Ø5 мм, X ≈ 25.0), доступ к ползунку SW4 на тыле (под модулем TP4056).

## Ограничения и нюансы

- **Атаки и зарядку одновременно не включать** — boost и TP4056 греются, батарея разряжается быстрее.
- BLE-реклама широковещательная: `Scan & Target` выбирает цель/профиль, но пакет слышат все устройства платформы в радиусе действия.
- BLE-спам Windows: Swift Pair-попап возможен только в Windows 10 (1703+) и 11; Windows 8/8.1 показывают устройство в списке Bluetooth (без попапа); в Windows XP/Vista/7 нет нативного BLE-стека — режимы `Win 7 / Vista / XP` шлют только именованный BLE-beacon (поймать его можно лишь внешним BLE-адаптером/телефоном).
- Evil Portal Auto работает только в 2.4 ГГц; открытый клон сети не автоподключается; WPA3/PMF игнорируют deauth; словарь топ-1000 проверяется ~7 паролей/с (~145 с).
- Wi-Fi регион жёстко EU (1–13 каналы, 13 дБм) через linker-wrap `__wrap_esp_wifi_set_mode`/`__wrap_esp_wifi_start`.
- На ESP32-C3 нет SD-слота в этой сборке — доступен LittleFS 256 КБ; `/boot.gif` с SD не проверялся (нет слота).
- GPIO19 занят USB и в этой плате не используется.
- Bad BLE работает только по Bluetooth (BLE HID) и требует спаривания с ПК; USB BadUSB на ESP32-C3 невозможен. Скрипты лежат в `/BadUSB` (если папки нет — ищутся в корне LittleFS). На чужом ПК: запустить `Bad BLE`, выбрать `Any PC` → `LittleFS` → скрипт; в Windows 10 (1703+)/11 всплывает Swift Pair-уведомление с именем устройства — нажать «Подключить» (если уведомлений нет: Параметры → Bluetooth → добавить устройство → выбрать имя `BLE name`). После подключения на Bruce нажать `SEL`. Если на ПК устройство удалили, а Bruce помнит старое спаривание (висит `Waiting Victim`, ПК не подключается) — в `Select PC` выбрать `Forget paired`, удалить `jbl flip 3` на ПК и спарить заново.
- Windows-ПК по BLE не рекламирует себя, поэтому в списке `Bad BLE → Select PC` он появляется как `Paired PC …` после первого спаривания с Bruce; найденные рядом Windows-устройства (Swift Pair / Microsoft manufacturer data) показываются автоматически. BLE-реклама широковещательная — выбор ПК влияет на подпись ожидания, а не на адресата пакетов.
- Прошивка полного образа по `0x0` стирает NVS и ключи спаривания BLE — после перепрошивки устройство нужно спарить заново (предварительно удалив старую привязку в ПК).
- Рисунок Эллен — фанатская дань уважения; исходный GIF сгенерирован `tools/make_ellen_boot.py` и встроен в прошивку (`src/core/ellen_boot_gif.h`).

## Лицензия и благодарности

- Прошивка — производная от [Bruce Firmware](https://github.com/BruceDevices/firmware) (BruceDevices), лицензия **AGPLv3**; см. `LICENSE` и `THIRD_PARTY.md`.
- Используются библиотеки upstream (TFT_eSPI, AnimatedGIF, IRremoteESP8266, SmartRC-CC1101, ESP32-Chameleon и др.) — их лицензии сохраняются.
- Плата, корпус, заставка и оверлей — оригинальная работа для этого репозитория, также под AGPLv3.
