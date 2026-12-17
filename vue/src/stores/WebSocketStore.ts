import { defineStore } from 'pinia';
import { useWebSocket } from '@/stores/WebSocket';
import { KEY } from '@/generated/protocol';
import type { IModbusBank, TKey } from '@/generated/protocol';
import { useAppStore } from './AppStore.ts';

import type { TMessage } from '@/types';
import type { IWebSocketStore, IPort, IDallas, IProgress, IMessage, IDiscovery, IInfo, IDevice, IBuffer, IEvent, IModbus, IModbusProfile, IModbusRaw, ISerialPort, ISettings } from '@/types';
import { applyBankRange, rebuildVars } from '@/utils/modbusBank';

type TMessageListener = (message: TMessage) => void;

/** Non-reactive listener registry: transport consumers subscribe here instead of the event bus. */
const messageListeners = new Set<TMessageListener>();

const initialState = (): IWebSocketStore => ({
  main: {
    ports: {},
    info: {
      id: 0,
      firmware: [],
      totalBytes: 0,
      usedBytes: 0,
      uptime: 0,
      date: 0,
      name: '',
      board: 0,
      freeHeap: 0,
      minFreeHeap: 0,
      maxBlock: 0,
      stackFree: 0,
      fragmentation: 0,
      loopLastUs: 0,
      loopMaxUs: 0,
      loopP95Us: 0,
      loopCount: 0,
      clients: 0,
      scripts: 0,
      peers: 0,
      wifi: 0,
      diagnostics: 0,
      ethernet: 0,
      ethSpeed: 0,
      ethIp: [0, 0, 0, 0],
    },
    device: {
      command: 0,
      analog: 0,
      now: 0,
      list: 0,
      message: '',
      micLevel: 0,
      irCode: 0,
      irCount: 0,
      rgbBottom: '',
      rgbTop: '',
      beepCount: 0,
      volume: 100,
      micGain: 16,
    },
    serialport: {
      command: 0,
      status: 0,
      enabled: 1,
      baud: 9600,
      dataBits: 8,
      parity: 0,
      stopBits: 1,
      flags: 0,
      rxCount: 0,
      txCount: 0,
      rxLen: 0,
      txLen: 0,
      rx: [],
      tx: [],
    },
    buffer: { empty: 0, head: 0, tail: 0, count: 0, data: [] },
    event: { command: 0, subCommand: 0, value1: 0, value2: 0, name: '' },
    modbus: {
      command: 0,
      role: 0,
      address: 1,
      baud: 9600,
      dataBits: 8,
      parity: 0,
      stopBits: 1,
      txPin: 27,
      rxPin: 14,
      dePin: -1,
      status: 0,
      lastFunction: 0,
      lastAddress: 0,
      lastError: 0,
      requests: 0,
      errors: 0,
      point: 0,
      ok: 0,
      pad: [0, 0],
      value: 0,
      text: '',
    },
    modbusProfile: {
      command: 0,
      version: 1,
      deviceCount: 0,
      pointCount: 0,
      reserved: [0, 0],
      devices: [],
      points: [],
    },
    modbusRaw: {
      command: 0,
      slave: 1,
      function: 3,
      address: 0,
      length: 1,
      autoCrc: 1,
      request: [],
      requestLen: 0,
      response: [],
      responseLen: 0,
      status: 0,
      reserved: 0,
      elapsed: 0,
    },
    vars: {},
    bank: {},
    dallas: {},
    discovery: {},
    slots: {},
  },
  settings: {
    wifiDhcp: 1,
    wifiMode: 1,
    authMode: 1,
    version: 1,
    device: 0,
    wifiIp: [],
    wifiSubnet: [],
    wifiGateway: [],
    wifiDns: [],
    wifiSsid: '',
    wifiPass: '',
    authLogin: '',
    authPass: '',
    ethEnabled: 0,
    ethDhcp: 1,
    ethIp: [],
    ethSubnet: [],
    ethGateway: [],
    ethDns: [],
    discovery: 0,
    discoveryInterval: 5,
    discoveryPort: 0,
  },
  progress: { status: 0, empty: 0, size: 0, length: 0 },
  message: { type: 0, active: 0, handler: 0, date: 0, index: 0, id: 0, len: 0, text: '' },
});

export const useWebSocketStore = defineStore('webSocketStore', {
  state: initialState,
  actions: {
    SET_SETTINGS(value: ISettings) {
      this.settings = value;
    },
    SET_PROGRESS(value: IProgress) {
      this.progress = value;
    },
    CLEAR_PROGRESS() {
      this.progress = { status: 0, empty: 0, size: 0, length: 0 };
    },
    SET_PORT(port: IPort) {
      const gpio = port.gpio.toString();
      this.main.ports[gpio] = port;
    },
    SET_DALLAS(data: IDallas) {
      const name = (data.address || []).map((i) => (i < 16 ? `0${i.toString(16)}` : i.toString(16))).join('');
      this.main.dallas[name] = data;
    },
    SET_DISCOVERY(data: IDiscovery) {
      const id = data.id.toString(16);
      this.main.discovery[id] = data;
    },
    SET_INFO(value: IInfo) {
      this.main.info = value;
    },
    SET_DEVICE(value: IDevice) {
      this.main.device = value;
    },
    SET_SERIALPORT(value: ISerialPort) {
      this.main.serialport = value;
    },
    SET_MODBUS(value: IModbus) {
      this.main.modbus = value;
    },

    SET_MODBUSBANK(value: IModbusBank) {
      const bank = { ...this.main.bank };
      for (let i = 0; i < value.count && i < value.cells.length; i++) {
        bank[value.start + i] = value.cells[i];
      }
      this.main.bank = bank;
      this.main.vars = applyBankRange(this.main.modbusProfile, bank, this.main.vars, value.start, value.count, value.quality);
    },
    SET_MODBUSRAW(value: IModbusRaw) {
      this.main.modbusRaw = value;
    },
    SET_MODBUSPROFILE(value: IModbusProfile) {
      this.main.modbusProfile = value;
      this.main.vars = rebuildVars(value, this.main.bank);
    },

    SET_BUFFER(value: IBuffer) {
      this.main.buffer = value;
    },
    SET_EVENT(value: IEvent) {
      this.main.event = value;
    },
    SET_MESSAGE(message: IMessage) {
      this.message = message;
      const { type } = message;
      if (type === 1) {
        const appStore = useAppStore();
        appStore.setNotification(message)
      }
      if (type === 2) {
        const index = message.index;
        this.main.slots[index || 0] = message;
      }
    },
    onMessage(data: TMessage) {
      switch (data.key) {
        case KEY.SETTINGS:
          this.SET_SETTINGS(data.object);
          break;
        case KEY.PROGRESS:
          this.SET_PROGRESS(data.object);
          break;
        case KEY.PORT:
          this.SET_PORT(data.object);
          break;
        case KEY.DALLAS:
          this.SET_DALLAS(data.object);
          break;
        case KEY.DISCOVERY:
          this.SET_DISCOVERY(data.object);
          break;
        case KEY.MESSAGE:
          this.SET_MESSAGE(data.object);
          break;
        case KEY.INFO:
          this.SET_INFO(data.object);
          break;
        case KEY.DEVICE:
          this.SET_DEVICE(data.object);
          break;
        case KEY.SERIALPORT:
          this.SET_SERIALPORT(data.object);
          break;
        case KEY.MODBUS:
          this.SET_MODBUS(data.object);
          break;
        case KEY.MODBUSPROFILE:
          this.SET_MODBUSPROFILE(data.object);
          break;
        case KEY.MODBUSRAW:
          this.SET_MODBUSRAW(data.object);
          break;
        case KEY.MODBUSBANK:
          this.SET_MODBUSBANK(data.object);
          break;
        case KEY.BUFFER:
          this.SET_BUFFER(data.object);
          break;
        case KEY.EVENT:
          this.SET_EVENT(data.object);
          break;
        default:
          break;
      }
      this.notify(data);
    },
    subscribe(listener: TMessageListener): () => void {
      messageListeners.add(listener);
      return () => {
        messageListeners.delete(listener);
      };
    },
    notify(data: TMessage) {
      for (const listener of messageListeners) listener(data);
    },
    onSend(key: TKey | number, object?: object) {
      const store = useWebSocket();
      store.onSend(key, object);
    },
  },
});
