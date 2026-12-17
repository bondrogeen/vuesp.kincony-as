# KinCony AS — ESP32-S3 voice assistant, I2S, RGB, IR и SD

**Коротко:** `vuesp.kincony-as` — прошивка Vuesp **6.10.0** (шаблон **6.10.0**) для платы **KinCony AS** на **ESP32-S3-WROOM-1U N16R8**. Плата содержит I2S-микрофон INMP441, I2S-усилитель MAX98357A, microSD (слот внутри корпуса, на плате), WS2812B, ИК-приёмник HS0038 и место под 433-МГц приёмник. Web UI — **6.10.0** на Vue 3 и `vuesp-components@6.6.0`.

## Что это за устройство

KinCony AS — компактная плата для голосового ассистента и локальной автоматизации:

- **ESP32-S3-WROOM-1U N16R8**: 16 МБ flash и 8 МБ octal PSRAM, Wi-Fi 2.4 ГГц и Bluetooth;
- **INMP441** — цифровой I2S-микрофон;
- **MAX98357A** — I2S-усилитель с выходом до 3.2 Вт;
- **microSD** на SPI; слот находится **внутри корпуса (на плате, слот внутренний, не внешний)** — по официальному описанию KinCony AS «SD Card: inside of BOX»; снаружи картридера нет, для установки карты нужно открыть корпус;
- **WS2812B**: один вертикальный светодиод и три нижних;
- **HS0038** — ИК-приёмник;
- **433 МГц** — приёмник reserved (GPIO18), в прошивке не декодируется;
- 13 свободных GPIO;
- питание 5 В через **USB-Mini**, USB Serial/JTAG (GPIO19/20), корпус **118×70×70 мм**.

На плате **нет** экрана, реле, RTC, RS485 и Ethernet.

> **Важно про voice assistant.** Аппаратно KinCony AS совместим с готовыми стеками голосового ассистента, но сама логика **STT/TTS**, wake word и обмен с Home Assistant в прошивку Vuesp не входит. Это отдельный программный слой: Home Assistant (faster-whisper + piper) или ESPHome (micro_wake_word + voice_assistant) с YAML-конфигурацией с форума KinCony. В Vuesp-прошивке доступны `micLevel()` 0..100, тон `beep(freq, ms)`, запись WAV с микрофона и воспроизведение WAV/MP3-файлов (аудио-интерфейс на главной странице `/`, API `/api/audio*`).

## Характеристики

| Параметр | Значение |
| --- | --- |
| Микроконтроллер | ESP32-S3-WROOM-1U N16R8, Xtensa LX7, 240 МГц |
| Flash / PSRAM | 16 МБ / 8 МБ octal PSRAM |
| Микрофон | INMP441, I2S: WS 3, SCK 2, SD 4 |
| Усилитель | MAX98357A до 3.2 Вт, I2S: LRC 6, BCLK 7, DIN 8, SD_MODE 5 |
| SD | microSD, слот внутри корпуса (на плате), SPI: CS 13, SCK 11, MOSI 12, MISO 10 |
| RGB | WS2812B: вертикальный GPIO16, три нижних GPIO15 |
| IR | HS0038 на GPIO1, декодер NEC |
| 433 МГц | приёмник reserved GPIO18, не декодируется |
| Свободные GPIO | 13: 44, 41, 39, 17, 21, 48, 43, 42, 40, 38, 9, 47, 14 |
| USB | USB-Mini (5 В), USB Serial/JTAG GPIO19/20 |
| Сеть | Wi-Fi 2.4 ГГц, Bluetooth |
| Размеры корпуса | 118×70×70 мм |
| Среда | PlatformIO + Arduino, `espressif32@7.0.1`, env `esp32-s3` |
| Версии | firmware 6.10.0, web 6.10.0, `vuesp-components@6.6.0` |
| Особенности платы | нет экрана, реле, RTC, RS485, Ethernet |

## Распиновка

### Аудио, SD, свет и IR

| Интерфейс | Сигнал | GPIO | Примечание |
| --- | --- | --- | --- |
| INMP441 | WS / SCK / SD | 3 / 2 / 4 | I2S0 RX, 16 кГц |
| MAX98357A | LRC / BCLK / DIN / SD_MODE | 6 / 7 / 8 / 5 | I2S1 TX, 16 кГц/16 бит, `ONLY_LEFT`; GPIO5/SD_MODE не дёргается, как в официальном примере KinCony |
| microSD | CS / SCK / MOSI / MISO | 13 / 11 / 12 / 10 | SPI, `storage.sd`, CS 13 (официальные примеры KinCony AS `AS-SD`, `AS-mp3`); слот внутри корпуса на плате |
| WS2812B | вертикальный | 16 | 1 светодиод |
| WS2812B | три нижних | 15 | 3 светодиода |
| IR HS0038 | DATA | 1 | прерывание по изменению |
| 433 МГц | DATA | 18 | reserved, не используется |

### Занятые и служебные выводы

| GPIO | Назначение |
| --- | --- |
| 1 | IR HS0038 |
| 2, 3, 4 | INMP441 |
| 5, 6, 7, 8 | MAX98357A |
| 10, 11, 12, 13 | microSD SPI |
| 15, 16 | WS2812B |
| 18 | 433-МГц приёмник, reserved |
| 19, 20 | USB Serial/JTAG |
| 33–37 | octal PSRAM; линии flash/PSRAM модуля не использовать |

### Свободные GPIO

| GPIO | В GPIO-интерфейсе | Примечание |
| ---: | --- | --- |
| 44 | да | |
| 41 | да | |
| 39 | да | |
| 17 | да | |
| 21 | да | |
| 48 | да | |
| 43 | да | |
| 42 | да | |
| 40 | да | |
| 38 | да | |
| 9 | да | поддерживает ADC (ADC1) |
| 47 | да | |
| 14 | да | |

Все 13 выводов перечислены в `ports[]` (`src/gpio/gpio.cpp`) и показаны на странице **`/device/gpio/`**. По умолчанию порт работает как вход (`PORT_INPUT`); доступны вход, вход с подтяжкой, выход, открытый сток, ШИМ и OneWire. Кнопки на dashboard для этих портов начинают управлять выходом только после переключения пина в режим `Выход`/`ШИМ` на `/device/gpio/` (либо пин можно использовать как вход-кнопку). Режим ADC включён только у GPIO9: остальные свободные выводы не входят в ADC1, а ADC2 делит ресурсы с Wi-Fi. На ESP32-S3 нет встроенного DAC.

## Что реализовано в Vuesp 6.10.0

### Окружение прошивки

- PlatformIO env **`esp32-s3`**: `platform = espressif32@7.0.1`, `board = esp32-s3-devkitc-1`, `framework = arduino`.
- N16R8: `board_build.flash_size = 16MB`, `board_build.psram_type = opi`, `board_build.arduino.memory_type = qio_opi`, `-D BOARD_HAS_PSRAM`, `board_build.partitions = default_16MB.csv`.
- USB CDC: `-D ARDUINO_USB_MODE=1 -D ARDUINO_USB_CDC_ON_BOOT=1`, `upload_speed = 921600`, `monitor_speed = 115200`.
- Зависимости: `ESP32Async/AsyncTCP@3.5.0`, `ESP32Async/ESPAsyncWebServer@3.12.1`, `paulstoffregen/OneWire@2.3.8`.
- Версия и имя устройства генерируются из `vuesp.config.yaml` в `platformio.generated.ini`.

### Хранилище и SD

- LittleFS/`/www` и файловый менеджер `/device/storage/` входят в штатный Vuesp.
- microSD подключена через модуль `storage`: `storage.sd.enabled: true`, `bus: spi`, `cs: 13`, `frequency: 4000`; распиновка из официальных примеров KinCony AS (`AS-SD`, `AS-mp3`) — CS13/SCK11/MOSI12/MISO10, SPI инициализируется явно через `SPI.begin(11, 10, 12, 13)`.
- Слот microSD **внутренний, внутри корпуса на плате** (по официальному описанию KinCony AS «SD Card: inside of BOX»); внешнего картридера нет, для установки карты нужно открыть корпус. Без карты `/api/sd/info` показывает `ready:false`, а `/device/storage/` работает с LittleFS.
- HTTP API карты: `/api/sd/info`, `/api/sd/list`, `/api/sd/mkdir`, `/api/sd/rename`, `/api/sd/format`, `/api/sd`; копирование между LittleFS и SD — `/api/copy`.
- Форматирование SD на ESP32 в штатном модуле недоступно: `sdFormatSupported()` возвращает `false`, `/api/sd/format` отвечает `state: false`, действие скрыто в UI.

### GPIO

- 13 портов: `9, 14, 17, 21, 38, 39, 40, 41, 42, 43, 44, 47, 48`.
- По умолчанию все 13 свободных GPIO работают как входы (`PORT_INPUT`), поэтому кнопки на dashboard начинают управлять выходом только после переключения пина в режим `Выход`/`ШИМ` на `/device/gpio/` (или пин используется как вход-кнопка).
- На dashboard — плитки-кнопки всех 13 портов; настройки портов хранятся в `ConfigStore`.
- Поддержаны стандартные события кнопок ScriptRunner (`btn`, `btn_c`, `btn_l`, `btn_r`) для портов с включённым режимом «Кнопка».

### Аудио (INMP441 + MAX98357A)

- **Микрофон**: I2S0 RX, 16 кГц, 32 бита, только левый канал; DMA I2S0 RX `8 × 512` фреймов (~256 мс при 16 кГц). I2S0 и `micLevel` принадлежат задаче FreeRTOS `audio_in` (core 1, приоритет 21, стек 4096): она постоянно читает I2S0 блокирующим `i2s_read` (таймаут 100 мс), конвертирует отсчёты в `micPcm16` и обновляет RMS-уровень. `micLevel()` возвращает 0..100 (грубая оценка без калибровки).
- **Запись через ring buffer**: при активной записи `audio_in` пишет PCM в отдельный `recordRing` (предпочтительно 256 КБ PSRAM, при нехватке — fallback меньше; доступ сериализуется через portMUX), а задача `audio_rec` (core 1, приоритет 5, стек 4096) владеет файлом и WAV-заголовком, читает с кольца блоками до 4 КБ, пишет на носитель, при необходимости финализирует WAV-заголовок (только на SD) и отправляет событие `record_done`. При переполнении кольца растёт счётчик `recordOverflows` (сбрасывается при старте записи), при этом поток чтения I2S0 не блокируется. `loopAudio()` больше не читает I2S0 и не пишет файл записи.
- **Динамик**: MAX98357A настроен как в официальном примере KinCony — I2S1 TX, 16 кГц, 16 бит, `I2S_CHANNEL_FMT_ONLY_LEFT`, моно-буфер; GPIO5/SD_MODE не дёргается. DMA I2S1 — `8 × 512` фреймов; выводом и `beep` эксклюзивно владеет задача FreeRTOS `audio_out` (core 0, приоритет 20, стек 32 КБ). `beep(freq, ms)` ставит тон в очередь задачи и возвращает `1` без блокировки цикла.
- `beep` ограничивает частоту диапазоном **100..10000 Гц**, длительность — **20..5000 мс**; в `beep(freq)` длительность по умолчанию 150 мс.
- Воспроизведение идёт через PCM ring buffer в PSRAM (предпочтительно **256 КБ**; при нехватке — fallback 128 КБ PSRAM, 64 КБ internal или минимальный статический буфер 4 КБ). WAV читается крупными блоками, MP3 декодируется потоково (`minimp3`, CC0, `src/audio/minimp3/`, `Mp3Source`). Запись в I2S1 выполняется блокирующим `i2s_write` с timeout 100 мс; частичная запись и `ESP_ERR_TIMEOUT` считаются backpressure и повторяются, а не останавливают воспроизведение.
- Запись и воспроизведение работают на отдельных I2S-портах (`I2S0` RX и `I2S1` TX) и могут идти одновременно; подробности, лимиты и API — в разделе «Аудио: запись и воспроизведение». Потоковое аудио по сети не реализовано; усиление микрофона и громкость колонки регулируются программно и настраиваются на главной странице `/` (слайдеры в карточках «Воспроизведение» и «Запись») и карточками dashboard `device.volume` / `device.micGain`.

### RGB (WS2812B)

- Две ленты на RMT-каналах 0 и 1: нижняя — 3 светодиода (GPIO15), верхняя — 1 светодиод (GPIO16). Порядок байтов GRB, тайминги 40 МГц.
- Функции ScriptRunner: `rgb(strip, color)` / `rgb(strip, r, g, b)`; пустая строка `''` в качестве цвета выключает ленту (например, `rgb(-1, '')` — все, `rgb(0, '')` — нижняя).
- Селектор ленты: `0` — нижняя, `1` — верхняя, `-1` / `3` / `255` — все.
- Цвет строкой: `#RRGGBB`, `RRGGBB`, `off` или пустая строка (выключено). Некорректная строка трактуется как выключение.
- На dashboard две палитры: `rgb.bottom` и `rgb.top`; текущие цвета лежат в `Device.rgbBottom` / `Device.rgbTop` (`"#RRGGBB"` или `""`). Свет по умолчанию выключен; после загрузки применяются сохранённые цвета.
- Изменение цветов из dashboard идёт командой `CMD_SET` на `KEY_DEVICE` и сохраняется в `ConfigStore`.

### IR (HS0038, NEC)

- GPIO1, прерывание `CHANGE`, кольцевой буфер 128 фронтов; кадр разбирается после паузы 15 мс.
- Декодер NEC: лидер 9 мс / 4.5 мс, бит 562 мкс + пауза 562/1687 мкс, проверка инверсии адреса и команды. Поддерживается только приём **NEC**, без передачи и других протоколов.
- Результат: `Device.irCode` (последний raw 32-bit), `Device.irCount` (число принятых кадров); функция `irCode()` и событие `ir(code)`.
- Сырой код в событии передаётся как **signed int32** (битовый шаблон 32 бита без изменений). Если старший бит установлен, `log(code)` покажет отрицательное число; беззнаковое значение получается маской `code & 0xffffffff`. Карточка IR на dashboard показывает код в hex (`0x...`) или `—`, пока кадров не было.

### Протокол устройства и проверка

Структура `Device` (`src/const/protocol.h`, пакет с `#pragma pack`):

| Поле | Тип | Назначение |
| --- | --- | --- |
| `key` | `uint8_t` | ключ `KEY_DEVICE` |
| `command` | `uint8_t` | `CMD_SET` — применить `rgbBottom`/`rgbTop` и сохранить; `CMD_CHANGE` — изменить `volume`/`micGain` на лету (сохраняются через audio `ConfigStore`); `CMD_WRITE` — тестовый `beep(1000, 150)`; `CMD_SAVE` — сохранить |
| `analog`, `now`, `list`, `message` | штатные поля Vuesp | |
| `micLevel` | `uint8_t` | уровень микрофона 0..100 (`DATA_R`) |
| `irCode` | `uint32_t` | последний NEC-код (`DATA_R`) |
| `irCount` | `uint32_t` | число принятых ИК-кадров (`DATA_R`) |
| `rgbBottom` | `char[8]` | цвет нижней ленты (`DATA_R`) |
| `rgbTop` | `char[8]` | цвет верхней ленты (`DATA_R`) |
| `beepCount` | `uint32_t` | счётчик воспроизведённых beep (`DATA_R`) |
| `volume` | `uint8_t` | 0..100 громкость колонки (`DATA_R`) |
| `micGain` | `uint8_t` | 1..32 усиление микрофона (`DATA_R`) |

`DataSchema.h` экспортирует в скрипты read-only поля `device.micLevel`, `device.irCode`, `device.irCount`, `device.rgbBottom`, `device.rgbTop`, `device.beepCount`, `device.volume`, `device.micGain`. Телеметрия отправляется по WebSocket раз в секунду; `loopDevice()` обновляет `micLevel`, IR-поля и настройки звука (`volume`, `micGain`) и не позволяет устаревшему UI откатить их назад.

### Dashboard и скрипты по умолчанию

`vue/json/dashboard.json` содержит плитки:

- `device.mic` — уровень микрофона `%`;
- `device.volume` — dimmer громкости колонки `0..100%` (шаг 5, `getTo` `%`, команда `CMD.CHANGE`): меняет звук на лету, сохраняется через audio `ConfigStore` и синхронизируется с веб-страницей аудио (`GET /api/audio`);
- `device.micGain` — dimmer усиления микрофона `1..32×` (шаг 1, `getTo` `×`, команда `CMD.CHANGE`): меняет звук на лету, сохраняется через audio `ConfigStore` и синхронизируется с веб-страницей аудио (`GET /api/audio`);
- `device.beep` — кнопка тестового сигнала;
- `device.ir` — последний ИК-код в hex;
- `rgb.bottom` и `rgb.top` — палитры лент;
- `ports.9`, `ports.14`, `ports.17`, `ports.21`, `ports.38`, `ports.39`, `ports.40`, `ports.41`, `ports.42`, `ports.43`, `ports.44`, `ports.47`, `ports.48` — кнопки GPIO.

Примеры в `scripts/defaults/*.js`:

| Скрипт | Что делает |
| --- | --- |
| `boot` | пишет `boot` в лог при старте |
| `audio_demo` | `beep(1000, 150)`, пауза 500 мс, лог `micLevel()` |
| `rgb_demo` | нижняя лента зелёная, верхняя синяя на 1 с, затем `rgb(-1, '')` |
| `ir_log` | логирует событие `ir(code)` |
| `gpio_demo` | мигает GPIO9 три раза через `$p9` |
| `gpio_events` | примеры обработчиков `btn_c` / `btn_l` / `btn_r` на GPIO9 и GPIO14 |
| `hardware_test` | проверка железа: beep, RGB-ленты, `micLevel()` и `rgb(-1, '')` |

Пакет скриптов собирается `npm run default-scripts` в `src/generated/defaultScripts.h`; прошивка записывает его только если на устройстве ещё нет `/www/scripts.bc` и резервной копии, поэтому обновление прошивки не затирает пользовательские скрипты.

## Аудио: запись и воспроизведение

### Настройки звука

- **Усиление микрофона** `micGain`: **1..32**, по умолчанию **16** (≈ +24 дБ). Применяется при преобразовании I2S-отсчётов INMP441 в PCM 16 бит с насыщением, поэтому влияет на записываемый WAV и на `micLevel()`.
- **Громкость колонки** `volume`: **0..100%**, по умолчанию **100%**. Программно масштабирует сэмплы при воспроизведении WAV/MP3 и в `beep`; новые значения применяются на лету со следующего чанка (без остановки воспроизведения или записи).
- Настройки меняются слайдерами на главной странице `/` (громкость — в карточке «Воспроизведение», усиление микрофона — в карточке «Запись»), карточками dashboard `device.volume` / `device.micGain` (`CMD_CHANGE`) или через `POST /api/audio/settings`, сохраняются в `ConfigStore` (ключ `"audio"`, версия 1), восстанавливаются после перезагрузки и синхронизируются с `GET /api/audio`.

### Запись

- Источник — INMP441 на `I2S0` RX (WS 3, SCK 2, SD 4), только левый канал; частота дискретизации фиксирована **16 кГц**. DMA I2S0 RX — `8 × 512` фреймов (~256 мс при 16 кГц).
- Задачи записи: `audio_in` (core 1, приоритет 21, стек 4096) постоянно читает I2S0 блокирующим `i2s_read` (таймаут 100 мс), конвертирует PCM, обновляет `micLevel` и при активной записи пишет в отдельный `recordRing` (256 КБ PSRAM, при нехватке — fallback меньше; доступ через portMUX). `audio_rec` (core 1, приоритет 5, стек 4096) владеет файлом и заголовком, читает с кольца блоками до **4 КБ**, пишет на носитель, при необходимости финализирует WAV-заголовок (только на SD) и отправляет `record_done`. При переполнении кольца увеличивается счётчик `recordOverflows` (сбрасывается при старте записи), I2S-поток не блокируется. `loopAudio()` больше не читает I2S0 и не пишет файл записи.
- Формат файла: **WAV PCM 16-bit mono 16 kHz** (44-байтовый RIFF/WAVE-заголовок, данные дописываются по мере записи).
- **Заголовок на LittleFS**: файл сразу открывается со streaming WAV-заголовком — RIFF size и data size равны `0xFFFFFFFF`; в конце файл не перезаписывается, чтобы избежать copy-on-write перезаписи всего файла в LittleFS, поэтому финализация быстрая. Наш плеер (`parseWavFile`) обрезает `dataSize` по фактическому размеру файла, поэтому длительность и воспроизведение корректны; внешние плееры читают WAV до EOF (совместимо с GStreamer/VLC/ffmpeg).
- **Заголовок на SD (FAT)**: размеры записываются точно на старте и патчатся в конце по смещениям 4 (RIFF size) и 40 (data size), потому что FAT обновляет заголовок на месте быстро.
- **Кэш свободного места**: в `loopAudio()` значения `fsFree`/`sdFree` не обновляются во время активной записи, чтобы не обращаться к ФС параллельно с writer-задачей; после остановки записи кэш обновляется сразу. Поэтому в `/api/audio` поля `fsFree`/`sdFree` могут быть слегка устаревшими только во время записи.
- Длительность: **1..600 с**, по умолчанию **60 с**. Значения вне диапазона ограничиваются; `seconds <= 0` даёт 60 с.
- Поток данных — 32 байта/мс (32000 байт/с): 60 с ≈ **1,92 МБ**, 600 с ≈ **19,2 МБ**. Следите за свободным местом LittleFS — при переполнении запись завершается с ошибкой (`record_done(0)`).
- Хранилище: **LittleFS** (`/audio/name.wav`) или **SD** (`sd:/audio/name.wav`). Имя файла санитизируется: допустимы `A-Z a-z 0-9 . _ -`, не более 63 символов, расширение `.wav` добавляется автоматически; без имени сервер создаёт `rec-NNNN.wav` (следующий свободный номер на выбранном хранилище). В скрипте `record()` без имени использует LittleFS.

### Воспроизведение

- MAX98357A на `I2S1` TX (LRC 6, BCLK 7, DIN 8). Владелец I2S1 — задача FreeRTOS `audio_out` (core 0, приоритет 20). Вывод идёт через PCM ring buffer (предпочтительно 256 КБ в PSRAM, при нехватке — fallback 128 КБ PSRAM / 64 КБ internal / 4 КБ статический) и DMA I2S1 `8 × 512` фреймов.
- **WAV PCM** (`audioFormat = 1`): моно/стерео, **8 или 16 бит**, частота **8..96 кГц**. Стерео сводится в моно; ресемплинга нет — частота I2S1 переключается под файл через `i2s_set_sample_rates`, после остановки возвращается 16 кГц.
- **MP3**: MPEG-1/2/2.5 Layer III, частота **8..48 кГц**, mono/stereo (стерео усредняется в моно); поддержаны CBR и VBR, ведущий тег ID3v2 пропускается. Декодер — `minimp3` (CC0, `src/audio/minimp3/`) через потоковый `Mp3Source` со статическими буферами; для VBR длительность и прогресс оценочные (по битрейту первого кадра и размеру данных). Формат выбирается по расширению файла (`.wav` или `.mp3`).
- Запись в I2S1 — блокирующий `i2s_write` с timeout 100 мс; частичная запись и `ESP_ERR_TIMEOUT` обрабатываются как backpressure (повтор), а не как остановка. Ошибка драйвера или команда остановки/смены файла прерывает воспроизведение.
- Поддерживаются воспроизведение с повтором (`loop`) и остановка (`stop`); позиция, длительность и счётчик `underruns` (сбрасывается при старте нового воспроизведения) доступны в статусе API.
- Громкость `volume` (0..100%) применяется программно к сэмплам WAV/MP3 и тона `beep`; изменение действует со следующего чанка.
- **Неподдерживаемые форматы**: Opus, AAC, OGG, FLAC и сетевое потоковое вещание/интернет-радио не поддерживаются. Загрузка файла не транскодирует его; неподдерживаемый WAV/MP3 не воспроизведётся — открытие и разбор файла асинхронные, ошибка сообщается событием `play_done(0)`.
- **Ресурсы**: стек задачи `audio_out` — 32 КБ (scratch `minimp3` ~17 КБ), MP3-состояние и буферы статические (входной буфер 16 КБ), общая загрузка статической RAM — около 36%.
- **Тестовые файлы**: в образ LittleFS включены `data/audio/test-music.wav` → `/audio/test-music.wav` (WAV PCM 16-bit mono 16 кГц, ~11,5 с, «Ode to Joy», пик ~0.35 full scale) и `data/audio/test-music.mp3` → `/audio/test-music.mp3` (44,1 кГц mono, 96 kbps CBR, ~11,5 с, с тегом ID3v2). Их можно запустить с главной страницы `/` для проверки громкости.

### Главная страница `/` (аудио)

Аудио-интерфейс перенесён на главную страницу **`/`** (компонент `vue/src/components/service/ServiceAudio.vue`, рендерится в `vue/src/pages/index.vue`). Отдельного пункта меню **Audio** и маршрута `/device/audio/` больше нет; ключи локали `menu.audio` и `audio.*` остаются (заголовок главной страницы использует `menu.audio`). Интерфейс собран в виде сетки из трёх карточек: слева «Воспроизведение» и «Запись», справа «Файлы»:

- **Карточка «Воспроизведение»**: плитка динамика, имя воспроизводимого файла, позиция/длительность и прогресс, кнопка **Stop** и слайдер громкости колонки `0..100%` (по умолчанию `100%`). Слайдер доступен во время записи и воспроизведения; изменения применяются на лету и сохраняются в `ConfigStore`.
- **Карточка «Запись»**: кнопка **Начать запись** / **Остановить запись**, индикатор с именем файла, таймер `mm:ss / mm:ss` и прогрессом, уровень микрофона 0..100% с прогресс-баром, необязательное имя файла и длительность 1..600 с (недоступны во время записи), слайдер усиления микрофона `×1..×32` (по умолчанию `×16`, около +24 дБ), бейдж «Запись на Flash/SD». Если SD не найдена — предупреждение.
- **Карточка «Файлы»**: счётчик файлов, сегменты хранилища Flash/SD (SD недоступна при `sdReady: false`, смена хранилища заблокирована во время записи), кнопка обновления списка и кнопка **Загрузить** с раскрывающейся панелью загрузки `.wav` и `.mp3` (multipart, опциональное имя, `accept=".wav,.mp3,audio/wav,audio/mpeg"`).
- **Список файлов**: список естественной высоты с плитками формата WAV/MP3, размером, кнопками Play/Stop, иконочным переключателем повтора, скачиванием и удалением с подтверждением. Для проверки громкости в списке Flash есть `/audio/test-music.wav` и `/audio/test-music.mp3`.
- **Футер**: свободное место LittleFS и SD, признак активной записи.
- Статус опрашивается `GET /api/audio` раз в секунду; список файлов обновляется при смене хранилища, после записи/загрузки/удаления и по кнопке обновления.

### HTTP API `/api/audio*`

Параметры передаются в строке запроса; ответы — JSON с полем `state` (`true`/`false`), если не указано иное. Если SD не готова, эндпоинты возвращают `{"state":false,"ready":false}`.

| Метод и путь | Параметры | Ответ / назначение |
| --- | --- | --- |
| `GET /api/audio` | — | Статус: `state`, `recording`, `playing`, `recordFile`, `playFile`, `recordElapsedMs`, `recordMaxMs`, `playPositionMs`, `playDurationMs`, `playLoop`, `underruns` (счётчик underrun с последнего старта воспроизведения), `recordOverflows` (счётчик переполнений кольца записи с последнего старта записи), `micLevel`, `micGain`, `volume`, `fsFree`, `sdReady`, `sdFree` |
| `POST /api/audio/settings` | `micGain` (1..32, опц.) и/или `volume` (0..100, опц.) | Меняет настройки звука; отсутствующий параметр сохраняет текущее значение. Успех — `200` `{"state":true,"micGain":N,"volume":N}`; отсутствие обоих параметров или невалидное значение — `400` `{"state":false}` |
| `GET /api/audio/files` | `storage=fs|sd` | `{"state":true,"storage":"fs|sd","files":[{"name":"...","file":"/audio/...","size":123}]}`; при отсутствии SD — `{"state":false,"ready":false}` |
| `POST /api/audio/record` | `action=start|stop`, `storage=fs|sd`, `name` (опц.), `seconds` (1..600, опц.) | Start запускает запись, Stop завершает и финализирует файл (на SD патчит размеры в WAV-заголовке; на LittleFS streaming-заголовок не перезаписывается); `{"state":true|false}`. Неверное имя или параметры — `400` |
| `POST /api/audio/play` | `storage=fs|sd`, `file=/audio/name.wav` или `/audio/name.mp3` (или имя), `loop=0|1` (опц.) | Ставит воспроизведение WAV/MP3 в очередь задачи `audio_out`; повторный вызов останавливает текущий файл и запускает новый. Файл открывается и разбирается асинхронно; ошибки — через `play_done(0)` |
| `POST /api/audio/stop` | — | Останавливает воспроизведение (`{"state":true}`); запись не останавливает |
| `GET /api/audio/file` | `storage=fs|sd`, `file=/audio/name.wav` или `/audio/name.mp3` | Отдаёт файл как `audio/wav` или `audio/mpeg`; `404` если не найден |
| `DELETE /api/audio/file` | `storage=fs|sd`, `file=/audio/name.wav` или `/audio/name.mp3` | Удаляет файл; `{"state":true|false}`; активный файл записи/воспроизведения удалить нельзя |
| `POST /api/audio/upload` | query: `storage=fs|sd`, `name` (опц.); multipart-поле `file` | Сохраняет `.wav` или `.mp3` в `/audio/`; `{"state":true,"file":"/audio/..."}` (для SD путь с префиксом `sd:`). Лимиты: **4 МБ** для LittleFS (не больше размера раздела), **32 МБ** для SD. Ошибки: `400` неверное имя/пустое тело, `409` уже идёт загрузка, `413` слишком большой файл, `500` ошибка записи |

Пример смены настроек:

```bash
curl -X POST 'http://<device-ip>/api/audio/settings?micGain=20&volume=60'
# {"state":true,"micGain":20,"volume":60}
```

### ScriptRunner

Функции (`vuesp.config.yaml`):

| ID | Функция | Аргументы | Возврат |
| ---: | --- | --- | --- |
| 9 | `play(file, loop?)` | путь WAV/MP3 (`/audio/name.wav`, `/audio/name.mp3`, `name`, `sd:/audio/name.wav`), `loop` — ненулевое значение для повтора | `1` — команда принята, `0` — ошибка |
| 10 | `playStop()` | — | `1` |
| 11 | `record(file?, seconds?)` | файл (опц.) и/или длительность 1..600 с (опц., по умолчанию 60); можно `record(seconds)`, `record()` | `1` — запись начата, `0` — ошибка |
| 12 | `recordStop()` | — | `1` — запись остановлена и файл закрыт, `0` — ошибка/не было записи |

События:

| ID | Событие | Аргументы | Назначение |
| ---: | --- | --- | --- |
| 7 | `record_done` | `ok` | Запись завершена: `1` — остановлена вручную или по лимиту, `0` — ошибка |
| 8 | `play_done` | `ok` | Воспроизведение завершено: `1` — естественный конец, `0` — остановлено или ошибка |

`play()` и `playStop()` работают с `.wav` и `.mp3`; события `play_done`/`record_done` без изменений, ошибка открытия или формата файла приходит как `play_done(0)`.

Пример:

```js
if (record('/audio/demo.wav', 3)) {
  log('recording');
}
on('record_done', (ok) => {
  if (ok) play('/audio/demo.wav', 0);
});
on('play_done', (ok) => {
  log('play done', ok);
});
```

Запись и воспроизведение могут идти одновременно (разные I2S-порты); микрофон может слышать динамик — возможна акустическая обратная связь. SD-слот внутренний (внутри корпуса на плате).

## ScriptRunner

Прошивка использует байткод-движок VBC1: скрипты создаются в студии `/script/`, компилируются в браузере и сохраняются в `/www/scripts.bc`. Студия импортирует `.js`, `.txt`, `.vjs` и экспортирует исходник в `.js`.

### Функции

| ID | Функция | Аргументы | Назначение |
| ---: | --- | --- | --- |
| 1 | `fade(gpio, value, time)` | gpio, целевое значение, время | плавно изменить выход |
| 2 | `udp(peer, value)` | id получателя, значение | отправить UDP-пакет |
| 3 | `beep(freq, ms?)` | частота 100..10000 Гц, длительность 20..5000 мс | неблокирующий тон на MAX98357A; `ms` по умолчанию 150 |
| 4 | `micLevel()` | — | уровень INMP441 0..100 (RMS), uint |
| 5 | `irCode()` | — | последний raw-код NEC, uint (0 — кадров не было) |
| 6 | `rgb(strip, color)` / `rgb(strip, r, g, b)` | лента, цвет `#RRGGBB` или R/G/B 0..255; пустая строка `''` — выключить | установить цвет WS2812B; пустая строка `''` выключает ленту |
| 8 | `udpData(type)` | `0..4` | данные последнего UDP-пакета |
| 9 | `play(file, loop?)` | путь WAV/MP3, повтор (опц.) | воспроизвести WAV/MP3-файл; `1`/`0` |
| 10 | `playStop()` | — | остановить воспроизведение WAV/MP3 |
| 11 | `record(file?, seconds?)` | путь WAV и/или длительность 1..600 с | начать запись WAV (16 кГц mono 16 бит); `1`/`0` |
| 12 | `recordStop()` | — | остановить запись WAV и закрыть файл |
| 14 | `ds(id)` | 16-hex адрес или индекс | температура Dallas/OneWire (если порт настроен как OneWire) |
| 15 | `dsCount()` | — | число найденных датчиков Dallas |

ID функций и событий заданы в `vuesp.config.yaml` и генерируются в `src/generated/scriptManifest.h` и `vue/src/generated/scriptManifest.ts`; их же отдаёт `GET /api/vm/capabilities`.

`rgb`: `strip` = `0` нижняя, `1` верхняя, `-1` (или `3`, `255`) — все. `rgb(0, '#00FF00')`, `rgb(1, 0, 0, 255)`, `rgb(-1, '')` (выключить обе), `rgb(0, '')` (выключить нижнюю).

### События

| ID | Событие | Аргументы | Назначение |
| ---: | --- | --- | --- |
| 1 | `btn` | `gpio`, `value` | изменение входа-кнопки |
| 2 | `btn_c` | `gpio`, `value`, `count` | клик |
| 3 | `btn_l` | `gpio`, `value` | длинное нажатие |
| 4 | `btn_r` | `gpio`, `value` | повтор при удержании |
| 5 | `ir` | `code` | принят NEC-кадр (raw 32-bit как signed int32) |
| 6 | `time` | `hours`, `minutes` | часы/минуты аптайма |
| 7 | `record_done` | `ok` | запись завершена (`1` — стоп/лимит, `0` — ошибка) |
| 8 | `play_done` | `ok` | воспроизведение завершено (`1` — конец файла, `0` — стоп/ошибка) |
| 10 | `udp` | `peer`, `type`, `size` | входящий UDP-пакет |

### Примеры

Тон и уровень микрофона:

```js
beep(1000, 150);
wait(500ms);
log('mic', micLevel());
```

Запись и воспроизведение WAV (пример `scripts/defaults/record_demo.js`):

```js
if (record('/audio/demo.wav', 2)) {
  wait(2500ms);
  play('/audio/demo.wav');
}
```

RGB:

```js
rgb(0, '#00FF00');   // нижняя лента — зелёная
rgb(1, 0, 0, 255);   // верхняя — синяя
wait(1000ms);
rgb(-1, '');         // выключить обе
```

IR:

```js
on('ir', (code) => {
  // Событие несёт signed int32; маска даёт беззнаковый 32-битный код.
  log('ir', code, code & 0xffffffff);
});
```

GPIO (порт GPIO9 должен быть настроен как выход или использоваться через `$p9`):

```js
$p9 = 255;
wait(500ms);
$p9 = 0;
```

Подсказки функций и событий для редактора — `vue/json/suggestions.json`, константы UDP — `vue/json/constants.json` (и общие подсказки из `vuesp-components`).

## Что не реализовано и ограничения

- **Voice assistant STT/TTS, wake word, потоковое аудио** в прошивку не входят. Доступны `micLevel()`, тон `beep()`, запись WAV с микрофона и воспроизведение WAV/MP3-файлов. Готовые сценарии голосового ассистента — отдельные стеки Home Assistant (faster-whisper + piper) и ESPHome (micro_wake_word + voice_assistant) с YAML с форума KinCony; плата аппаратно совместима, но прошивка Vuesp их не содержит.
- **433 МГц** — только reserved на GPIO18, декодирование не реализовано.
- **IR** — только приём NEC; передачи и других протоколов нет.
- **SD-карта**: форматирование на ESP32 недоступно (`sdFormatSupported()` — `false`); карта должна быть уже отформатирована в FAT.
- **Нет** дисплея, реле, RTC, RS485, Modbus, последовательной консоли UART2 и Ethernet: `features.modbus`, `features.serial`, `features.ethernet` — `false`.
- **Аудио**: запись идёт только в WAV PCM 16-bit mono 16 кГц; плеер поддерживает WAV PCM (моно/стерео, 8/16 бит, 8..96 кГц) и MP3 (MPEG-1/2/2.5 Layer III через `minimp3` CC0, 8..48 кГц, mono/stereo → mono, ID3v2 пропускается; CBR/VBR, для VBR длительность/прогресс оценочные) без ресемплинга — Opus, AAC, OGG, FLAC и сетевое потоковое вещание/интернет-радио не поддерживаются; `micLevel()` — некалиброванная RMS-оценка; у `beep` частота ограничена 100..10000 Гц, длительность 20..5000 мс; усиление микрофона — 1..32, громкость колонки — 0..100% (программное масштабирование с насыщением). Запись и воспроизведение могут работать одновременно с акустическим эхом. SD-слот внутренний (на плате, под корпусом). На LittleFS записанные WAV хранят streaming-заголовок с размерами `0xFFFFFFFF`: встроенный плеер и совместимые внешние (GStreamer/VLC/ffmpeg) читают данные до EOF, но утилиты, доверяющие полю размера в заголовке, могут показать неверную длительность. Следите за свободным местом LittleFS: 1 минута записи ≈ 1,92 МБ, максимальные 10 минут ≈ 19,2 МБ.
- **Свет**: по умолчанию выключен (`rgbBottom`/`rgbTop` пустые); поддерживаются только две фиксированные ленты (3 + 1 светодиод), без адресных эффектов; некорректный цвет выключает ленту.
- **IR-код в скриптах**: событие `ir` передаёт signed int32, поэтому коды со старшим битом в логе выглядят отрицательными; для беззнакового значения используйте `code & 0xffffffff`. Функция `irCode()` возвращает uint.
- **ADC**: из свободных выводов ADC доступен только GPIO9 (ADC1); ADC2 конфликтует с Wi-Fi и в портах не включён. На ESP32-S3 нет DAC.
- **`uploadfs`** пересоздаёт LittleFS и стирает `/tmp/config.bin` и `/www/scripts.bc`. Для обновления только web-файлов используйте `/api/fs`.

## Файлы проекта и API

Основные файлы:

- `vuesp.config.yaml` — единый источник настроек: `board: esp32-s3`, `firmwareVersion: 6.10.0`, фичи (`script`, `discovery`, `dashboard`, `storage`), `storage.sd` (SPI, CS13, 4000 кГц), сеть, лимиты VM, события/функции ScriptRunner, меню и карточки dashboard.
- `platformio.ini` — env `esp32-s3` (N16R8, PSRAM opi, `default_16MB.csv`, USB CDC, зависимости).
- `src/audio/audio.{h,cpp}` — I2S INMP441/MAX98357A, задачи `audio_in` (core 1, приоритет 21, стек 4096; владеет I2S0 и `micLevel`), `audio_rec` (core 1, приоритет 5, стек 4096; файл записи, WAV-заголовок, `record_done`) и `audio_out` (core 0, приоритет 20, стек 32 КБ; эксклюзивно владеет I2S1 и `beep`), запись WAV через отдельный `recordRing` (256 КБ PSRAM, fallback меньше; чтение блоками до 4 КБ), счётчик переполнений `recordOverflows`, воспроизведение WAV/MP3 через PCM ring buffer (256 КБ PSRAM, fallback меньше) и блокирующий `i2s_write` (timeout 100 мс), счётчик `underruns`, настройки `micGain`/`volume` в `ConfigStore`, функции/события ScriptRunner.
- `src/audio/audio_ring.{h,cpp}` — lock-free SPSC кольцевой буфер PCM для задачи `audio_out`.
- `src/audio/mp3_source.{h,cpp}` — потоковый декодер MP3 (`Mp3Source`): MPEG-1/2/2.5 Layer III, mono/stereo → mono, скользящее окно входа, без динамических аллокаций.
- `src/audio/minimp3/` — встроенный декодер `minimp3` (CC0) и лицензия.
- `src/audio/wav.{h,cpp}`, `src/audio/pcm.{h,cpp}` — разбор/сборка WAV-заголовков, преобразование PCM 8/16 бит в моно S16, усиление и масштабирование громкости.
- `src/audio/audio_api.{h,cpp}` — HTTP API `/api/audio*` (статус, файлы, запись, воспроизведение, настройки, загрузка).
- `data/audio/test-music.wav` — тестовый файл в образе LittleFS (`/audio/test-music.wav`) для проверки громкости.
- `data/audio/test-music.mp3` — тестовый MP3 в образе LittleFS (`/audio/test-music.mp3`): 44,1 кГц mono, 96 kbps, ~11,5 с, с тегом ID3v2.
- `src/webserver/webserver.cpp` — регистрация `setupAudioApi(server)`.
- `vue/src/components/service/ServiceAudio.vue`, `vue/src/pages/index.vue` — аудио-интерфейс на главной странице `/` (старая главная с EnergyFlow/docs удалена; ветки audio в `vue/src/pages/device/[page].vue` больше нет).
- `src/leds/leds.{h,cpp}`, `src/leds/color.{h,cpp}` — WS2812B через RMT и разбор/формат hex-цвета; обработчик `rgb`.
- `src/ir/ir.{h,cpp}`, `src/ir/ir_decode.{h,cpp}` — прерывание HS0038, кольцевой буфер, NEC-декодер, событие `ir`.
- `src/device/device.{h,cpp}` — структура `Device`, команды `CMD_SET`/`CMD_CHANGE`/`CMD_WRITE`/`CMD_SAVE`, телеметрия, сохранение цветов и применение настроек звука `volume`/`micGain`.
- `src/main.cpp` — порядок инициализации: GPIO/Device/RGB/Audio/IR/Storage до `setupRunner()` и `bytecodeService.begin()`.
- `src/gpio/gpio.cpp` — список 13 портов; `src/const/protocol.h` — протокол и `Device`; `src/data/DataSchema.h` — поля данных для скриптов.
- `src/generated/*`, `vue/src/generated/*` — сгенерированные конфиг, манифест, схема данных, протокол и дефолтные скрипты.
- `vue/json/dashboard.json`, `vue/json/suggestions.json`, `vue/json/locales/*` — dashboard, подсказки и локали (ключи `audio.*` и `menu.audio` для заголовка главной; пункт меню audio удалён из `vuesp.config.yaml`).
- `scripts/defaults/record_demo.js` — пример записи и воспроизведения WAV из скрипта.
- `vue/src/stores/WebSocketStore.ts` — начальные значения новых полей `Device`.
- `scripts/defaults/*.js` — примеры скриптов (`boot`, `audio_demo`, `rgb_demo`, `ir_log`, `gpio_demo`, `gpio_events`, `hardware_test`).
- `src/tests/test_as.cpp` — host-тесты NEC-декодера и RGB-хелперов (`make -C src/tests run`).

HTTP API и WebSocket:

- `/` — web UI и статика из `/www`;
- `/api/fs` — браузер/загрузка/удаление файлов LittleFS;
- `/api/sd/info`, `/api/sd/list`, `/api/sd/mkdir`, `/api/sd/rename`, `/api/sd/format`, `/api/sd` — операции microSD (формат недоступен);
- `/api/copy` — копирование между LittleFS и SD;
- `/api/audio`, `/api/audio/settings`, `/api/audio/files`, `/api/audio/record`, `/api/audio/play`, `/api/audio/stop`, `/api/audio/file` (GET/DELETE), `/api/audio/upload` — аудио: статус, настройки звука, список, запись, воспроизведение, скачивание/удаление и загрузка WAV/MP3;
- `/api/update` — OTA-обновление прошивки и файловой системы;
- `/recovery` — страница восстановления;
- `/api/vm/bytecode`, `/api/vm/capabilities`, `/api/vm/list` — HTTP API байткод-раннера;
- неизвестные пути `/api/*` отвечают `404` JSON-статусом;
- WebSocket `/esp` — бинарный протокол состояния и команд (`KEY_DEVICE`, `KEY_PORT`, `KEY_SETTINGS` и др.).

## Сборка и прошивка

Проверки и web UI:

```bash
cd vue
npm ci
npm run check
npm run bytecode:check
npm run test:script
npm run tests
npm run build-web
```

Прошивка и файловая система из корня проекта:

```bash
~/.platformio/penv/bin/pio run -e esp32-s3
~/.platformio/penv/bin/pio run -e esp32-s3 -t buildfs
```

`build/esp32-s3/firmware.bin` — прошивка, `build/esp32-s3/littlefs.bin` — образ файловой системы из `data/` (Vite собирает web в `data/www`).

Заливка и монитор по USB CDC:

```bash
~/.platformio/penv/bin/pio run -e esp32-s3 -t upload --upload-port /dev/ttyACM0
~/.platformio/penv/bin/pio run -e esp32-s3 -t uploadfs --upload-port /dev/ttyACM0
~/.platformio/penv/bin/pio device monitor -e esp32-s3 -p /dev/ttyACM0
```

Порт можно не указывать — PlatformIO выберет его автоматически; у платы USB-Mini и USB Serial/JTAG, порт обычно `/dev/ttyACM0` (Linux) или `COMx` (Windows). Скорость монитора 115200, скорость заливки 921600.

`littlefs.bin` собирается из `data/`, а `data/www` очищается Vite при каждом `build-web`, поэтому в образ попадает только текущий хешированный бандл. При заливке web по файлам через `/api/fs` старые хешированные файлы на устройстве не удаляются — их нужно удалять вручную; `uploadfs` заменяет FS целиком, но стирает `/tmp/config.bin` и пользовательские скрипты.

## Источники

- [KinCony ESP32-S3 Voice Assistant](https://www.kincony.com/esp32-s3-voice-assistant.html)
- [KinCony AS ESP32-S3 Voice Assistant released](https://www.kincony.com/kincony-as-esp32-s3-voice-assistant-released.html)
- [ESPHome Devices — KinCony AS](https://devices.esphome.io/devices/KinCony-AS)
- [Форум KinCony — распиновка (thread 6889)](https://www.kincony.com/forum/showthread.php?tid=6889)
- [Форум KinCony — YAML (thread 6890)](https://www.kincony.com/forum/showthread.php?tid=6890)
- [Форум KinCony — демо-раздел](https://www.kincony.com/forum/forumdisplay.php?fid=64)
- [Документация Vuesp](https://docs.vuesp.ru)
