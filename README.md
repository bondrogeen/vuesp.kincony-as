# vuesp.kincony-as

KinCony AS: ESP32-S3 voice-assistant плата с INMP441, MAX98357A, WS2812B, NEC IR и microSD.

Проект собран на базе [Vuesp](https://github.com/bondrogeen/vuesp) (шаблон **6.10.0**): прошивка **6.10.0** PlatformIO + web UI **6.10.0** на Vue 3 и `vuesp-components@6.6.0`.

## Документация

Подробное описание платы, распиновка, ScriptRunner, API и ограничения — в [DOCS.md](./DOCS.md).

## Особенности

- **ESP32-S3-WROOM-1U N16R8**: 16 МБ flash и 8 МБ octal PSRAM, окружение PlatformIO `esp32-s3`, USB CDC (USB Serial/JTAG), разделы `default_16MB.csv`.
- **Звук**: I2S-микрофон **INMP441** (`micLevel()` — уровень 0..100 по RMS) и I2S-усилитель **MAX98357A** до 3.2 Вт (`beep(freq, ms)` — неблокирующий тон); усиление микрофона (`micGain`, 1..32, по умолчанию 16 ≈ +24 дБ) и громкость колонки (`volume`, 0..100%, по умолчанию 100%) настраиваются на главной странице `/` (слайдеры в карточках «Воспроизведение» и «Запись») и карточками dashboard (`device.volume`, `device.micGain`), сохраняются в `ConfigStore` (ключ `"audio"`) и применяются на лету; значения синхронизируются с `GET /api/audio`.
- **Аудио (WAV/MP3)**: запись с микрофона в WAV PCM 16-bit mono 16 кГц (1..600 с, LittleFS или SD) и воспроизведение `.wav` (PCM, моно/стерео, 8/16 бит, 8..96 кГц) и `.mp3` (MPEG-1/2/2.5 Layer III, 8..48 кГц, mono/stereo → mono, ID3v2 пропускается, CBR/VBR) с повтором; главная страница `/` (аудио-интерфейс, отдельного пункта меню и маршрута `/device/audio/` больше нет), API `/api/audio*` (включая `POST /api/audio/settings` и поля `underruns`/`recordOverflows` в `GET /api/audio`), функции `play`, `playStop`, `record`, `recordStop` и события `record_done`/`play_done`. Воспроизведение идёт через задачу `audio_out` (FreeRTOS, core 0, приоритет 20), которая владеет I2S1 (MAX98357A) и beep, с PCM ring buffer в PSRAM (256 КБ, при нехватке — меньше) и потоковым декодированием MP3 (`minimp3`, CC0); запись ведут отдельные задачи `audio_in` (чтение I2S0 и `micLevel`) и `audio_rec` (файл и WAV-заголовок) через кольцевой буфер записи в PSRAM (256 КБ); запись и воспроизведение могут идти одновременно с акустическим эхом; следите за свободным местом LittleFS. В образе LittleFS есть тестовые файлы `/audio/test-music.wav` (WAV PCM 16-bit mono 16 кГц, ~11,5 с) и `/audio/test-music.mp3` (44,1 кГц mono 96 kbps CBR, ~11,5 с, с ID3v2) для проверки громкости с главной страницы.
- **Свет**: WS2812B — 1 вертикальный светодиод (GPIO16) и 3 нижних (GPIO15), функция `rgb(strip, color)` / `rgb(strip, r, g, b)` (пустая строка `''` в цвете выключает ленту) и палитры dashboard `rgb.bottom` / `rgb.top`.
- **IR**: приёмник HS0038 на GPIO1, декодер **NEC**, функция `irCode()`, событие `ir(code)` и info-карточка на dashboard.
- **microSD** (слот **внутри корпуса, на плате — не внешний**, как указано в официальном описании KinCony AS «SD Card: inside of BOX»; для установки карты нужно открыть корпус, снаружи картридера нет) через штатный модуль `storage`: файловый менеджер `/device/storage/` и API `/api/sd/*`. Без установленной карты `/api/sd/info` показывает `ready:false`, а `/device/storage/` работает с LittleFS.
- **13 свободных GPIO** на странице `/device/gpio/` и кнопки на dashboard.
- **Dashboard**: микрофон, громкость (`device.volume`), усиление микрофона (`device.micGain`), beep, IR, две RGB-палитры и 13 GPIO.
- **ScriptRunner**: байткод-VM (VBC1), студия `/script/`, примеры в `scripts/defaults/*.js`.
- Стандартные возможности Vuesp: локальный web UI, настройка Wi-Fi, dashboard, discovery, LittleFS, OTA `/api/update`, `/recovery`.

## Плата

| Параметр | Значение |
| --- | --- |
| MCU | ESP32-S3-WROOM-1U (N16R8), 240 МГц |
| Flash / PSRAM | 16 МБ / 8 МБ octal |
| Микрофон | INMP441, I2S (WS3 / SCK2 / SD4) |
| Усилитель | MAX98357A до 3.2 Вт, I2S (LRC6 / BCLK7 / DIN8 / SD_MODE5) |
| SD | microSD, слот внутри корпуса (на плате), SPI (CS13 / SCK11 / MOSI12 / MISO10) |
| RGB | WS2812B: вертикальный GPIO16, 3 нижних GPIO15 |
| IR | HS0038, GPIO1, только NEC |
| 433 МГц | приёмник reserved GPIO18, не декодируется |
| Свободные GPIO | 44, 41, 39, 17, 21, 48, 43, 42, 40, 38, 9, 47, 14 |
| Питание / интерфейс | 5 В USB-Mini, Wi-Fi/BT, USB Serial/JTAG (GPIO19/20) |
| Размеры корпуса | 118×70×70 мм |

На плате нет экрана, реле, RTC, RS485 и Ethernet. Аппаратно KinCony AS совместим со стеком voice assistant, но **STT/TTS**, wake word и мост в Home Assistant в прошивку Vuesp не входят — это отдельный программный стек (Home Assistant / ESPHome).

## Сборка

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

Прошивка и файловая система (окружение `esp32-s3`):

```bash
cd ..
~/.platformio/penv/bin/pio run -e esp32-s3
~/.platformio/penv/bin/pio run -e esp32-s3 -t buildfs
```

Заливка по USB CDC:

```bash
~/.platformio/penv/bin/pio run -e esp32-s3 -t upload --upload-port /dev/ttyACM0
~/.platformio/penv/bin/pio run -e esp32-s3 -t uploadfs --upload-port /dev/ttyACM0
~/.platformio/penv/bin/pio device monitor -e esp32-s3 -p /dev/ttyACM0
```

Без `--upload-port` PlatformIO выберет порт автоматически. `uploadfs` пересоздаёт LittleFS и стирает `/tmp/config.bin` и пользовательские скрипты `/www/scripts.bc`.

## Ограничения

- Voice assistant (STT/TTS, wake word) не входит в прошивку: доступны `micLevel()`, `beep()`, запись WAV и воспроизведение WAV/MP3, IR/GPIO и скрипты.
- Аудио: запись фиксирована на WAV PCM 16-bit mono 16 кГц; плеер поддерживает WAV PCM (моно/стерео, 8/16 бит, 8..96 кГц) и MP3 (MPEG-1/2/2.5 Layer III, 8..48 кГц, без ресемплинга; для VBR длительность и прогресс оценочные). MP3-декодер `minimp3` (CC0) встроен в `src/audio/minimp3/`, работает потоково со статическими буферами; стек задачи `audio_out` — 32 КБ. Opus, AAC, OGG, FLAC и сетевое потоковое вещание/интернет-радио не поддерживаются. Громкость колонки регулируется программно (0..100%), усиление микрофона — 1..32 (по умолчанию 16 ≈ +24 дБ). Лимиты загрузки: 4 МБ во Flash и 32 МБ на SD; 1 минута записи ≈ 1,92 МБ.
- 433 МГц только reserved (GPIO18), приём и декодирование не реализованы.
- IR декодер только NEC, без передачи.
- Форматирование SD на ESP32 недоступно: штатный `storage` отдаёт `sdFormatSupported() = false`.
- Слот microSD внутренний (внутри корпуса на плате), внешнего картридера нет; без карты `/api/sd/info` возвращает `ready:false`, а `/device/storage/` работает с LittleFS.
- Нет дисплея, реле, RTC, RS485, Modbus и Ethernet (`features.modbus`, `features.serial`, `features.ethernet` — `false`).
- Свет по умолчанию выключен; RGB-цвета и остальные настройки — в `ConfigStore`.

## CI

GitHub Actions собирает web UI, прошивку и LittleFS для `esp32-s3`, запускает проверки генераторов, тесты ScriptRunner и байткода, публикует артефакты и релиз по тегу.

## Репозиторий

<https://github.com/bondrogeen/vuesp.kincony-as>
