# Создание нового проекта на основе Vuesp

Практическое руководство по созданию device-проектов на базе [`vuesp`](https://github.com/bondrogeen/vuesp). Описывает путь от `vuesp-create` до прошивки, web UI, dashboard, документации и проверки на железе.

## 1. Выбор базы

Новый проект — это отдельный репозиторий в `vuesp-devices`, например:

```text
vuesp-devices/
  vuesp.kc868-a6
  vuesp.kc868-a16
  vuesp.lcd-2432S024C
```

Быстрый старт:

```bash
npx vuesp-create@latest vuesp.my-project
```

Генератор также создаёт `vuesp.content.json` и `content/images/` — заготовку статьи для каталога.

CLI клонирует шаблон вместе с git-историей, позволяет выбрать плату, задаёт имя проекта и при необходимости ставит зависимости. `--no-fork` создаёт независимую копию без общего шаблона.

CLI не правит `vuesp.config.yaml`. Сразу после создания проекта выставьте
`project.board` и `project.name`/`deviceName` в YAML, иначе `npm run config`
перезапишет `default_envs` значениями по умолчанию.

Правила:

- имя проекта — `vuesp.<name>`, например `vuesp.kc868-a16` или
  `vuesp.my-project`; для новых проектов — только lowercase;
- имя репозитория и `vuesp.json.name` должны начинаться с `vuesp.` и
  совпадать;
- не создавать проект внутри другого device-проекта;
- не запускать `sync` поверх грязного рабочего дерева;
- перед обновлением шаблона сохранить `git diff` и копию рабочего дерева;
- для нового проекта предпочтительнее **чистая копия** `vuesp`, а затем ручной перенос платового кода, а не `sync` поверх старой архитектуры.

Обновление шаблона в существующем проекте:

```bash
npm run sync:check
npm run sync
```

После `sync` обязательно проверить `git diff`: по умолчанию sync затрагивает
только `vue/src`, `vue/scripts`, `vue/package.json` и `vue/vite.config.ts`;
дополнительные пути задаются в `.vuesp-sync.json`. `platformio.ini`, `README` и
CI по умолчанию не синхронизируются.

## 2. Структура проекта

```text
vuesp.<board>/
├── vuesp.config.yaml  # плата, модули, сеть, лимиты, web-композиция
├── config/
│   └── modules/       # дескрипторы модулей
├── src/
│   ├── config/        # ConfigStore
│   ├── const/         # protocol.h и общие константы
│   ├── generated/     # generated config/manifests
│   ├── device/        # платовые данные, I/O, ADC, датчики
│   ├── diag/          # boot log и loop-метрики
│   ├── discovery/     # UDP discovery
│   ├── eeprom/        # Settings (Wi-Fi, auth, сеть)
│   ├── files/         # LittleFS, OTA, info
│   ├── gpio/          # порты Vuesp
│   ├── init/          # Wi-Fi/Ethernet, загрузка настроек
│   ├── modbus/        # при наличии RS485
│   ├── pages/         # recovery
│   ├── runner/bytecode/ # Bytecode ScriptRunner
│   ├── setup/         # serial setup
│   ├── tasks/         # WS-задачи
│   ├── tests/
│   ├── utils/
│   ├── main.cpp
├── vue/
│   ├── json/          # dashboard и locales
│   ├── scripts/       # protocol-and-json
│   ├── src/           # pages, components, stores, generated
│   └── public/
├── data/              # LittleFS: www, tmp
├── content/
│   └── images/        # WebP-изображения статьи
├── github/            # скриншоты и изображения
├── platformio.ini     # shell
├── platformio.generated.ini # default_envs, [common], build_src_filter
├── package.json
├── README.md
├── DOCS.md
├── vuesp.json         # метаданные каталога
└── vuesp.content.json # статья для каталога
```

Не добавлять в git `build/`, `data/www`, `node_modules/`, `.pio/`,
`*.tsbuildinfo`, локальные `docs/` и `AGENTS.md`, если они исключены.

## 2.1. Контент статьи

Каталог Vuesp читает статью из `vuesp.content.json` в корне репозитория. Файл опционален: если его нет, ЛК может собрать черновик из `README.md`/`DOCS.md` и полей `vuesp.json`.

Структура:

```text
content/
  images/
    cover.webp
    board-top.webp
    screen.webp
vuesp.content.json
```

Правила:

- все изображения — **WebP**; PNG/JPEG допустимы только как исходники и конвертируются при загрузке в ЛК;
- в `vuesp.json` укажите `"content": "vuesp.content.json"`;
- в `vuesp.content.json` используйте блоки `gallery` / `media-text` для изображений, а не markdown-картинки;
- относительные пути в контенте должны указывать на `content/images/...`;
- для новых проектов структура создаётся автоматически через `vuesp-create`;
- для текущих проектов:

```bash
npx vuesp-create@latest content
# или перезаписать существующий vuesp.content.json:
npx vuesp-create@latest content . --force
```

`vuesp-create content`:

- создаёт `content/images/`;
- создаёт `vuesp.content.json`, если его нет;
- обновляет `"content"` в `vuesp.json`;
- не перезаписывает существующий контент без `--force`.

Минимальная статья, которую создаёт генератор: обзор, блок «Коротко», подсказка про изображения и источники. Дальше её редактируют в ЛК или вручную.

## 3. Плата, модули и PlatformIO

Плата и модули задаются в `vuesp.config.yaml`:

```yaml
project:
  board: esp32

features:
  script: true
  modbus: true
  serial: false
  discovery: true
  dashboard: true
  ethernet: false
```

`ethernet` доступен только для `esp32`/`pico32` и требует `hardware.ethernet`
(см. `CONFIGURATION.md` §5.1). На ESP8266/ESP32-C3 `npm run config` выдаст
ошибку.

`serial` — реальная UART2-консоль (не demo-страница), тоже только для
`esp32`/`pico32`, требует `hardware.serial.rx/tx` (см. `CONFIGURATION.md`
§5.2). При выключении `src/serial`, страница `/device/serial/` и меню уходят
из сборки.

`project.board` выбирает `default_envs` в `platformio.generated.ini`. Команда
`pio run` без `-e` собирает выбранную плату; `pio run -e <env>` переопределяет.

`platformio.ini` остаётся shell-файлом:

- оставить только реальные env платы;
- указать `board`, `board_build.filesystem`, `lib_deps`, `build_flags`;
- `[common]` (`firmware_version`, `device_name`), `default_envs` и
  `build_src_filter` генерируются из YAML;
- для OTA проверить размер app-слота и запас flash;
- CI-матрицу синхронизировать со списком env.

Платовые пины:

- штатные таблицы портов платы — в `src/gpio/gpio.cpp`;
- переопределения — `hardware.pins` в `vuesp.config.yaml`;
- overrides применяются до чтения `ConfigStore`, сохранённые настройки портов
  имеют приоритет;
- I2C/SPI/UART, реле/MOSFET/PCF8574, ADC и кнопки, которых нет в таблице
  платы, по-прежнему задаются в коде платы;
- Ethernet PHY (пины/тип/clock) — `hardware.ethernet` в `vuesp.config.yaml`.

Не смешивать пины разных ревизий платы. Если есть R/C/N-варианты, зафиксировать
в `DOCS.md`, для какой именно ревизии проект.

### 4.1. Чистка протокола под плату

Перед первой сборкой сверь `vuesp.config.yaml` (`features`, `hardware.pins`).
Структуры и `KEY_*` для выключенных подсистем (modbus, serial, buffer/demo,
OneWire/Dallas, ADC/DAC/PWM, Ethernet, display) удаляются из `protocol.h`,
UI-типов, stores, сервисных страниц, generated-карт и `lib_deps`. Не оставляй
их «на всякий случай» под `#if`. После чистки перегенерируй protocol,
data-schema, manifest и default-scripts; проверь `typecheck`, `lint`,
`build-web`, `pio run`, `buildfs`.

## 4. Протокол

`src/const/protocol.h` — единственный источник структуры обмена.

Порядок:

1. Добавить/изменить `key`, `cmd`, `Settings`, `Info`, `Device` и платовые структуры.
2. Не менять порядок полей без необходимости: web/прошивка собираются вместе, но старые клиенты могут кэшироваться.
3. Поднять версию `CONFIG_*_VERSION` / `SETTINGS_VERSION`, если меняется размер или смысл сохраняемых данных.
4. Выполнить:

```bash
cd vue
npm run protocol
```

5. Проверить `src/const/protocol.generated.h`: статические assert'ы размера и смещений должны сойтись.
6. Добавить поля в дефолтные объекты web-стора (`vue/src/stores/WebSocketStore.ts`) и типы, если генератор их не создал автоматически.

Правила:

- конфиг и телеметрию не смешивать в одной структуре без причины;
- настройки, которые меняются вместе, держать в `Settings`;
- состояние устройства (входы, выходы, ADC, температура) — в `Device` или отдельной телеметрической структуре;
- не управлять группой портов тремя отдельными командами, если нужна атомарность: лучше одно поле/одна структура и один WS-кадр;
- `get`/`set` dashboard-выражения — только для простых преобразований, не для разбора битовых масок и hex-цветов.

## 5. Прошивка

### ConfigStore

Постоянные настройки портов/устройства/профилей — в `ConfigStore` (`/tmp/config.bin`). Для каждой записи:

- ключ;
- версия;
- фиксированный размер;
- миграция или явный сброс.

### Settings

Wi-Fi, авторизация, Ethernet, discovery — в `Settings` (EEPROM). При изменении размера:

- поднять `SETTINGS_VERSION`;
- решить, нужна ли миграция;
- если миграции нет — предупредить в `DOCS.md`, что Wi-Fi/сеть надо настроить заново.

### Порты

`src/gpio/gpio.cpp` — список `ports[]` для страницы GPIO:

- только безопасные для пользователя пины;
- занятые (дисплей, SD, тач, Ethernet, PSRAM/flash) не выводить;
- для каждого пина задать `mode`, `list`, `disabled`, `interrupt`;
- входы с подтяжкой и активным низким уровнем проверять на реальной плате;
- не включать выход по умолчанию на пине, который может управлять внешней нагрузкой.

### Платовое устройство

`src/device/device.cpp`:

- чтение/запись дискретных входов/выходов;
- ADC;
- события входов;
- ScriptRunner-функции (`fade`, `udp`, `udpData`, `ds`, `dsCount`, `var`,
  `modbus`); регистрируются в `gpio`/`discovery`/`modbus`;
- периодическая отправка `Device` только при изменении или с разумным интервалом.

Не копировать платовый код A6/A16 целиком: различаются количество портов, PCF-адреса, полярность, Ethernet, RTC/DAC/RS232/LoRa.

### Сеть

Wi-Fi и Ethernet уже реализованы в шаблоне (`src/init/init.cpp`), отдельный код
платы для них писать не нужно:

- `features.ethernet: true` + `hardware.ethernet` включают модуль;
- `ETH.begin`, DHCP/static и `Info` (link, speed, IP) уже есть;
- runtime-выключатель — `settings.ethEnabled` в **Settings → Ethernet**;
- после сохранения сетевых настроек — перезагрузка;
- serial-команды: `VUESP:ETH`, `VUESP:ETHSET`, `VUESP:ETHDHCP`.

Если Ethernet и Wi-Fi работают одновременно, проверить оба IP и discovery.

## 6. Web UI

### Зависимости

`vue/package.json`:

- `vuesp-components` — npm-версия или локальная file-зависимость;
- `vuesp-struct@2`;
- скрипт `protocol` (`node ./scripts/protocol-and-json.js`).

Локальная зависимость:

```json
"vuesp-components": "file:../../../vuesp-components"
```

После правок библиотеки:

```bash
cd ../../../vuesp-components
npm run build
```

Если package использует file-зависимость и в его `node_modules` есть свой Vue, в `tsconfig.app.json` может понадобиться маппинг `vue`/`@vue/*` на корневой `node_modules` проекта — иначе появятся конфликтующие типы.

### Страницы

- файловый роутинг: `vue/src/pages/`;
- device-страницы: `vue/src/pages/device/[page].vue`;
- меню: генерируется из `vuesp.config.yaml` (`web.menu`) в `vue/json/menu.json`;
- локали: `vue/json/locales/en.json`, `ru.json`; состав языков — `web.locales`;
- dashboard: доступные типы — `web.dashboard.cards`, экземпляры —
  `vue/json/dashboard.json`.

### Dashboard

Для плат с большим числом I/O использовать паттерн A6/A16:

- входы — `type: "button"`, `opts.disabled: 1`, `get` по биту;
- выходы — `type: "button"` с `set` и `command: CMD.SET`;
- ADC — `type: "info"`;
- Ethernet/Modbus — отдельные info/сервисные карточки.

Пример выхода:

```json
{
  "id": "device.output.1",
  "name": "output.1",
  "type": "button",
  "icon": "bulb",
  "args": ["device.output", "device"],
  "get": "(a & 1)",
  "getTo": "v ? 'ON' : 'OFF'",
  "set": "({...b, output: v ? (b.output | 1) : (b.output & ~1), command: CMD.SET})"
}
```

Если у платы есть отдельная страница I/O, сначала уточнить, нужна ли она: на A6/A16 управление и состояние удобнее держать карточками dashboard, без дублирующей страницы.

### Scripts и suggestions

`vue/json/suggestions.json` дополняет автодополнение редактора Scripts и содержит **только платовые** функции и события. Глобальные вещи уже лежат в `vuesp-components`:

- `vuesp-components/src/components/script/editor/suggestions.ts` → `DEFAULT_SUGGESTIONS`;
- там `wait`, `log`, `len`, `get`, `set`, `fade`, `udp`, `on`, `btn`, `btn_c/l/r`, переменные `$u/$i/$f/$s/$a/$e/$c/$p`;
- дублировать их в проектах не нужно: редактор объединяет `DEFAULT_SUGGESTIONS` и `suggestions.json`.

Формат записи:

```json
{
  "label": "output",
  "type": "func",
  "insert": "output(${0}, ${1})",
  "detail": "output(pin:number, value?:number) => value:number",
  "description": "Read or write an output. 1 turns it on, 0 turns it off."
}
```

- `type`: `func`, `event` или `var`;
- `label` — то, что видит пользователь в списке;
- `insert` — шаблон вставки с `${0}`, `${1}`;
- `detail` — сигнатура;
- `description` — короткое пояснение, что делает функция.

После правки:

```bash
cd vue
npm run protocol
```

`protocol-and-json.js` собирает `vue/json/*.json` в `vue/public/default.json`, откуда suggestions читает веб-интерфейс. Без этого шага изменения не попадут в сборку.

Стартовые примеры — `BYTECODE_EXAMPLES` из пакета `vuesp-components/script/core`;
примеры конфигурации модулей лежат в `config/modules/*/examples/`. После `build-web`
они доступны в студии `/script/`, а пользовательский pack сохраняется в
LittleFS как `/www/scripts.bc`.

События и внешние функции описываются в `vuesp.config.yaml`:

```yaml
script:
  events:
    - id: 6
      name: time
      args: [hours, minutes]
  functions:
    - id: 6
      name: temp
      minArgs: 0
      maxArgs: 0
      ret: float
```

После правки:

```bash
cd vue
npm run config
npm run build-web
```

Эмиттер события и реализацию внешней функции всё равно нужно написать в
прошивке. Лимит внешних функций — `script.maxExternalFunctions` в YAML.
Для функций с динамическим типом используйте `ret: any` (например, `udpData`).

Константы скриптов лежат в `vue/json/constants.json`, начинаются с `DEF_` и
автоматически попадают в `default.json`. Поле `args` связывает группу констант
с аргументом функции, например `"udpData": ["udp"]`. Поле `result`
(`number`, `string` или `array`) задаёт тип результата для проверки
`udpData(<константа>)`.

#### Внешняя функция (handler)

1. Опишите функцию в `vuesp.config.yaml`:

```yaml
script:
  functions:
    - id: 6
      name: temp
      minArgs: 1
      maxArgs: 1
      ret: float
      description: read temperature
```

2. Напишите обработчик:

```cpp
bool tempHandler(uint8_t paramCount, const Value* params, Value& result, void*) {
  if (paramCount != 1) return false;
  if (params[0].type != VAL_UINT) return false;

  const uint32_t gpio = params[0].uintVal;
  if (gpio > 39) return false;

  result.type = VAL_FLOAT;
  result.floatVal = readTemperature(gpio);
  return true;
}
```

3. Зарегистрируйте его в `setupDevice()` или `setupRunner()`:

```cpp
bytecodeService.vm().registerFunction(6, tempHandler);
```

4. Обновите `vue/json/suggestions.json`, чтобы в редакторе была сигнатура и
   подсказка.

Правила:

- `paramCount` проверяйте до обращения к `params`;
- проверяйте тип аргумента: `VAL_INT`, `VAL_UINT`, `VAL_FLOAT`, `VAL_STRING`,
  `VAL_ARRAY`;
- заполняйте `result.type` и соответствующее поле;
- `return false` даёт ошибку времени выполнения;
- `ret: any` используйте только для функций с динамическим типом;
- не блокируйте loop и не делайте тяжёлых аллокаций;
- массивы в `Value` — это view; если нужно хранить данные, скопируйте их;
- ID функций уникальны и не меняются между версиями.

Проверка: `/api/vm/capabilities` показывает функцию, редактор подсказывает её,
скрипт компилируется и выполняется.

#### Событие

1. Опишите событие в `vuesp.config.yaml`:

```yaml
script:
  events:
    - id: 7
      name: sensor
      args: [gpio, value]
      description: sensor changed
```

2. Отправляйте событие из `loop()`:

```cpp
bytecodeService.vm().emitEvent("sensor", 2, gpio, value);
```

Не вызывайте `emitEvent` из ISR.

3. В скрипте используйте:

```js
on('sensor', (gpio, value) => {
  log('sensor', gpio, value);
});
```

#### Данные устройства

Поля, доступные скриптам, задаются в `src/data/DataSchema.h`.
`DataRegistry` находится внутри `BytecodeService`, а `BytecodeVM` получает
внутренний data provider. В `device.cpp` не нужно писать свой
`dataProvider` — достаточно зарегистрировать структуру:

```cpp
bytecodeService.addData("device", &device, kDeviceFields, kDeviceFieldCount);
bytecodeService.addData("info", &infoFS, kInfoFields, kInfoFieldCount);
```

Для своей структуры:

```cpp
struct SensorData {
  uint16_t value;
  float temperature;
};

static const DataField kSensorFields[] = {
    DATA_FIELD(SensorData, value, DATA_RW),
    DATA_FIELD(SensorData, temperature, DATA_R),
};

SensorData sensorData = {};
bytecodeService.addData("sensor", &sensorData, kSensorFields, 2);
```

В скрипте:

```js
$u0 = $sensor.value;
$sensor.value = 42;
$f0 = $sensor.temperature;
```

Правила:

- `DATA_RW` — чтение и запись, `DATA_R` — только чтение;
- `DataSchema.h` — единственный ручной список полей;
- после изменения выполните `npm run data-schema`;
- строки — `char[N]`, байтовые поля — hex-строка;
- массивы через data provider не отдаются;
- `uint64` отдаётся младшими 32 битами;
- `$info.date` — writable `uint32`, остальные поля `$info` read-only.

Полярность и индексы фиксировать в `DOCS.md` проекта. Например, у A6
`output(0,0)` включает реле, а у A16 `output(1,1)` включает выход — одинаковый
код на разных платах ведёт себя по-разному.

### UI-правила

- карточки — `VCard`; кнопки — `VButton`; иконки — `VIcon`;
- иконочные кнопки — с `title` и `aria-label`;
- отступы — по шкале Tailwind 4 px;
- не собирать карточки вручную из `bg-*`, `border-*`, `p-*`;
- все состояния: loading, empty, error, disabled;
- проверять светлую и тёмную темы, мобильную ширину.

## 7. Проверка

### Чистая сборка

```bash
cd vue
npm ci
npm run protocol
npm run typecheck
npm run lint
npm run build-web

cd ..
~/.platformio/penv/bin/pio run -e esp32
~/.platformio/penv/bin/pio run -e esp32 -t buildfs
```

### Mock и скриншоты

```bash
cd vue
npm run dev:mock
npm run screen
```

### Железо

Проверить на реальной плате:

- входы по одному;
- выходы по одному, полярность и безопасность нагрузки;
- ADC с известным напряжением;
- Ethernet: link, DHCP, static, перезагрузка;
- Wi-Fi + Ethernet одновременно;
- RS485/Modbus, если есть;
- OTA;
- сохранение настроек после перезагрузки;
- серийный лог загрузки и `VUESP:PING`/`VUESP:SCAN`/`VUESP:SET`, если добавлены.

### Что фиксировать в отчёте

- версия прошивки и web;
- env/board;
- размер flash/RAM;
- что проверено на железе, что осталось;
- известные ограничения и отсутствующие компоненты.

## 8. Документация проекта

Минимум:

- `README.md` — что это, возможности, сборка, ссылки;
- `DOCS.md` — характеристики, распиновка, интерфейсы, API, ScriptRunner, ограничения, источники;
- `vuesp.json` — метаданные каталога: `name`, `summary`, `description`,
  `descriptionEn`, `cover`, `screenshots`, `firmware`, `links`,
  `license`;
- `vuesp.config.yaml` — конфигурация платы, модулей и web-композиции;
- источники — официальная схема/мануал, ESPHome, форумы.

Не писать в документации неподтверждённые пины и характеристики. Если ревизия платы неясна — указать это и дать способ проверки.

### Обложка и скриншоты

```text
github/images/
├── cover.png          # обложка карточки, широкая
├── screen/            # скриншоты для каталога: PNG/JPEG/WebP, до 12
│   ├── dashboard.png
│   └── settings.png
└── <board>/           # схемы и иллюстрации для DOCS.md
    ├── board.svg
    └── system.svg
```

- `vuesp.json` принимает только относительные пути внутри репозитория:
  `github/images/cover.png`, `github/images/screen/dashboard.png`.
- `cover` и `screenshots` — только PNG/JPEG/WebP. SVG в манифесте
  запрещён.
- SVG-схемы кладите в `github/images/<board>/` и вставляйте в `DOCS.md`, а не
  в `vuesp.json`.
- Внешние картинки и абсолютные URL в манифесте не использовать.
- `description` — русский/основной текст карточки, `descriptionEn` —
  английский; оба рекомендуется заполнять.

## 9. Git и релиз

- не коммитить `build/`, `data/www`, `node_modules/`, `.pio/`, секреты и локальные заметки;
- коммит и пуш делает пользователь, если не попросил иное;
- CI: frontend (typecheck/lint/build), firmware (актуальные env), ScriptRunner tests, артефакты;
- версия в `vuesp.config.yaml` (`project.firmwareVersion`) и `vue/package.json` должна совпадать; в device-проектах расхождение допустимо, если описано в README/DOCS (например, A6: `6.1.0` прошивка и `6.2.0` web);
- `vuesp.json` содержит `template.source` и `template.commit` для `sync`;
- тег/релиз — только по команде пользователя.

## 10. Чек-лист нового проекта

- [ ] Проект создан через `vuesp-create` или чистую копию `vuesp`.
- [ ] `.gitignore` взят из актуального `vuesp`, при необходимости дополнен
      проектными исключениями (`.opencode/`, `openspec/`, `/mklittlefs`);
      `git status` и `git ls-files` не показывают `build/`, `data/www`,
      `.pio`, `node_modules`, `firmware`, `docs/`, `AGENTS.md`.
- [ ] Репозиторий и `vuesp.json.name` начинаются с `vuesp.`, для нового
      проекта — lowercase, имена совпадают.
- [ ] `vuesp.json` лежит в корне default branch, `version: 1`,
      `repository` совпадает с URL; `summary`, `description` и
      `descriptionEn` заполнены.
- [ ] `cover` и `screenshots` — относительные PNG/JPEG/WebP внутри
      `github/images/`; SVG только в `github/images/<board>/` для `DOCS.md`.
- [ ] `vuesp.content.json` добавлен или статью можно собрать из README/DOCS;
- [ ] изображения статьи лежат в `content/images/` и имеют формат WebP;
- [ ] в `vuesp.json` указан `content` (если используется отдельный файл статьи);
- [ ] `links` содержит только HTTPS-ссылки.
- [ ] `template.source`/`template.commit` актуальны, `npm run sync:check`
      проходит.
- [ ] Версия `vuesp-components` из `vuesp` (сейчас `6.2.3`), версии
      прошивки и web актуальны; допустимое расхождение описано в README/DOCS.
- [ ] В `platformio.ini` только реальные env.
- [ ] Проект чист под целевой MCU: один env/`project.board`, нет веток и
      файлов других архитектур (`ESP8266`/`ESP32C3`/`pico32`/`ESP32S3`),
      лишних `boards/*.json`, `partitions*.csv`, `lib_deps`, `build_flags`;
      модули вне `features` не тянут код.
- [ ] Пины и ревизия платы зафиксированы в `hardware.pins`/`gpio.cpp` и `DOCS.md`.
- [ ] `protocol.h` обновлён, `npm run protocol` выполнен.
- [ ] `ConfigStore`/`Settings` версии подняты.
- [ ] Платовые порты и устройство не конфликтуют с display/SD/touch/сетью.
- [ ] Dashboard отражает все пользовательские I/O и ADC.
- [ ] `vue/json/suggestions.json` содержит только платовые функции и события, без глобальных `fade`/`udp`.
- [ ] `npm run config:check` и `npm run protocol` выполнены после правки YAML и suggestions.
- [ ] Стартовые примеры (`BYTECODE_EXAMPLES` из `vuesp-components/script/core` и `config/modules/*/examples/`) рабочие, с корректной полярностью.
- [ ] Ethernet/Modbus/RS485 проверены, если есть.
- [ ] `npm ci`, config:check, typecheck, lint, build-web, pio run, buildfs — успешно.
- [ ] Прошивка и FS залиты, железо проверено.
- [ ] README/DOCS актуальны, секреты не добавлены.
- [ ] `build/`, `node_modules/`, `data/www`, `.pio/` не закоммичены.
- [ ] Владение подтверждено через `ownerVerify`; после проверки код удалён.
- [ ] Старый проект/резервная копия сохранены.

## 10.1. Чек-лист обновления и миграции

Для обновления существующего проекта на актуальный шаблон. Пройти целиком;
неприменимый пункт отметить с причиной, а не пропускать.

### Backup и инвентаризация

- [ ] `git status --porcelain`; backup рабочего дерева (diff + tar без
      `node_modules`, `.pio`, `build`, `data/www`).
- [ ] Зафиксирована база (`.vuesp-sync.json → commit`,
      `vuesp.json → template.commit`) и целевой commit `vuesp`.
- [ ] Список локальных отличий от базы:
      `git diff --stat <base>..HEAD -- src scripts/defaults vue/json vue/src/pages vue/src/components vue/src/composables vue/src/lib README.md DOCS.md vuesp.json .github platformio.ini`.
- [ ] Понятно, какие файлы принадлежат проекту и не должны быть перетёрты:
      `vuesp.config.yaml`, `src/` (device/gpio/display/protocol), `scripts/defaults`,
      `vue/json`, `vue/src/pages/index.vue`, кастомные компоненты,
      `config/modules`, README/DOCS/`vuesp.json`, CI, `platformio.ini`, boards.

### Обновление

- [ ] `npm run sync:check` — прочитан план (`add`/`update`/`delete`/`conflict`).
- [ ] `conflict` — это локальные доработки; `sync --force` не используется.
- [ ] `npm run sync` → `git diff --stat`, просмотрено каждое изменение.
- [ ] При миграции чистой копией project-owned файлы сохранены и перенесены
      по одному с адаптацией под новое API.
- [ ] Кастомные пути защищены через `.vuesp-sync.json → exclude`
      (например, `vue/src/pages/index.vue`, `vue/src/components/<board>`).

### Чистота под целевой MCU

- [ ] `project.board` и env в `platformio.ini` — одна целевая платформа;
      env других MCU (`esp8266`, `pico32`, `esp32-c3-*`) удалены.
- [ ] В `src` нет веток и файлов чужих архитектур:
      `grep -rn "defined(ESP8266)\|ARDUINO_ESP32C3_DEV\|pico32\|ARDUINO_ARCH_AVR\|ESP32S3" src`.
      В платовых файлах (`src/device`, `src/gpio`, `src/display`, `src/bms`,
      `src/setup`) остаётся только целевая ветка; в общих файлах шаблона
      чужие ветки тоже удаляются. Если без ветки ломается сборка — оставить и
      отметить в отчёте.
- [ ] Удалены `boards/*.json`, `partitions*.csv`, `lib_deps` и `build_flags`
      для неиспользуемых плат/модулей.
- [ ] Модули, выключенные в `features` (display, modbus, ethernet, serial,
      discovery), не тянут код и зависимости.
- [ ] README/DOCS называют только фактический MCU и ревизию платы.
- [ ] CI-матрица содержит только эту платформу.

### `.gitignore`

- [ ] `.gitignore` из актуального `vuesp`, строки шаблона не удалены.
- [ ] Добавлены проектные исключения: `.opencode/`, `openspec/`,
      `/mklittlefs` при наличии бинаря.
- [ ] `git ls-files` не содержит `build/`, `data/www`, `.pio`,
      `node_modules`, `firmware`, `docs/`, `AGENTS.md`, `openspec/`,
      `.opencode/`.

### Dashboard и главная

- [ ] `vue/json/dashboard.json` содержит все пользовательские I/O и ADC;
      `id`/`args` ссылаются на актуальные gpio, нет устаревших `ports.N`.
- [ ] Служебные пины (дисплей, SD, тач, Ethernet, flash/PSRAM, UART) не
      выведены в dashboard.
- [ ] Read-only входы — `opts.disabled: 1`.
- [ ] `web.dashboard.cards` покрывает используемые типы; новые подписи есть в
      `ru.json`/`en.json`.
- [ ] Кастомная `index.vue` восстановлена и совместима с новым `IDevice`.
- [ ] Проверено через `npm run dev:mock` (+ `npm run screen`), `typecheck`,
      `build-web`.

### Скрипты

- [ ] `scripts/defaults/*.js` актуальны (id, полярность, порты).
- [ ] `vue/json/suggestions.json` содержит только платовые функции/события;
      глобальные (`fade`, `udp`, `btn*`) не дублируются.
- [ ] `vue/json/constants.json` и `config/modules/*/examples/` соответствуют YAML и новому API.
- [ ] Выполнены `npm run manifest`, `default-scripts`, `protocol` и их
      `:check`; `vue/public/default.json` обновлён.

### Порты и пины

- [ ] `ports[]` соответствует ревизии платы; `hardware.pins` — только для
      пинов из `ports[]`.
- [ ] Занятые пины помечены `PORT_NONE` + `GPIO_DISABLED_ON` и описаны в DOCS
      как «служебные».
- [ ] Вынесенные на клеммы/разъёмы пины есть в `ports[]` и в распиновке.
- [ ] После изменения состава/нумерации — `CONFIG_PORTS_VERSION` или сброс
      `ConfigStore`; сохранённые порты не перекрывают новые.
- [ ] Распиновка в DOCS совпадает с `ports[]` и `hardware.pins`.

### Генерация, CI и доки

- [ ] `config`, `protocol`, `data-schema`, `manifest` и `*:check` прошли;
      версии `SETTINGS_VERSION`/`CONFIG_*_VERSION` подняты при изменении
      формата.
- [ ] `platformio.ini` — только реальные env; CI-матрица и release
      соответствуют проекту.
- [ ] `vuesp-components`/`vuesp-struct` актуальны.
- [ ] README/DOCS/`vuesp.json`/`vuesp.content.json` обновлены; изображения
      WebP; битые пути удалены.

### Проверки и отчёт

- [ ] `npm ci`, все `*:check`, `typecheck`, `lint`, `test:script`,
      `build-web`, `pio run -e <env>`, `pio run -e <env> -t buildfs`.
- [ ] `git diff --stat` без build-мусора и generated-файлов, правленных
      руками.
- [ ] В ответе — отчёт по блокам ✅/⚠️/❌, что восстановлено вручную, что
      проверено на железе, что не коммитилось.

## 11. Типичные ошибки

- `sync` поверх грязного дерева без backup;
- копирование платового кода A6 в A16 без адаптации пинов/PCF/полярности;
- три отдельных `KEY.PORT` для RGB вместо одной атомарной команды;
- `get`/`set` dashboard-выражения с разбором hex/битовых масок;
- `ethEnabled`/`ethDhcp` в `Settings`, но `ETH.config` всегда статический;
- забыть `npm run protocol` после изменения `protocol.h`;
- file-зависимость `vuesp-components` без `npm run build` библиотеки;
- держать `data/www` и `build` в git;
- документация обещает RTC/DAC/RS232 на плате, где их нет;
- отдельная страница I/O, когда вся серия использует dashboard-карточки;
- дублирование глобальных suggestions (`fade`, `udp`, `btn*`) в каждом проекте;
- устаревшие примеры с `$v0` вместо `$u0`;
- примеры, которые при `boot` сразу включают выходы или реле;
- `sync --force` или копирование шаблона поверх проекта: теряются главная,
  dashboard, скрипты и пины;
- `hardware.pins` для пина, которого нет в `ports[]` (override не добавит порт);
- занятый пин оставлен пользовательским или выведен в dashboard;
- после перенумерации пинов остались `ports.N` в dashboard и старый
  `ConfigStore`;
- `.gitignore` переписан с нуля: в репозиторий попали `build/`, `data/www`,
  `.opencode/`, `openspec/`, бинарь `mklittlefs`;
- в одноплатном проекте остались env и ветки кода других MCU
  (`ESP8266`/`ESP32C3`/`pico32`), их `boards/partitions/lib_deps`.
