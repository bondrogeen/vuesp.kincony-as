// AUTO-GENERATED from vuesp.config.yaml — do not edit by hand.
// Run: node scripts/generators/config.mjs

export const VUESP_CONFIG = {
  "version": 1,
  "project": {
    "name": "vuesp.kincony-as",
    "board": "esp32-s3",
    "buildProfile": "standard",
    "firmwareVersion": "6.10.0",
    "deviceName": "vuesp.kincony-as"
  },
  "features": {
    "dashboard": true,
    "discovery": true,
    "ethernet": false,
    "modbus": false,
    "script": true,
    "serial": false,
    "storage": true
  },
  "network": {
    "wifi": {
      "dhcp": true,
      "ip": [
        192,
        168,
        1,
        12
      ],
      "subnet": [
        255,
        255,
        255,
        0
      ],
      "gateway": [
        192,
        168,
        1,
        1
      ],
      "dns": [
        8,
        8,
        8,
        8
      ],
      "ssid": "",
      "password": ""
    },
    "ethernet": {
      "enabled": false,
      "dhcp": true,
      "ip": [
        192,
        168,
        1,
        13
      ],
      "subnet": [
        255,
        255,
        255,
        0
      ],
      "gateway": [
        192,
        168,
        1,
        1
      ],
      "dns": [
        8,
        8,
        8,
        8
      ]
    },
    "auth": {
      "enabled": true,
      "login": "admin",
      "password": "admin"
    },
    "discovery": {
      "enabled": true,
      "interval": 5,
      "port": 12345
    }
  },
  "logging": {
    "level": 3
  },
  "storage": {
    "fs": true,
    "sd": {
      "enabled": true,
      "bus": "spi",
      "cs": 13,
      "clk": 0,
      "cmd": 0,
      "d0": 0,
      "frequency": 4000
    }
  },
  "script": {
    "maxCodeBytes": 512,
    "cacheSlots": 6,
    "maxSavedScripts": 15,
    "maxScripts": 15,
    "maxContexts": 15,
    "stackSize": 64,
    "scratchBytes": 256,
    "maxCallDepth": 4,
    "vars": {
      "u": 10,
      "i": 10,
      "f": 5,
      "s": 2,
      "a": 5,
      "p": 40,
      "e": 4,
      "c": 4
    },
    "maxStringLen": 32,
    "maxArrayLen": 64,
    "maxPwmValue": 255,
    "maxExternalFunctions": 16,
    "maxFunctionParams": 5,
    "maxCallParams": 4,
    "maxEventParams": 4,
    "varPoolBytes": 3072,
    "instrPerTick": 32,
    "usPerTick": 300,
    "updateBudgetUs": 3000,
    "events": [
      {
        "id": 1,
        "name": "btn",
        "args": [
          "gpio",
          "value"
        ],
        "params": 2,
        "description": "button edge",
        "requires": null
      },
      {
        "id": 2,
        "name": "btn_c",
        "args": [
          "gpio",
          "value",
          "count"
        ],
        "params": 3,
        "description": "button click",
        "requires": null
      },
      {
        "id": 3,
        "name": "btn_l",
        "args": [
          "gpio",
          "value"
        ],
        "params": 2,
        "description": "button long press",
        "requires": null
      },
      {
        "id": 4,
        "name": "btn_r",
        "args": [
          "gpio",
          "value"
        ],
        "params": 2,
        "description": "button hold repeat",
        "requires": null
      },
      {
        "id": 5,
        "name": "ir",
        "args": [
          "code"
        ],
        "params": 1,
        "description": "NEC IR code",
        "requires": null
      },
      {
        "id": 6,
        "name": "time",
        "args": [
          "hours",
          "minutes"
        ],
        "params": 2,
        "description": "uptime clock",
        "requires": null
      },
      {
        "id": 7,
        "name": "record_done",
        "args": [
          "ok"
        ],
        "params": 1,
        "description": "recording finished",
        "requires": null
      },
      {
        "id": 8,
        "name": "play_done",
        "args": [
          "ok"
        ],
        "params": 1,
        "description": "playback finished",
        "requires": null
      },
      {
        "id": 10,
        "name": "udp",
        "args": [
          "peer",
          "type",
          "size"
        ],
        "params": 3,
        "description": "UDP packet",
        "requires": null
      }
    ],
    "functions": [
      {
        "id": 1,
        "name": "fade",
        "minArgs": 3,
        "maxArgs": 3,
        "ret": "int",
        "description": "PWM fade",
        "requires": null
      },
      {
        "id": 2,
        "name": "udp",
        "minArgs": 2,
        "maxArgs": 2,
        "ret": "int",
        "description": "send UDP data",
        "requires": null
      },
      {
        "id": 3,
        "name": "beep",
        "minArgs": 1,
        "maxArgs": 2,
        "ret": "int",
        "description": "speaker tone frequency and duration",
        "requires": null
      },
      {
        "id": 4,
        "name": "micLevel",
        "minArgs": 0,
        "maxArgs": 0,
        "ret": "uint",
        "description": "microphone level 0..100",
        "requires": null
      },
      {
        "id": 5,
        "name": "irCode",
        "minArgs": 0,
        "maxArgs": 0,
        "ret": "uint",
        "description": "last NEC IR code",
        "requires": null
      },
      {
        "id": 6,
        "name": "rgb",
        "minArgs": 2,
        "maxArgs": 4,
        "ret": "int",
        "description": "set RGB strip color",
        "requires": null
      },
      {
        "id": 8,
        "name": "udpData",
        "minArgs": 1,
        "maxArgs": 1,
        "ret": "any",
        "description": "read UDP payload",
        "requires": null
      },
      {
        "id": 9,
        "name": "play",
        "minArgs": 1,
        "maxArgs": 2,
        "ret": "int",
        "description": "play WAV/MP3 file from storage",
        "requires": null
      },
      {
        "id": 10,
        "name": "playStop",
        "minArgs": 0,
        "maxArgs": 0,
        "ret": "int",
        "description": "stop WAV playback",
        "requires": null
      },
      {
        "id": 11,
        "name": "record",
        "minArgs": 0,
        "maxArgs": 2,
        "ret": "int",
        "description": "start WAV recording",
        "requires": null
      },
      {
        "id": 12,
        "name": "recordStop",
        "minArgs": 0,
        "maxArgs": 0,
        "ret": "int",
        "description": "stop WAV recording",
        "requires": null
      },
      {
        "id": 14,
        "name": "ds",
        "minArgs": 1,
        "maxArgs": 1,
        "ret": "float",
        "description": "Dallas temperature",
        "requires": null
      },
      {
        "id": 15,
        "name": "dsCount",
        "minArgs": 0,
        "maxArgs": 0,
        "ret": "uint",
        "description": "Dallas sensor count",
        "requires": null
      }
    ]
  },
  "web": {
    "pages": {
      "gpio": true,
      "settings": true,
      "storage": true
    },
    "dashboard": {
      "cards": [
        "button",
        "date",
        "dimmer",
        "info",
        "input",
        "list",
        "chart",
        "palette"
      ]
    },
    "locales": [
      "ru",
      "en"
    ],
    "menu": [
      {
        "name": "menu.home",
        "icon": "home",
        "path": "/"
      },
      {
        "name": "menu.dashboard",
        "icon": "dashboard",
        "path": "/dashboard/"
      },
      {
        "name": "menu.script",
        "icon": "script",
        "path": "/script/"
      },
      {
        "name": "menu.settings",
        "icon": "settings",
        "path": "/device/settings/"
      },
      {
        "name": "menu.fs",
        "icon": "storage",
        "path": "/device/storage/"
      },
      {
        "name": "GPIO",
        "icon": "gpio",
        "path": "/device/gpio/"
      }
    ]
  }
} as const;

export const VUESP_FEATURES = VUESP_CONFIG.features;
export const VUESP_STORAGE = VUESP_CONFIG.storage;
export const VUESP_PAGES = VUESP_CONFIG.web.pages;
export const VUESP_MENU = VUESP_CONFIG.web.menu;
