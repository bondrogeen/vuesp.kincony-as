import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { registerHooks } from 'node:module';
import { fileURLToPath, pathToFileURL } from 'node:url';

import Queue from '../assets/js/queue.ts';
import type { TMessage } from '../generated/protocol.ts';

const here = path.dirname(fileURLToPath(import.meta.url));
const srcRoot = path.resolve(here, '..');
const projectRoot = path.resolve(srcRoot, '..');

const fileCandidate = (target: string): string | null => {
  if (fs.existsSync(target) && fs.statSync(target).isFile()) return target;
  if (fs.existsSync(`${target}.ts`)) return `${target}.ts`;
  const index = path.join(target, 'index.ts');
  return fs.existsSync(index) ? index : null;
};

const insideSrc = (url?: string): boolean => Boolean(url && url.startsWith(pathToFileURL(srcRoot).href));

/**
 * Vite resolves the `@/` alias and extensionless imports, while Node's native
 * type stripping does not. The store modules are therefore loaded through a
 * small resolver that only rewrites paths inside `src/`.
 */
registerHooks({
  resolve(specifier, context, nextResolve) {
    const base = specifier.startsWith('@/')
      ? path.join(srcRoot, specifier.slice(2))
      : specifier.startsWith('.') && insideSrc(context.parentURL)
        ? fileURLToPath(new URL(specifier, context.parentURL))
        : null;
    if (base) {
      const resolved = fileCandidate(base);
      if (resolved) return { url: pathToFileURL(resolved).href, shortCircuit: true };
    }
    return nextResolve(specifier, context);
  },
});

const { createPinia, setActivePinia } = await import('pinia');
setActivePinia(createPinia());

const { struct } = await import('../assets/js/index.ts');
const { KEY } = await import('../generated/protocol.ts');
const { useWebSocketStore } = await import('./WebSocketStore.ts');
const { useWebSocket } = await import('./WebSocket.ts');
const { reconnectDelay } = await import('../composables/useSocket.ts');

const schema = JSON.parse(fs.readFileSync(path.join(projectRoot, 'public/default.json'), 'utf8')) as {
  struct: Parameters<typeof struct.init>[0];
};
struct.init(schema.struct);

const message = (key: number, object: object): TMessage => ({ key, object }) as unknown as TMessage;

interface IFakeSocket {
  readyState: number;
  sent: ArrayBuffer[];
  send(buffer: ArrayBuffer): void;
}

const fakeSocket = (readyState: number = WebSocket.OPEN): IFakeSocket => ({
  readyState,
  sent: [],
  send(buffer: ArrayBuffer) {
    this.sent.push(buffer);
  },
});

test('struct encodes and decodes protocol frames', () => {
  const buffer = struct.set(KEY.INFO, { id: 42 });
  assert.ok(buffer instanceof ArrayBuffer);

  const decoded = struct.get(buffer);
  assert.equal(decoded?.key, KEY.INFO);
  assert.equal((decoded?.object as { id: number }).id, 42);
});

test('struct rejects truncated and unknown frames', () => {
  // Mirrors the try/catch in WebSocket.onmessage: a web build paired with older
  // firmware must ignore frames it cannot decode instead of crashing.
  assert.throws(() => struct.get(new Uint8Array([KEY.INFO]).buffer));
  assert.throws(() => struct.get(new Uint8Array([250]).buffer));
});

test('reconnectDelay backs off exponentially and caps at 30s', () => {
  assert.equal(reconnectDelay(0), 1000);
  assert.equal(reconnectDelay(1), 2000);
  assert.equal(reconnectDelay(4), 16000);
  assert.equal(reconnectDelay(5), 30000);
  assert.equal(reconnectDelay(50), 30000);
});

test('Queue rate-limits outbound frames instead of buffering until OPEN', async () => {
  const calls: number[] = [];
  const started = Date.now();
  const queue = new Queue<number>(30, (value) => calls.push(value));

  queue.add(1);
  queue.add(2);
  queue.add(3);
  // The first frame goes out immediately, the rest are spaced by the interval.
  assert.deepEqual(calls, [1]);

  await new Promise((resolve) => setTimeout(resolve, 120));
  assert.deepEqual(calls, [1, 2, 3]);
  assert.ok(Date.now() - started >= 60);
});

test('WebSocket.onSend writes one encoded frame to an open socket', () => {
  const store = useWebSocket();
  store.$reset();
  const socket = fakeSocket();
  store.socket = socket as unknown as WebSocket;
  store.pingDevice = 1;
  store.pingClient = 2;

  store.onSend(KEY.INFO);

  assert.equal(socket.sent.length, 1);
  // A key-only frame is a request: one byte with the protocol index.
  assert.equal(socket.sent[0].byteLength, 1);
  assert.equal(new DataView(socket.sent[0]).getUint8(0), KEY.INFO);
});

test('WebSocket.onSend skips a closed socket and a stale connection', () => {
  const store = useWebSocket();
  store.$reset();

  const closed = fakeSocket(WebSocket.CLOSED);
  store.socket = closed as unknown as WebSocket;
  store.onSend(KEY.INFO);
  assert.equal(closed.sent.length, 0);

  const open = fakeSocket();
  store.socket = open as unknown as WebSocket;
  store.pingDevice = 0;
  store.pingClient = 60000; // a minute without a pong counts as disconnected
  store.onSend(KEY.INFO);
  assert.equal(open.sent.length, 0);
});

test('WebSocketStore.onMessage applies the expected state slice for each key', () => {
  const store = useWebSocketStore();
  store.$reset();

  store.onMessage(message(KEY.SETTINGS, { wifiSsid: 'lab' }));
  assert.equal(store.settings.wifiSsid, 'lab');

  store.onMessage(message(KEY.PORT, { gpio: 5, value: 1 }));
  assert.equal(store.main.ports['5'].value, 1);

  store.onMessage(message(KEY.MODBUSBANK, { start: 10, count: 2, quality: 1, cells: [7, 8] }));
  assert.equal(store.main.bank[10], 7);
  assert.equal(store.main.bank[11], 8);

  store.onMessage(message(KEY.MESSAGE, { type: 2, index: 3, text: 'hello' }));
  assert.equal(store.message.text, 'hello');
  assert.equal(store.main.slots[3].text, 'hello');

  store.onMessage(message(KEY.INFO, { id: 99 }));
  assert.equal(store.main.info.id, 99);
});

test('WebSocketStore.onMessage tolerates keys outside the store switch', () => {
  const store = useWebSocketStore();
  store.$reset();
  const before = store.main.info.id;

  assert.doesNotThrow(() => {
    store.onMessage(message(KEY.SCRIPTSTATUS, { requestId: 1, result: 0 }));
    store.onMessage(message(KEY.FILES, { count: 0 }));
    store.onMessage(message(KEY.SCAN, {}));
  });
  assert.equal(store.main.info.id, before);
});

test('WebSocketStore.subscribe delivers raw messages until unsubscribed', () => {
  const store = useWebSocketStore();
  store.$reset();
  const received: TMessage[] = [];
  const unsubscribe = store.subscribe((value) => received.push(value));

  const status = message(KEY.SCRIPTSTATUS, { requestId: 1, result: 0 });
  store.onMessage(status);
  store.onMessage(message(KEY.FILES, { count: 0 }));
  store.onMessage(message(KEY.SCAN, {}));

  assert.equal(received.length, 3);
  // Consumers get the decoded frame untouched, including keys the store ignores.
  assert.equal(received[0], status);
  assert.equal(received[1].key, KEY.FILES);
  assert.equal(received[2].key, KEY.SCAN);

  unsubscribe();
  store.onMessage(message(KEY.SCRIPTSTATUS, { requestId: 2, result: 0 }));
  assert.equal(received.length, 3);
});
