# Vuesp project configuration — спецификация

Статус: implemented (phase 1–3 + constructor preview). Документ описывает текущую архитектуру и границы следующих этапов.

Реализовано: `vuesp.config.yaml`, модульные дескрипторы, генерация C++/TS, web-композиция, firmware `build_src_filter`, `default_envs`, `[common]`, overrides пинов, `config/modules.generated.json`, `config/project.resolved.json` и `config:preview`.

Не реализовано: web-конструктор, чтение модульных дескрипторов внешним `vuesp-create`, полная генерация `platformio.ini`, генерация экземпляров `dashboard.json`.

## Практическая инструкция

### Главное правило

Все пользовательские настройки живут в одном файле в корне проекта:

```text
vuesp.config.yaml
```

Порядок работы:

```bash
cd vue

npm run config         # сгенерировать C++/TS/меню/фильтры из YAML
npm run config:check   # проверить, что generated-файлы актуальны
npm run config:preview # посмотреть итоговый resolved JSON
```

Дальше — сборка:

```bash
npm run build-web      # только web UI
npm run build          # web + прошивка
```

Или только прошивка:

```bash
cd ..
pio run
```

`pio run` без `-e` собирает плату, выбранную в `project.board`. Другой env можно указать явно:

```bash
pio run -e esp32
```

### 1. Что где менять

| Что нужно | Где менять |
|---|---|
| Плата | `project.board` |
| Версия прошивки | `project.firmwareVersion` |
| Имя устройства | `project.deviceName` |
| Включить/выключить модуль | `features.*` |
| Wi-Fi, IP, auth | `network.*` |
| Уровень логов | `logging.level` |
| Лимиты скриптов | `script.*` |
| События скриптов | `script.events` |
| Внешние функции скриптов | `script.functions` |
| Переопределить пин | `hardware.pins` |
| Пункты меню | `web.menu` |
| Базовые страницы | `web.pages` |
| Типы dashboard-карточек | `web.dashboard.cards` |
| Языки | `web.locales` |

### 2. Сменить плату

```yaml
project:
  board: esp32
```

Допустимые значения:

```text
esp8266
esp32
pico32
esp32-c3-devkitm-1
```

После изменения:

```bash
cd vue
npm run config
cd ..
pio run
```

Что произойдёт:

- `platformio.generated.ini` получит `default_envs = esp32`;
- `pio run` без `-e` соберёт ESP32;
- `pio run -e esp8266` всё ещё можно использовать для другой платы.

Если `project.board: esp8266`, а `features.modbus: true`, генератор выдаст ошибку: Modbus на ESP8266 не поддерживается.

### 3. Сменить версию и имя устройства

```yaml
project:
  firmwareVersion: "6.2.0"
  deviceName: "vuesp."
```

Что произойдёт:

- `firmwareVersion` попадёт в generated `[common]` и в `DEF_DEVICE_FIRMWARE`;
- `deviceName` попадёт в `DEF_DEVICE_NAME` и в `Info.name` без суффикса;
- chip ID хранится отдельно в `Info.id`;
- setup-AP и hostname получают `<deviceName>-<ID>` (например, `vuesp.kc868-a6-C49279`), чтобы несколько плат одной модели различались;
- web UI в demo-режиме тоже возьмёт версию из YAML.

`project.name` — это имя проекта, а не имя устройства. Для прошивки используй `deviceName`.

### 4. Включить или выключить модуль

```yaml
features:
  script: true
  modbus: false
  serial: true
  discovery: true
  dashboard: true
  storage: true
```

После изменения:

```bash
cd vue
npm run config
npm run build-web
cd ..
pio run
```

| Модуль | Если выключить |
|---|---|
| `script` | `src/runner` не компилируется, `/api/vm/*` отключаются, страница `/script/` и `scriptStudio`-локали исчезают |
| `modbus` | `src/modbus` не компилируется, `/device/modbus/` исчезает, `modbus`-локаль исчезает |
| `serial` | `src/serial` не компилируется, страница `/device/serial/`, меню и локаль исчезают |
| `discovery` | `src/discovery` не компилируется, `DEF_DISCOVERY=0`, карточка Discovery скрывается в настройках |
| `dashboard` | страница `/dashboard/` и меню исчезают |
| `storage` | `src/storage` не компилируется, SD-блок, `/api/sd/*` и локали `sd` исчезают; файловый менеджер LittleFS остаётся — страница `/device/storage/`, локали `storage.*` и `/api/fs` работают всегда |

Файлы физически не удаляются. Модуль просто исключается из сборки и веб-композиции.

### 5. Сменить Wi-Fi, IP, auth, discovery

```yaml
network:
  wifi:
    dhcp: true
    ip: 192.168.1.12
    subnet: 255.255.255.0
    gateway: 192.168.1.1
    dns: 8.8.8.8
    ssid: ""
    password: ""
  ethernet:
    enabled: true
    dhcp: true
    ip: 192.168.1.13
    subnet: 255.255.255.0
    gateway: 192.168.1.1
    dns: 8.8.8.8
  auth:
    enabled: true
    login: admin
    password: admin
  discovery:
    enabled: true
    interval: 5
    port: 12345
```

Это **дефолты для сборки**, а не runtime-настройки. Если на устройстве уже сохранены настройки через UI, они имеют приоритет.

После изменения:

```bash
cd vue
npm run config
cd ..
pio run
```

### 5.1. Ethernet (только ESP32 с RMII PHY)

Ethernet — отдельный модуль. На ESP8266 и ESP32-C3 он не собирается.

```yaml
features:
  ethernet: true

hardware:
  ethernet:
    phy: LAN8720
    addr: 0
    mdc: 23
    mdio: 18
    power: -1
    clock: gpio17_out
```

- `hardware.ethernet` задаёт PHY и пины; `mdc`/`mdio` обязательны при
  `features.ethernet: true`;
- `network.ethernet` задаёт дефолты `Settings` (enabled, DHCP, IP);
- пользователь может выключить Ethernet в **Settings → Ethernet** без
  пересборки: прошивка не вызывает `ETH.begin`, карточка остаётся доступной;
- при сохранении сетевых настроек устройство перезагружается;
- статус (`link`, скорость, текущий IP) приходит в `Info` и показывается в
  карточке Ethernet;
- для настройки по serial: `VUESP:ETH`, `VUESP:ETHSET<TAB>ip<TAB>gateway<TAB>mask`,
  `VUESP:ETHDHCP`.

Поля `ethEnabled/ethDhcp/ethIp/...` и `Info.ethernet/ethSpeed/ethIp` остаются
в бинарном протоколе даже при выключенном модуле. Это нужно, чтобы прошивка и
web собирались с одинаковой раскладкой структур; сама логика Ethernet под
`#if VUESP_ETHERNET`, поэтому при выключенном модуле код в прошивку не попадает.

При обновлении прошивки с 6.2.x `SETTINGS_VERSION` меняется на `1236`, поэтому
`Settings` (Wi-Fi, auth, discovery, Ethernet) один раз сбрасывается в дефолты.
Настройки портов в `ConfigStore` (`/tmp/config.bin`) это не затрагивает.

### 5.2. Serial-консоль (UART2, только ESP32/PICO32)

Serial — это реальная консоль UART2 с web-терминалом, а не demo-страница.

```yaml
features:
  serial: true

hardware:
  serial:
    rx: 16
    tx: 17
```

- `rx`/`tx` обязательны при `features.serial: true`;
- при выключении модуля `src/serial`, страница `/device/serial/`, пункт меню и
  секция локали `serial` исключаются;
- `KEY_SERIALPORT`/`SerialPort` остаются в протоколе для стабильной раскладки;
- команды по UART2 и USB: `VUESP:PING`, `VUESP:INFO`, `VUESP:SCAN`,
  `VUESP:SET`, `VUESP:ETH*`;
- адрес, скорость, чётность и стоп-биты настраиваются в UI и хранятся в
  `ConfigStore`.

### 5.3. Файловый менеджер и SD-карта

Модуль `storage` включает SD-карту на аппаратном SPI. Файловый менеджер
LittleFS — базовая страница (по `web.pages.storage`): его настройка `storage.fs`
от фичи не зависит и по умолчанию включена.

```yaml
features:
  storage: true

storage:
  fs: true
  sd:
    enabled: true
    bus: spi        # spi | mmc (SD_MMC, только ESP32)
    cs: 4           # для spi
    # clk: 14       # для mmc
    # cmd: 15
    # d0: 2
    # frequency: 4000
```

- `fs` — карточка LittleFS (работает и без фичи `storage`, по умолчанию `true`);
  `sd.enabled` — карточка SD-карты (требует `features.storage: true`);
- `sd.bus` — `spi` (CS) или `mmc` (SD_MMC 1-bit, только ESP32, пины `clk`/`cmd`/`d0`);
- `sd.frequency` — частота SD_MMC в кГц, по умолчанию 4000;
- `storage.sd.enabled: true` при `features.storage: false` — ошибка конфигурации;
  при включённой фиче нужно включить хотя бы `storage.fs` или `storage.sd.enabled`;
- при `features.storage: false` не компилируется `src/storage`, исчезают SD-блок
  и локали `sd`; файловый менеджер LittleFS остаётся — страница, локали
  `storage.*` и `/api/fs` работают всегда;
- базовый endpoint `/api/fs` остаётся всегда: его используют загрузка dashboard и
  файлы GPIO;
- SD-адаптер берёт состояние из `/api/sd/info`, поэтому общая структура `Device`
  не меняется;
- форматирование SD доступно на ESP8266 (SdFat, SPI); на ESP32 и SD_MMC кнопка скрыта;
- drag & drop переносит файлы между внутренней памятью и SD-картой, `/api/copy`
  копирует каталоги рекурсивно.

### 6. Сменить уровень логов

```yaml
logging:
  level: 2
```

| Уровень | Что пишет |
|---|---|
| `0` | тихо |
| `1` | ошибки и boot |
| `2` | события и жизненный цикл скриптов |
| `3` | подробно, включая порты и data |

Для CI можно переопределить флагом:

```bash
pio run -e esp8266 -D VUESP_LOG_LEVEL=0
```

### 7. Сменить профиль и лимиты скриптов

```yaml
project:
  buildProfile: standard
```

| Профиль | `maxCodeBytes` | `cacheSlots` |
|---|---|---|
| `basic` | 256 | 12 |
| `standard` | 512 | 6 |
| `pro` | 1024 | 3 |

Лимиты можно задать явно:

```yaml
script:
  maxCodeBytes: 512
  cacheSlots: 6
  stackSize: 64
  scratchBytes: 256
  maxStringLen: 32
  maxArrayLen: 64
  maxEventParams: 4
  varPoolBytes: 3072
```

Важно:

- `maxCodeBytes` — только `256`, `512` или `1024`;
- `cacheSlots` — от 1 до 15;
- `cacheSlots * maxCodeBytes` не больше 12 КиБ;
- `varPoolBytes` — минимум 2048, по умолчанию 3072, кратно 8. Пул делится
  между загруженными скриптами.

Если в `script` заданы явные `maxCodeBytes`/`cacheSlots`, они переопределяют профиль. Если хочешь чистые значения профиля — удали эти два поля из `script`.

Полный список лимитов:

```yaml
script:
  maxCodeBytes: 512
  cacheSlots: 6
  maxSavedScripts: 15
  maxScripts: 15
  maxContexts: 15
  stackSize: 64
  scratchBytes: 256
  maxCallDepth: 4
  vars:
    u: 10
    i: 10
    f: 5
    s: 2
    a: 5
    p: 40
    e: 4
    c: 4
  maxStringLen: 32
  maxArrayLen: 64
  maxPwmValue: 255
  maxExternalFunctions: 16
  maxFunctionParams: 5
  maxCallParams: 4
  maxEventParams: 4
  varPoolBytes: 3072
  instrPerTick: 32
  usPerTick: 300
  updateBudgetUs: 3000
```

После изменения:

```bash
cd vue
npm run config
cd ..
pio run
```

### 8. Добавить событие скрипта

Пример: событие `time` с двумя аргументами.

```yaml
script:
  events:
    - id: 6
      name: time
      args: [hours, minutes]
      description: "device uptime clock"
```

Правила:

- `id` уникален и не меняется после публикации;
- `name` — lowercase, стабильное имя;
- `args` — до 4 аргументов;
- `requires: modbus` — если событие относится к Modbus.

После изменения:

```bash
cd vue
npm run config
npm run build-web
cd ..
pio run
```

В студии появится:

```js
on('time', (hours, minutes) => {
  log('time', hours, minutes);
});
```

Но **эмиттер события всё равно пишется в C++**. Например, в `loop()`:

```cpp
bytecodeService.vm().emitEvent("time", 2, hours, minutes);
```

Не вызывай эмиттер из ISR.

### 9. Добавить внешнюю функцию скрипта

```yaml
script:
  functions:
    - id: 6
      name: temp
      minArgs: 0
      maxArgs: 0
      ret: float
      description: "read temperature"
```

Правила:

- `id` уникален и стабилен;
- `minArgs <= maxArgs`;
- `ret` — `int`, `uint`, `float`, `string`, `array`, `none` или `any`;
- `ret: any` — для функций с динамическим типом, например `udpData(type)`;
- `requires: modbus` — для Modbus-функций.

Обработчик получает аргументы и заполняет `result`:

```cpp
bool tempHandler(uint8_t paramCount, const Value* params, Value& result, void*) {
  if (paramCount != 1) return false;
  if (params[0].type != VAL_UINT) return false;
  if (params[0].uintVal > 39) return false;

  result.type = VAL_FLOAT;
  result.floatVal = readTemperature(params[0].uintVal);
  return true;
}
```

Проверяйте `paramCount`, тип аргумента и границы. `return false` — ошибка
времени выполнения. Не блокируйте loop и не делайте тяжёлых аллокаций.

После изменения:

```bash
cd vue
npm run config
npm run build-web
cd ..
pio run
```

Саму функцию и её регистрацию всё равно нужно написать в прошивке, например:

```cpp
bytecodeService.vm().registerFunction(6, tempHandler);
```

Проверка: `/api/vm/capabilities` показывает функцию, редактор подсказывает её,
скрипт компилируется и запускается.

### 9.1. Константы скриптов

Константы для редактора и декомпилятора лежат в `vue/json/constants.json`.
Файл автоматически объединяется в `default.json`, отдельный запрос к прошивке
не нужен.

```json
{
  "items": {
    "DEF_MODE_AUTO": { "value": "auto" },
    "DEF_UDP_UINT": { "value": 2, "group": "udp", "description": "uint32" }
  },
  "args": {
    "udpData": ["udp"]
  }
}
```

- имя начинается с `DEF_`;
- `value` — число, строка или boolean;
- `type` можно указать явно: `int`, `uint`, `float`, `string`, `bool`;
- `result` — `number`, `string` или `array`; используется для проверки результата `udpData(<константа>)`;
- `group` связывает константу с аргументом функции;
- `args` задаёт группу для аргумента: `"udpData": ["udp"]`;
- `description` — необязательный короткий текст.

После изменения:

```bash
cd vue
npm run config
npm run protocol
```

### 9.2. Data provider

`DataRegistry` находится внутри `BytecodeService`. Прошивка регистрирует
структуры, а VM читает и пишет поля через внутренний provider:

```cpp
bytecodeService.addData("device", &device, kDeviceFields, kDeviceFieldCount);
bytecodeService.addData("info", &infoFS, kInfoFields, kInfoFieldCount);
```

Своя структура:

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

Поля и доступ задаются в `src/data/DataSchema.h`. После изменения:

```bash
cd vue
npm run data-schema
```

`$info.date` — writable `uint32`; остальные поля `$info` read-only.

### 10. Переопределить пин

```yaml
hardware:
  pins:
    - id: led
      gpio: 13
      mode: pwm
      value: 255
      interrupt: change
      button: true
```

| Поле | Значение |
|---|---|
| `id` | человекочитаемое имя |
| `gpio` | номер GPIO |
| `mode` | `input`, `input_pullup`, `output`, `output_open_drain`, `pwm`, `onewire`, `adc`, `dac` |
| `value` | начальное значение, необязательно |
| `interrupt` | `off`, `rising`, `falling`, `change` |
| `disabled` | `true/false` |
| `button` | `true/false`, включает обработку кнопки |

Важно:

- это **overrides** поверх штатной таблицы портов платы;
- применяются при старте **до** чтения `ConfigStore`;
- сохранённые на устройстве настройки портов имеют приоритет;
- если такого GPIO нет в таблице платы, override игнорируется.

Если на устройстве уже сохранены порты, YAML-изменение может не проявиться. Тогда нужно сбросить конфигурацию портов или изменить их через UI.

### 11. Меню, страницы, dashboard, языки

```yaml
web:
  menu:
    auto: true
    extra:
      - name: menu.custom
        icon: star
        path: /custom/
  pages:
    gpio: true
    settings: true
    storage: true
  dashboard:
    cards:
      - button
      - date
      - dimmer
      - info
      - input
      - list
      - chart
  locales:
    - ru
    - en
```

Что происходит:

- `menu.auto: true` собирает базовое меню из включённых модулей;
- `menu.extra` добавляет свои пункты;
- `pages` управляет базовыми service-страницами;
- `dashboard.cards` задаёт доступные типы карточек;
- выключенные типы карточек вырезаются из `default.json`;
- `locales` задаёт языки.

Сами экземпляры dashboard-карточек остаются в `vue/json/dashboard.json`. YAML управляет только доступными типами.

### 12. Что генерируется и что нельзя править руками

После `npm run config` появляются/обновляются:

```text
src/generated/vuespConfig.h
src/generated/scriptManifest.h
src/generated/gpioConfig.h
config/modules.generated.json
config/project.resolved.json
platformio.generated.ini
vue/src/generated/vuespConfig.ts
vue/src/generated/modules.ts
vue/src/generated/servicePages.ts
vue/src/generated/dashboardCards.ts
vue/src/generated/dashboardTypes.json
vue/src/generated/pages.json
vue/src/generated/localeSections.json
vue/json/menu.json
vuesp.config.schema.json
```

Эти файлы **не редактируются вручную**. Их перезапишет генератор.

Менять нужно только:

```text
vuesp.config.yaml
config/modules/*.yaml        # если добавляешь новый модуль
config/modbus/map.yaml       # карта Modbus slave/system
vue/json/dashboard.json      # контент карточек
vue/json/locales/*.json      # тексты локалей
```

### 13. Быстрая шпаргалка

| Хочу | Меняю | Запускаю |
|---|---|---|
| Другую плату | `project.board` | `npm run config`, `pio run` |
| Другой IP | `network.wifi.ip` | `npm run config`, `pio run` |
| Выключить Modbus | `features.modbus: false` | `npm run config`, `npm run build-web`, `pio run` |
| Изменить карту Modbus | `config/modbus/map.yaml` | `npm run config`, `npm run build-web`, `pio run` |
| Включить Ethernet | `features.ethernet`, `hardware.ethernet`, `network.ethernet` | `npm run config`, `npm run build-web`, `pio run` |
| Добавить событие | `script.events` | `npm run config`, `npm run build-web` |
| Добавить функцию | `script.functions` | `npm run config`, `npm run build-web` |
| Изменить лимит кэша | `script.cacheSlots` | `npm run config`, `pio run` |
| Переопределить пин | `hardware.pins` | `npm run config`, `pio run` |
| Добавить пункт меню | `web.menu.extra` | `npm run config`, `npm run build-web` |
| Убрать тип карточки | `web.dashboard.cards` | `npm run config`, `npm run build-web` |
| Посмотреть итоговый конфиг | — | `npm run config:preview` |

### 14. Частые ошибки

**Изменил YAML, а ничего не поменялось.**
Нужно запустить `cd vue && npm run config`. `pio run` сам YAML не читает.

**`config:check` говорит, что файлы устарели.**
Запусти `npm run config`.

**Modbus не включается на ESP8266.**
Это запрещено. Выбери `esp32`, `pico32` или `esp32-c3-devkitm-1`.

**Ethernet не включается на ESP8266/ESP32-C3.**
Это запрещено: нужен ESP32 или PICO32 с RMII PHY и явные `mdc`/`mdio` в
`hardware.ethernet`.

**Serial не включается на ESP8266/ESP32-C3.**
Модуль использует UART2 и доступен только на `esp32`/`pico32`; нужны
`hardware.serial.rx/tx`.

**Пин не применился.**
Скорее всего, на устройстве уже сохранены порты в `ConfigStore`. Сохранённые настройки имеют приоритет. Сбрось порты или измени их через UI.

**Страница выключенного модуля всё ещё открывается.**
Для верхнеуровневых страниц (`/script/`, `/dashboard/`) route исключается. Для service-страниц (`/device/modbus/`, `/device/serial/`) показывается `pageNotFound`.

**Изменил generated-файл, и изменения пропали.**
Так и должно быть. Правь `vuesp.config.yaml` и запускай `npm run config`.

### 15. Скрипты: сохранение и запуск

- **Save** сохраняет только активный скрипт. Остальные записи пака остаются
  без изменений, но файл `/www/scripts.bc` перезаписывается целиком.
- Несохранённые изменения видны по янтарной левой точке вкладки; статус
  вкладки доступен по наведению мыши. В шапке статусы скрипта не дублируются.
- При переключении вкладки, reload, создании нового скрипта или загрузке
  примера с несохранёнными изменениями открывается диалог «Внимание» с
  выбором «Сохранить» или «Не сохранять».
- Кнопка **Save** неактивна, если изменений нет.
- В тулбаре доступны **Import** (`.js`, `.txt`, `.vjs`) и **Download**
  (экспорт текущего исходника в `.js`). Рядом с деталями есть иконка-ссылка
  на `https://docs.vuesp.ru/vuesp/scripts/`.
- Если нажать play на вкладке с несохранёнными изменениями, студия сначала
  сохранит скрипт и затем запустит его.
- Состояния вкладки: `Running` — VM реально выполняет скрипт, `Loaded` —
  скрипт в кэше и ждёт событий, `Completed` — короткий зелёный индикатор после
  успешного запуска мгновенного скрипта.
- После завершения скрипта прошивка сама отправляет `ScriptStatus` по
  WebSocket (`requestId = 0`), поэтому кнопка play/stop и цвет вкладки
  обновляются без ручного refresh.
- Логи по умолчанию свёрнуты. Если панель закрыта и приходит новый лог,
  иконка `Logs` становится циановой и коротко дёргается; при открытии панели
  индикатор сбрасывается.
- Количество сохранённых скриптов и число слотов кэша показывается в
  метриках настроек. Значения берутся из `/api/vm/capabilities`, fallback — из
  `script.maxSavedScripts` и `script.cacheSlots` в YAML.
- Максимальная длина имени скрипта — 15 символов; вкладки сохраняют
  гибкую ширину, а тулбар использует фиксированную, чтобы заголовок не «прыгал».
- Переменные `$u/$i/$f/$s/$a` локальны для загруженного скрипта; одинаковые
  имена в разных скриптах — разные переменные. `$p` остаются общими.
- Память под локальные переменные ограничена `script.varPoolBytes` (по
  умолчанию 3072 B, минимум 2048 B).
- Компоненты студии скриптов (`ScriptStudio*`, диалоги) и Modbus
  (`Modbus*`) лежат в `vuesp-components@6`; приложение содержит только
  состояние, WebSocket и бизнес-логику.
- Перед обновлением прошивки или файловой системы студия предупреждает:
  сохраните скрипты через **Download**, иначе при обновлении LittleFS они
  могут быть потеряны.


### 15.1. Скрипты по умолчанию

Исходники лежат в `scripts/defaults/*.js`. Сборка пака:

```bash
cd vue
npm run default-scripts
```

Генератор компилирует скрипты и пишет `src/generated/defaultScripts.h`.
Прошивка записывает встроенный пак в `/www/scripts.bc` только если пака
и резервной копии `.bak` ещё нет. Поэтому обновление прошивки не затирает
пользовательские скрипты, а после форматирования LittleFS дефолты
восстанавливаются. `boot` запускается автоматически; он загружает
`gpio_events` с обработчиками `btn_c/btn_l/btn_r`, а `gpio_demo` можно
запустить вручную из студии. В примерах используется GPIO13; замените его
на выходной GPIO своей платы.

### 16. Границы текущей версии

Пока не реализовано:

- web-конструктор с формой и preview;
- чтение `config/modules/*.yaml` внешним `vuesp-create`;
- полная генерация `platformio.ini`;
- генерация экземпляров `dashboard.json`;
- полная генерация таблицы портов платы — сейчас только overrides.

## 1. Зафиксированные решения

| Решение | Значение |
|---|---|
| Формат пользовательского файла | YAML |
| Объём | все пользовательские настройки проекта |
| Расположение | корень репозитория |
| Generated-файлы | генерируются, вручную не редактируются |
| Режим конструктора | конфигурирует текущий шаблон |

## 2. Цели

1. Один понятный вход для пользователя: `vuesp.config.yaml`.
2. Один источник истины для прошивки, веба, документации и конструктора.
3. Валидация до сборки: диапазоны, зависимости, конфликты пинов, стабильные id.
4. Управление веб-частью: включение/выключение модулей, страниц, пунктов меню, dashboard-карточек и локалей.
5. Основа для веб-конструктора: машиночитаемая схема, каталог модулей и компонентов, preview изменений.
6. Воспроизводимость: одинаковый YAML даёт одинаковые generated-файлы и сборку.
7. Совместимость с текущим шаблоном и device-проектами.

## 3. Границы

### Входит в YAML

- плата, профиль сборки, имя проекта;
- включённые модули;
- пины и шины;
- сетевые дефолты, auth, discovery;
- уровень логов;
- лимиты скриптового движка;
- события и внешние функции скриптов;
- состав web UI: страницы, меню, dashboard-карточки, локали;
- флаги и параметры модулей.

### Не входит в YAML

- wire-структуры и id сообщений из `src/const/protocol.h`;
- размеры массивов внутри wire-структур;
- секреты и реальные IP устройства (только дефолты);
- тексты локалей и содержимое dashboard как контент;
- код Vue-компонентов и C++-модулей;
- SDK- и board-константы.

`protocol.h` остаётся ручным контрактом. Его enum'ы и struct-метаданные могут экспортироваться в TypeScript, но не редактируются из конструктора.

## 4. Термины

- **Модуль** — функциональный блок: `script`, `modbus`, `serial`, `discovery`, `dashboard`.
- **Страница** — route и Vue-страница.
- **Service page** — страница внутри `/device/:page`, например `settings`, `gpio`, `modbus`.
- **Компонент** — элемент каталога: dashboard-карточка, service-блок, widget.
- **Экземпляр** — выбранный пользователем компонент с настройками.
- **Generated** — файл, который создаётся генератором и не редактируется вручную.

## 5. Файлы и каталоги

```text
vuesp.config.yaml              # единственный пользовательский файл
vuesp.config.schema.json       # генерируемая JSON Schema
config/
  modules/
    script.yaml                # дескриптор модуля
    modbus.yaml
    serial.yaml
    discovery.yaml
    dashboard.yaml
config/modules.generated.json  # каталог модулей для конструктора
config/project.resolved.json   # разрешённый проект для preview
platformio.generated.ini       # default_envs и build_src_filter
scripts/
  generators/
    config.mjs                 # YAML + modules -> generated; --check для CI
src/
  generated/
    vuespConfig.h              # флаги, дефолты, лимиты
    scriptManifest.h           # события, функции, лимиты VM
    gpioConfig.h               # overrides пинов из hardware.pins
vue/
  src/generated/
    vuespConfig.ts
    modules.ts
    servicePages.ts
    dashboardCards.ts
    pages.json                 # список страниц для Vite exclude
    localeSections.json        # какие секции локалей выключены
    dashboardTypes.json        # разрешённые типы dashboard-карточек
    routes.ts                  # (план) если уйдём от auto-routes
  json/
    menu.json                  # генерируется из YAML
    # dashboard.json пока остаётся ручным; генерация instances — позже
```

`src/const/protocol.h`, `src/const/protocol.generated.h`, `vue/src/generated/protocol.ts` остаются как есть.

## 6. `vuesp.config.yaml`

### 6.1. Пример

```yaml
# yaml-language-server: $schema=./vuesp.config.schema.json
version: 1

project:
  name: my-device
  board: esp8266
  buildProfile: standard
  firmwareVersion: "6.2.0"
  deviceName: "vuesp."

features:
  script: true
  modbus: false
  serial: false
  discovery: true
  dashboard: true
  ethernet: false  # только ESP32/pico32 с RMII PHY

hardware:
  pins:
    - id: led
      gpio: 13
      mode: output
  ethernet:          # нужно при features.ethernet: true
    phy: LAN8720
    addr: 0
    mdc: 23
    mdio: 18
    power: -1
    clock: gpio17_out
  serial:            # нужно при features.serial: true
    rx: 16
    tx: 17
  buses:
    modbus:
      tx: 17
      rx: 16
      de: -1

network:
  wifi:
    dhcp: true
    ip: 192.168.1.12
    subnet: 255.255.255.0
    gateway: 192.168.1.1
    dns: 8.8.8.8
    ssid: ""
    password: ""
  ethernet:
    enabled: true
    dhcp: true
    ip: 192.168.1.13
    subnet: 255.255.255.0
    gateway: 192.168.1.1
    dns: 8.8.8.8
  auth:
    enabled: true
    login: admin
    password: admin
  discovery:
    enabled: true
    interval: 5
    port: 12345

logging:
  level: 2

script:
  cacheSlots: 6
  maxCodeBytes: 512
  stackSize: 64
  scratchBytes: 256
  maxEventParams: 4
  events:
    - id: 1
      name: btn
      args: [gpio, value]
      description: button edge
    - id: 6
      name: time
      args: [hours, minutes]
      description: device uptime clock
  functions:
    - id: 1
      name: fade
      minArgs: 3
      maxArgs: 3
      ret: int
      description: PWM fade

web:
  menu:
    auto: true
  pages:
    gpio: true
    settings: true
    storage: true
  dashboard:
    cards:
      - button
      - dimmer
      - info
      - chart
  locales:
    - ru
    - en
```

### 6.2. Типы секций

| Секция | Назначение |
|---|---|
| `version` | версия формата YAML |
| `project` | имя, плата, профиль, версия прошивки |
| `features` | включённые модули |
| `hardware` | пины и шины |
| `network` | Wi-Fi, auth, discovery |
| `logging` | уровень логов |
| `script` | лимиты, события, функции |
| `web` | меню, страницы, dashboard, локали |

`project.board` валидируется, экспортируется в `VUESP_BOARD` и задаёт
`default_envs` в `platformio.generated.ini`. `project.firmwareVersion` и
`project.deviceName` попадают в generated `[common]` и в `DEF_DEVICE_*`.
Команда `pio run` без `-e` собирает выбранную плату; `pio run -e <env>`
по-прежнему переопределяет выбор.

`features` — основной переключатель модулей. Если модуль выключен, его страницы, меню, локали и компоненты не попадают в сборку, если пользователь явно не переопределил это в `web`.

`web.pages` управляет только базовыми страницами (`gpio`, `settings`, `storage`). Страницы модулей включаются и выключаются через `features`; переопределить страницу модуля через `web.pages` нельзя.

## 7. Схема модуля

Файл `config/modules/<id>.yaml`:

```yaml
id: modbus
version: 1

label:
  ru: Modbus RTU
  en: Modbus RTU
description:
  ru: Профиль, master/slave и регистры Modbus.
  en: Profile, master/slave and Modbus registers.

category: integration
default: false
removable: true

requires:
  board: [esp32, pico32, esp32-c3-devkitm-1]

firmware:
  files:
    - src/modbus
  srcFilter:
    exclude:
      - modbus/*
  protocol:
    # структуры протокола модуля; файл принадлежит только этому модулю
    file: src/modbus/protocol.h
    structs: [ModbusDevice, ModbusPoint, ModbusProfile, ModbusBank, ModbusRaw, Modbus]

web:
  servicePages:
    - modbus
  locales:
    - modbus
```

Макросы фич (`VUESP_<ID>`) генерируются из `features`; отдельного списка определений в дескрипторе модуля нет.

`firmware.protocol` — структуры протокола, которые объявляет модуль:

- `file` начинается с `src/` и существует; `structs` — непустой список имён;
- структуры лежат в каталоге модуля, одна структура — один владелец;
- генератор пишет `src/generated/protocol.modules.h` — по одному `#include` на включённый модуль, сортировка по `id`;
- `src/const/protocol.h` подключает этот файл внутри `#pragma pack(push, 1)`: сначала глобальные структуры, затем модульные по `id`;
- выключенный модуль не оставляет структур в `src/const/protocol.generated.h` и `vue/public/default.json`;
- `KEY_*` и enum-ы не фильтруются: пространство ключей — контракт маршрутизации.

host-сборка `data-schema` компилирует C++ с `-I src`, иначе `protocol.h` не находит сгенерированный модульный заголовок.

### 7.1. Поля модуля

| Поле | Обязательно | Назначение |
|---|---|---|
| `id` | да | стабильный kebab-case id |
| `version` | да | версия дескриптора |
| `label` | да | названия для UI |
| `description` | нет | описание для UI |
| `category` | да | `firmware`, `web`, `integration`, `example` |
| `default` | да | включать по умолчанию |
| `removable` | да | можно ли отключить модуль |
| `requires` | нет | `board`, `features` — ограничения по плате и другим модулям |
| `conflicts.features` | нет | несовместимые модули |
| `firmware` | нет | `files`, `srcFilter.exclude`, `protocol` |
| `web` | нет | `pages`, `servicePages`, `locales` |
| `script` | нет | `events`, `functions` для скриптового API модуля |
| `schema` | нет | зарезервировано, не используется |

### 7.2. Правила

- `id` не меняется после публикации.
- Модуль не удаляет файлы и не патчит чужие файлы.
- Пути в `firmware.files` проверяются генератором.
- Если модуль выключен, его `firmware` и `web` не применяются.
- `web.servicePages` — id сервисных страниц.
- `requires.features`/`conflicts.features` ссылаются на существующие модули.

### 7.3. Скриптовые ресурсы модуля

Если модуль даёт функции или события скриптам, они описываются в `script`:

```yaml
script:
  events:
    - id: 20
      name: modbus_read
      args: [address, count, fc]
      description: bank read / master poll update
  functions:
    - id: 9
      name: mbRead
      minArgs: 2
      maxArgs: 3
      ret: any
      description: read bank or system register
```

Генератор добавляет их в `scriptManifest.h`/`scriptManifest.ts` только когда модуль включён.

Рядом с дескриптором можно положить папку ресурсов:

```text
config/modules/modbus.yaml
config/modules/modbus/
  constants.json
  suggestions.json
  examples/
    manifest.yaml
    slave_bank.js
```

- `constants.json` — константы `DEF_*` и `args` для подсказок редактора;
- `suggestions.json` — дополнительные подсказки студии;
- `examples/manifest.yaml` — стартовые примеры:

```yaml
examples:
  - file: slave_bank.js
    name: modbus_slave
    default: true
    order: 10
```

- `default: true` — пример попадает в стартовый пак `/www/scripts.bc`;
- `default: false` — только в репозитории/для будущей студии;
- примеры не запускаются автоматически;
- если модуль выключен, его примеры, константы и подсказки не попадают в сборку;
- если у модуля есть `script`/константы/подсказки, но нет папки `examples`, генератор выдаёт предупреждение.

Старые примеры, уже сохранённые на устройстве, не удаляются при выключении модуля — они исчезнут только после сброса `/www/scripts.bc`.

## 8. Dashboard-карточки

Список доступных dashboard-карточек задан встроенным `DASHBOARD_COMPONENTS` в `scripts/generators/config.mjs`. Пользователь выбирает нужные `id` в `web.dashboard.cards`:

```yaml
web:
  dashboard:
    cards:
      - button
      - chart
```

Генератор проверяет `id` по встроенному списку и пишет `dashboardCards.ts` и `dashboardTypes.json`. Сам `dashboard.json` с экземплярами остаётся ручным; его генерация — следующий этап. Отдельного каталога `config/components` нет.

## 9. Генерация

### 9.1. Пайплайн

```text
vuesp.config.yaml
config/modules/*.yaml
        │
        ▼
scripts/generators/config.mjs
        │
        ├── src/generated/vuespConfig.h
        ├── src/generated/scriptManifest.h
        ├── src/generated/gpioConfig.h
        ├── vue/src/generated/vuespConfig.ts
        ├── vue/src/generated/modules.ts
        ├── vue/src/generated/servicePages.ts
        ├── vue/src/generated/dashboardCards.ts
        ├── vue/src/generated/pages.json
        ├── vue/src/generated/localeSections.json
        ├── vue/src/generated/dashboardTypes.json
        ├── vue/json/menu.json
        ├── config/modules.generated.json
        ├── config/project.resolved.json
        ├── platformio.generated.ini
        └── vuesp.config.schema.json
```

`vuesp.config.schema.json` строится из `vuesp.config.yaml` и дескрипторов `config/modules/*.yaml`. Он же используется редактором YAML и будущим конструктором.

### 9.2. C++

`src/generated/vuespConfig.h` содержит:

- `VUESP_*` feature flags;
- board id;
- сетевые дефолты;
- уровень логов;
- лимиты VM, если модуль `script` включён;
- стабильные id событий и функций, если они вынесены в YAML.

Правило: generated-заголовок использует `#ifndef`, чтобы `build_flags` могли переопределить значение для CI или отладочной сборки.

`src/const/define.h` и `src/const/features.h` включают generated-заголовок; значения берутся из него, а `build_flags` могут переопределить их.

### 9.3. Web

`vue/src/generated/vuespConfig.ts` — типизированный снимок YAML для UI.

`vue/src/generated/modules.ts` — список включённых модулей и их вклад в меню.

`vue/src/generated/servicePages.ts` — только включённые service-страницы.

`vue/src/generated/dashboardCards.ts` — только выбранные dashboard-карточки.

`vue/src/generated/pages.json` — список отключённых страниц для `unplugin-vue-router`:

```ts
VueRouter({
  routesFolder: 'src/pages',
  exclude: disabledPages.map((page) => `src/pages/${page}/**`),
})
```

`vue/json/menu.json` затем мержится в `public/default.json` существующим `protocol-and-json.js`. Dashboard пока остаётся ручным; его генерация — фаза 2.

### 9.4. Что коммитим

Рекомендация: generated-файлы коммитить, как сейчас `protocol.generated.h` и `protocol.ts`.

Причины:

- свежий клон собирается без обязательного шага генерации;
- diff показывает, что изменилось;
- CI может запускать `npm run config:check`.

Если generated-файлы решено не коммитить, `prebuild` обязан запускать генератор, а CI — `--check` после генерации.

### 9.5. Как данные YAML попадают в компоненты

Слои:

1. `vuesp.config.yaml` — единственный источник пользовательских настроек.
2. `vue/src/generated/vuespConfig.ts`, `modules.ts`, `scriptManifest.ts` —
   типизированный build-time снимок YAML.
3. `useProjectConfig()` — единая точка доступа для Vue-кода:
   `features`, `project`, `web`, `script`, `menu`, `pages`, лимиты.
4. Runtime-значения устройства (`/api/vm/capabilities`, `/api/vm/list`) имеют
   приоритет там, где пересекаются с build-time: например,
   `manifest.maxScripts` важнее `SCRIPT_LIMITS.maxSavedScripts`.
5. Презентационные компоненты получают значения через props от страницы,
   а не импортируют YAML/генератор напрямую.

Пример: страница скриптов берёт `maxScripts` из capabilities или YAML и
передаёт его в `ScriptStudioTabs` как prop. Новых полей в бинарный протокол
для этого не добавляется.

Не используем `vite define` для структурированного конфига: он плохо
типизируется и не даёт нормального дерева значений. `define` остаётся только
для простых build-констант вроде версии приложения.

## 10. Композиция web

### 10.1. Страницы и routes

- Включённые страницы попадают в `pages.json`.
- Отключённые страницы исключаются из `unplugin-vue-router`.
- Файлы страниц не удаляются.
- Для полностью управляемых routes предусмотрен будущий переход на generated `routes.ts`; на первом этапе достаточно `exclude`.

### 10.2. Service pages

`device/[page].vue` больше не импортирует все сервисы. Он использует `servicePages.ts`:

```ts
export const SERVICE_PAGES = {
  settings: ServiceSettings,
  gpio: ServiceGPIO,
};
```

Выключенный модуль не попадает в реестр и не попадает в бандл.

### 10.3. Меню

Меню собирается из:

- базовых пунктов (`home`, `settings`, `storage`, `gpio`);
- вкладов включённых модулей (`dashboard`, `script`, `serial`);
- `web.menu.extra` из YAML.

Дубли путей и имён — ошибка генерации. Modbus — service page, не пункт меню.

### 10.4. Dashboard

- `web.dashboard.cards` задаёт доступные типы карточек.
- Генератор собирает `dashboardCards.ts` и `dashboardTypes.json`.
- `dashboard.json` с экземплярами остаётся контентным файлом, но
  `protocol-and-json.js` вырезает из него карточки выключенных типов.
- `id` вне встроенного списка `DASHBOARD_COMPONENTS` — ошибка.
- Runtime-редактирование dashboard остаётся возможным; YAML задаёт доступный набор.

### 10.5. Локали

Генератор пишет `vue/src/generated/localeSections.json` со списком секций,
которые нужно выключить. `protocol-and-json.js` удаляет их из `default.json`.

Сейчас выключаются:

- `script` и `scriptStudio` при `features.script: false`;
- `serial` при `features.serial: false`;
- `modbus` при `features.modbus: false`.

Базовые секции (`menu`, `homePage`, `common` и т.п.) остаются всегда.

### 10.6. Добавление нового компонента

Scaffold — нереализованный будущий сценарий: сейчас каталога `src/modules` и scaffold нет. Планируемый вид:

```text
config/modules/my-widget.yaml
src/modules/my-widget/MyWidget.vue
src/modules/my-widget/index.ts
```

После этого `my-widget: true` в YAML включал бы компонент. Scaffold — отдельный сценарий конструктора.

## 11. Композиция firmware

### 11.1. Флаги

`vuespConfig.h` задаёт `VUESP_*`-флаги, которые используют существующие `#if` в `main.cpp`, `webserver.cpp`, `gpio.cpp` и других файлах.

### 11.2. Файлы

Для выключенных модулей предусмотрены два режима:

- **Обычная сборка:** файлы остаются, каталог исключается через
  `build_src_filter`, а код закрыт `#if VUESP_*`.
- **Prune/export:** файлы выключенных модулей физически удаляются из
  экспортируемого проекта. Пока не реализовано.

`platformio.generated.ini` содержит `build_src_filter`, который исключает
каталоги выключенных модулей. Сейчас это работает для `script`, `modbus` и
`discovery`: `runner/*`, `modbus/*` и `discovery/*` не компилируются, а
соответствующие include/вызовы закрыты `#if VUESP_*`. `serial` и `dashboard`
не имеют firmware-файлов и управляют только веб-частью.

### 11.3. Скриптовый манифест

Если `script` включён, `src/generated/scriptManifest.h` собирается из
`script.events`, `script.functions` и лимитов.

Если `script` выключен:

- `src/runner` исключается из `build_src_filter`;
- generated `scriptManifest.h` может оставаться на диске, но не компилируется;
- веб-страница, меню и локали скриптов выключаются генератором.

### 11.4. Пины

`hardware.pins` — это overrides поверх штатной таблицы портов платы, а не
полная замена таблицы. Они применяются при старте до чтения `ConfigStore`:
сохранённые на устройстве настройки портов имеют приоритет.

Поля: `id`, `gpio`, `mode`, `value`, `interrupt`, `disabled`, `button`.
Если GPIO нет в таблице платы, override игнорируется.

## 12. Валидация

### 12.1. JSON Schema

`vuesp.config.schema.json` проверяет:

- типы и обязательные поля;
- enum-значения;
- диапазоны;
- неизвестные ключи.

### 12.2. Семантические проверки

- `features` ссылается на известные модули;
- обязательные поля module descriptors (`id`, `label`, `category`);
- зависимости и конфликты модулей;
- совместимость модуля с платой;
- уникальность GPIO и конфликты назначения;
- `hardware.pins` не содержит повторяющихся GPIO;
- `cacheSlots * maxCodeBytes <= 12 КиБ`;
- `maxCodeBytes` ∈ `{256, 512, 1024}`;
- `cacheSlots` ∈ `[1, 15]`;
- уникальные id событий и функций;
- `params <= 4`;
- `minArgs <= maxArgs <= 5`;
- уникальные пути меню и routes;
- наличие файлов локалей; id карточек — по встроенному списку;
- generated-файлы актуальны (`--check`).

### 12.3. Уровни

- **error** — сборка невозможна;
- **warning** — сборка возможна, но есть риск;
- **info** — подсказка конструктору.

## 13. Конструктор

1. Читает `vuesp.config.schema.json`, `config/modules.generated.json` и
   `config/project.resolved.json` (или получает его через `npm run config:preview`).
2. Показывает дерево: плата → модули → страницы → компоненты → пины → лимиты.
3. Валидирует в реальном времени.
4. Показывает preview:
   - какие страницы и меню появятся;
   - какие страницы и карточки попадут в бандл;
   - какие C++-флаги изменятся;
   - какие generated-файлы обновятся;
   - оценка размера и RAM.
5. Пишет `vuesp.config.yaml`.
6. Запускает `npm run config` и сборку.
7. Отдаёт `.bin`, LittleFS или создаёт ветку/PR в текущем шаблоне.

Конструктор не пишет произвольный Vue/C++ код. Он выбирает модули и карточки из доступных списков. Для нового кода используется scaffold-сценарий.

## 14. Экспорт и prune

Обычная сборка не удаляет исходники. Не реализовано. Планируемый режим export/prune — для скачивания «обрезанного» проекта. Prune:

- удаляет файлы выключенных модулей;
- удаляет их routes, меню, локали и компоненты;
- оставляет `vuesp.config.yaml` и generated-файлы;
- формирует standalone-проект для сборки.

Prune — отдельный режим, не часть `build`.

## 15. Миграция

### Фаза 1. Каркас

- `vuesp.config.yaml`;
- `scripts/generators/config.mjs` с режимом `--check`;
- `src/generated/vuespConfig.h`;
- `vue/src/generated/vuespConfig.ts`, `modules.ts`;
- перенос `define.h`, `features.h`, событий, функций и лимитов VM;
- меню и feature flags для web.

### Фаза 2. Web-композиция — реализовано

- `servicePages.ts`;
- `dashboardCards.ts`;
- `pages.json` + `exclude` в Vite;
- generated menu/dashboard;
- фильтрация локалей.

### Фаза 3. Модули прошивки — реализовано, кроме `vuesp-create`

- `config/modules/*.yaml` для `script`, `modbus`, `serial`, `discovery`, `dashboard`;
- `srcFilter`/prune;
- `#if VUESP_*` вокруг include и вызовов;
- `platformio.generated.ini` с `build_src_filter`;
- `vuesp-create` начинает читать module descriptors (следующий шаг).

### Фаза 4. Конструктор — schema/catalog/preview готовы, UI и сборка нет

- JSON Schema;
- каталог модулей; каталог компонентов не реализован;
- preview;
- сборка и выдача артефактов.

### Фаза 5. Экспорт — не реализовано

- prune;
- standalone ZIP;
- lock-файл версий шаблона.

## 16. Открытые вопросы

1. Генерируем ли `platformio.ini` целиком или только `default_envs`/`[common]`/`build_src_filter`?
2. Коммитим ли generated-файлы или генерируем перед каждой сборкой?
3. Когда переходим от `unplugin-vue-router` + `exclude` к generated `routes.ts`?
4. Нужен ли `vuesp.config.lock` для воспроизводимости версий шаблона и модулей?
5. Когда внешний `vuesp-create` начнёт читать `config/modules/*.yaml`?
6. Делаем ли отдельный export/prune для standalone-проекта?
