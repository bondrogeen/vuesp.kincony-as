# Features and module configuration

The template ships the full feature set. Features are enabled or disabled in
[`vuesp.config.yaml`](./vuesp.config.yaml); the generator derives firmware build
filters, web pages, menu, locales and protocol-facing config from it.

The module registry is [`config/modules/*.yaml`](./config/modules);
`config/modules.generated.json` is its generated mirror for the generators. A
module declares its protocol structs in its own manifest
(`firmware.protocol { file, structs }`), and the generator includes them into
`src/generated/protocol.modules.h` for the enabled modules only.

## Base

Always present:

```text
firmware  main, config/ConfigStore, const, data, device, diag, eeprom, files,
          gpio, init, libs, pages, setup, tasks, utils, webserver
web       app shell, router, stores, composables, base pages
          (home, device settings/storage/gpio)
```

## Modules

There are exactly seven modules: `script`, `modbus`, `serial`, `discovery`,
`dashboard`, `ethernet` and `storage`.

| Module | Firmware | Web | Default |
| --- | --- | --- | --- |
| `script` | `src/runner` | `/script/` studio, compiler, script composables | on |
| `serial` | `src/serial` | `/device/serial/` UART2 console | off |
| `modbus` | `src/modbus` | Modbus service page, register map, frame helpers | off |
| `discovery` | `src/discovery` | Discovery settings card | on |
| `dashboard` | — | `/dashboard/` cards and editor | on |
| `ethernet` | `src/init` | Settings → Ethernet card | off |
| `storage` | `src/storage` | `/device/storage/` file manager, LittleFS and optional SD card | on |

The LittleFS file manager is **base**, not a module: `/device/storage/` is
registered through `web.pages.storage` (on by default), the `storage.*` locales
always ship, and the `/api/fs` routes are compiled in regardless of `features`. The
`storage` module covers **SD-card support only** — `src/storage`
(`sd_manager`, `storage_web`), `/api/sd/*`, the SD card on the page, `sd.*` locales
and `VUESP_STORAGE_SD`; see [`config/modules/storage.yaml`](./config/modules/storage.yaml).

Disable a module in YAML:

```yaml
features:
  modbus: false
  serial: false
  discovery: false
  dashboard: false
```

Then regenerate:

```bash
cd vue
npm run config
npm run build-web
cd ..
pio run
```

What happens:

- disabled firmware modules are excluded from `build_src_filter`;
- guarded includes/calls are compiled out with `#if VUESP_*`;
- disabled top-level pages are excluded from the router;
- disabled service pages are removed from `servicePages.ts`;
- disabled menu items and locale sections disappear;
- disabled dashboard card types are filtered out of `default.json`.

Menu composition: `dashboard`, `script` and `serial` add menu items; `modbus`
adds a service page only and is not a menu item.

Source files are **not deleted**. The module simply leaves the build and the web
composition. A separate export/prune mode can produce a physically trimmed
project later.

## Enabling Modbus

Modbus is off by default because the profile and receive buffers take about
21 KB of static RAM, which is too much for ESP8266.

```yaml
project:
  board: esp32

features:
  modbus: true
```

Then:

```bash
cd vue
npm run config
cd ..
pio run
```

Rules:

- Modbus is allowed only on `esp32`, `pico32` and `esp32-c3-devkitm-1`;
- `features.modbus: true` on `esp8266` is a generation error;
- ESP8266 can be forced for debugging with `VUESP_MODBUS_ALLOW_ESP8266=1`
  (`src/const/features.h`); this is a debug override, not a supported release
  configuration;
- the generated `build_src_filter` includes `src/modbus` only when enabled;
- TX/RX/DE pins remain runtime settings in the UI; `DE = -1` means auto-direction.

### Modbus map

The fixed slave map is generated from `config/modbus/map.yaml`:

```yaml
hardware:
  role: slave          # off | slave | master (default for a fresh config)
  rx: 27
  tx: 14
  de: -1
  coils:    { count: 6, source: output, invert: true, label: modbus.kcRelays }
  discretes: { count: 6, source: input,  invert: true, label: modbus.kcInputs }
  adc: [{ gpio: 36, register: 2 }]
  dac: [{ gpio: 25, register: 3 }]
  system:
    - { register: 0, source: inputMask, label: modbus.inputMask }
    - { register: 3, source: dac, index: 0, access: rw, label: modbus.dac }

bank:
  start: 100
  count: 128
```

`npm run config` writes `src/generated/modbusMap.h` (firmware tables),
`src/generated/modbusMapConfig.h` (default role/pins) and
`vue/src/generated/modbusMap.json` (web bundle). `config:check` verifies all
three.

Rules:

- hardware `coils`/`discretes` are exposed as FC `01`/`02` and appear in the
  register map; `label` is optional and falls back to `modbus.coils` /
  `modbus.discretes`;
- `system` sources: `firmware`, `uptime`, `address`, `baud`, `role`,
  `lastError`, `requests`, `errors`, `rtc`, `inputMask`, `outputMask`,
  `input`, `output`, `inputRaw`, `outputRaw`, `adc`, `dac`, `port`;
- `access: rw` is supported for `system` entries with source `dac` or `port`;
- `system` entries may span several registers with `count > 1`; for `adc`/`dac`,
  `index` is the first element of the block;
- `bank` is the universal raw 16-bit register bank shared by slave and master:
  only `start` and `count` live in YAML; value types are chosen by the script
  with `DEF_MB_*`;
- all bank cells are read-only for Modbus until the script calls
  `mbWritable(start, count)` (or `mbWritable(start, count, false)`);
- script functions: `mbRead(address, type, count?)`,
  `mbWrite(address, type, value, count?)`, `mbWritable(start, count,
  enabled?)`, `mbQuality(address)`; `STR` and `RAW` require an explicit
  `count`; addresses below `bank.start` read system registers;
- events `modbus_read(address, count, fc)` and `modbus_write(address, count,
  fc)` are emitted for both roles; `modbus_error(address, error)` for master
  failures;
- the runtime master profile has devices and points only; each point stores
  its cached value in the bank at `local`;
- `ModbusVar`/`ModbusVarValue` and the `var()`/`modbus()` script functions are
  gone;
- board-specific PCF/relay/DAC code lives in the device project behind
  `modbusBoardReadInput`, `modbusBoardReadOutput`, `modbusBoardWriteOutput`,
  `modbusBoardRead*Raw` and `modbusBoardWriteAnalog`;
- the runtime master profile stays editable and is not stored in `map.yaml`.

Example: expose a temperature and let the script update it every second, then
accept a setpoint write from Modbus:

```js
// 100..115 read-only; 116..227 writable by Modbus.
mbWritable(116, 16);

$u0 = 0;
on('time', () => {
  $u0 = $u0 + 1;
  mbWrite(100, DEF_MB_U16, $u0);
  log('modbus bank', 100, $u0);
});

on('modbus_read', (address, count, fc) => {
  log('modbus read', address, count, fc);
});

on('modbus_write', (address, count, fc) => {
  log('modbus write', address, count, fc);
});
```

## Enabling the serial console

The serial module is a real UART2 console (not the old demo page). It is off by
default and available on `esp32`/`pico32`.

```yaml
project:
  board: esp32

features:
  serial: true

hardware:
  serial:
    rx: 16
    tx: 17
```

Rules:

- `hardware.serial.rx` and `tx` are required when the module is enabled;
- `features.serial: false` excludes `src/serial`, the service page, the menu
  item and the `serial` locale section;
- the `SerialPort` key/struct stay in the protocol even when the module is off,
  so the binary layout is stable;
- the console is available in the menu as `/device/serial/` when enabled;
- serial commands run over UART2 and the USB serial port:
  `VUESP:PING`, `VUESP:INFO`, `VUESP:SCAN`, `VUESP:SET`, `VUESP:ETH*`.

## Enabling Ethernet

Ethernet is an optional ESP32/PICO32 module (LAN8720). It is off by default.

```yaml
project:
  board: esp32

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

network:
  ethernet:
    enabled: true
    dhcp: true
    ip: 192.168.1.13
    subnet: 255.255.255.0
    gateway: 192.168.1.1
    dns: 8.8.8.8
```

Rules:

- allowed only on `esp32` and `pico32`; on `esp8266`/`esp32-c3-devkitm-1`
  generation fails;
- `hardware.ethernet.mdc` and `mdio` are required when the module is enabled;
- `network.ethernet` only supplies `Settings` defaults; runtime state lives in
  **Settings → Ethernet** (`settings.ethEnabled`);
- `Settings` and `Info` always carry Ethernet fields, so the web/firmware binary
  layout stays stable even when the module is off;
- the firmware code is guarded by `#if VUESP_ETHERNET`, so a disabled module
  adds no flash;
- serial commands: `VUESP:ETH`, `VUESP:ETHSET<TAB>ip<TAB>gateway<TAB>mask`,
  `VUESP:ETHDHCP`.

## Pins

Use `hardware.pins` for overrides of the board port table:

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

Overrides are applied at boot before `ConfigStore` is read. Saved port settings
on the device win. If a GPIO is not present in the board table, the override is
ignored.

## Module registry

`config/modules/*.yaml` is the only module registry. `config/modules.generated.json`
is a generated mirror that the generators read. A module's protocol structs live
in its own directory and are declared in its manifest
(`firmware.protocol { file, structs }`); the generator collects them into
`src/generated/protocol.modules.h` for enabled modules only.

## Known issues

- `vuesp-create` does not read `config/modules/*.yaml` yet;
- `platformio.ini` is a shell; generated values live in `platformio.generated.ini`;
- `dashboard.json` instances remain content; YAML controls available card types;
- `hardware.pins` is an override list, not a full board pin table.
