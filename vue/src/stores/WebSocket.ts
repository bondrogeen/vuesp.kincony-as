import type { IWebSocket, TMessage } from '../types/types.ts';
import { KEY, MODULES } from '@/generated/protocol';
import type { TKey } from '@/generated/protocol';
import { compareSchemaMask } from '@/utils/schemaMask.ts';

import { defineStore } from 'pinia';
import { useWebSocketStore } from './WebSocketStore.ts';
import { useAppStore } from './AppStore.ts';

import { struct, event } from '@/assets/js/';

const log = (...arg: any) => (process.env.NODE_ENV === 'development' ? console.log(arg) : null);

// Both warnings are reported once per page session: a mismatched device keeps
// sending the same frames, and repeating the message would flood the console.
let maskReported = false;
let decodeReported = false;

const listOrDash = (modules: readonly string[]): string => (modules.length ? modules.join(', ') : '—');

const reportSchemaMask = (missing: string[], extra: string[]): void => {
  const details = `нет в прошивке: ${listOrDash(missing)}; лишние: ${listOrDash(extra)}`;
  console.warn(
    `[ws] маска модулей не совпадает: веб-сборка ждёт [${listOrDash(MODULES)}], устройство отдаёт другую конфигурацию (${details}). Кадры могут не декодироваться.`,
  );
  const app = useAppStore();
  if (typeof app.setNotification === 'function') {
    app.setNotification({ color: 2, text: `Схема протокола не совпадает с прошивкой (${details}).` });
  }
};

const initialState = (): IWebSocket => ({
  socket: null,
  pingClient: 5000,
  pingDevice: 0,
  isInit: false,
  infoLoaded: false,
});

export const useWebSocket = defineStore('webSocket', {
  state: initialState,
  actions: {
    init() {
      this.infoLoaded = false;
      this.onSend(KEY.INFO);
      event.emit('init');
      this.isInit = true;
    },
    requestInfo() {
      if (!this.socket || this.socket.readyState !== WebSocket.OPEN) return;
      const buffer = struct.set(KEY.INFO);
      if (buffer) this.socket.send(buffer);
    },
    onopen() {
      this.pingDevice = Date.now();
      this.pingClient = Date.now();
      this.init();
      event.emit('connected', true);
    },
    onmessage(message: MessageEvent) {
      this.pingDevice = Date.now();
      if (message.data instanceof ArrayBuffer) {
        // A web build can be paired with other firmware during a partial
        // update: compare the module masks first, so a mismatch is explained
        // instead of only surfacing as undecodable frames.
        if (!maskReported) {
          maskReported = true;
          const deviceModules = useAppStore().modules;
          const check = compareSchemaMask(MODULES, Array.isArray(deviceModules) ? deviceModules : []);
          if (check.missing.length || check.extra.length) reportSchemaMask(check.missing, check.extra);
        }

        // Ignore frames whose struct layout does not match, but say why once.
        let data: TMessage | undefined;
        try {
          data = struct.get(message.data) as TMessage;
        } catch (error) {
          if (!decodeReported) {
            decodeReported = true;
            console.warn(
              '[ws] кадр не декодирован: схема протокола не совпадает с прошивкой/веб-сборкой. Кадры пропускаются до совпадения версий.',
              error,
            );
          }
          return;
        }
        if (data) {
          const { object, key } = data;
          if (key !== KEY.PING) log(object, key);
          if (key === KEY.INFO) this.infoLoaded = true;
          useWebSocketStore().onMessage(data);
        }
      }
    },
    onclose(data: any) {
      event.emit('connected', false);
      log(data);
    },
    onerror(data: any) {
      event.emit('connected', false);
      log(data);
    },
    onSend(key: TKey | number, object?: object) {
      log(key, object);
      if (this.socket && this.socket.readyState === WebSocket.OPEN && this.isConnect) {
        const buffer = struct.set(key, object as Record<string, unknown> | undefined);
        if (buffer) this.socket.send(buffer);
      }
    },
    onPing() {
      this.pingClient = Date.now();
    },
  },
  getters: {
    isConnect: (state) => state.pingClient - state.pingDevice < 30000,
  },
});
