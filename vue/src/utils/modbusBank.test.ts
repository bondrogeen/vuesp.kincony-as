import test from 'node:test';
import assert from 'node:assert/strict';

import { applyBankRange, rebuildVars } from './modbusBank.ts';
import {
  MB_TYPE_FLOAT32,
  MB_TYPE_S16,
  MB_TYPE_STRING,
  MB_TYPE_U16,
  MB_TYPE_U32,
  mbRegisters,
} from './modbusCodec.ts';
import type { IModbusPoint, IModbusProfile, TCommand } from '../generated/protocol.ts';
import type { IModbusVarView } from '../types/types.ts';

const point = (id: string, local: number, type: number, extra: Partial<IModbusPoint> = {}): IModbusPoint => ({
  device: 0,
  id,
  name: `name-${id}`,
  fc: 3,
  address: 0,
  local,
  type,
  flags: 0,
  registers: 0,
  decimals: 0,
  scale: 0,
  offset: 0,
  unit: '',
  ...extra,
});

const profile = (points: IModbusPoint[], pointCount = points.length): IModbusProfile => ({
  command: 0 as TCommand,
  version: 1,
  deviceCount: 1,
  pointCount,
  reserved: [],
  devices: [],
  points,
});

/** A stale variable entry: the helpers must overwrite only the points they touch. */
const stale = (id: string, value = -1, quality = 9, updated = 7): IModbusVarView => ({
  id,
  name: 'stale',
  type: MB_TYPE_U16,
  unit: 'old',
  decimals: 9,
  value,
  text: 'old',
  quality,
  updated,
});

const closeTo = (actual: number, expected: number, eps = 1e-9): void => {
  const tolerance = eps * Math.max(1, Math.abs(expected));
  assert.ok(Math.abs(actual - expected) <= tolerance, `${actual} is not within ${tolerance} of ${expected}`);
};

// ------------------------------------------------------------------ applyBankRange

test('applyBankRange decodes every point that overlaps the changed range', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const b = point('b', 2, MB_TYPE_U16);
  const c = point('c', 10, MB_TYPE_U16);
  const vars = { a: stale('a'), b: stale('b'), c: stale('c') };
  const bank = { 0: 11, 2: 22, 10: 33 };

  // Registers 0..3 cover a and b, but not c at 10.
  const next = applyBankRange(profile([a, b, c]), bank, vars, 0, 4, 1, 1000);

  assert.equal(next.a.value, 11);
  assert.equal(next.b.value, 22);
  assert.equal(next.c.value, -1);
  assert.equal(next.c.quality, 9);
});

test('applyBankRange re-decodes the whole point on a partial register overlap', () => {
  // U32 occupies registers 10 and 11; a range covering only register 11 must
  // still re-decode both cells, taking the untouched cell from the bank.
  const c = point('c', 10, MB_TYPE_U32);
  const vars = { c: stale('c') };
  const bank = { 10: 0x0001, 11: 0x0002 };

  const next = applyBankRange(profile([c]), bank, vars, 11, 1, 1, 500);

  // cells 0x0001,0x0002 => 0x00010002
  assert.equal(next.c.value, 0x00010002);
});

test('applyBankRange treats the two ranges as half-open intervals', () => {
  // b starts exactly where the ranged range ends; c ends exactly where the next one begins.
  const b = point('b', 2, MB_TYPE_U16);
  const c = point('c', 10, MB_TYPE_U32);
  const vars = { b: stale('b'), c: stale('c') };
  const bank = { 2: 22, 10: 1, 11: 2 };

  const beforeB = applyBankRange(profile([b, c]), bank, vars, 0, 2, 1, 100);
  assert.equal(beforeB.b.value, -1, 'a point that starts at start+count is not in range');

  const afterC = applyBankRange(profile([b, c]), bank, vars, 12, 1, 1, 100);
  assert.equal(afterC.c.value, -1, 'a point that ends at start is not in range');
});

test('applyBankRange leaves variables outside the range untouched by identity', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const b = point('b', 5, MB_TYPE_U16);
  const keeper = stale('b', 77, 3, 42);
  const vars = { a: stale('a'), b: keeper };

  const next = applyBankRange(profile([a, b]), { 0: 1, 5: 2 }, vars, 0, 1, 1, 100);

  assert.equal(next.b, keeper, 'untouched entries keep their object identity');
  assert.equal(next.a.value, 1);
  assert.notEqual(next, vars, 'the helper returns a new record');
  assert.equal(vars.a.value, -1, 'the input record is not mutated');
});

test('applyBankRange applies the given quality to updated points only', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const b = point('b', 2, MB_TYPE_U16);
  const vars = { a: stale('a', -1, 9), b: stale('b', -1, 9) };

  for (const quality of [0, 1, 2, 255]) {
    const next = applyBankRange(profile([a, b]), { 0: 1, 2: 2 }, vars, 0, 2, quality, 100);
    assert.equal(next.a.quality, quality);
    assert.equal(next.b.quality, 9, 'points outside the range keep their quality');
  }
});

test('applyBankRange is deterministic for an injected timestamp', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const vars = { a: stale('a') };

  const first = applyBankRange(profile([a]), { 0: 7 }, vars, 0, 1, 1, 123456789);
  const second = applyBankRange(profile([a]), { 0: 7 }, vars, 0, 1, 1, 123456789);

  assert.equal(first.a.updated, 123456789);
  assert.deepEqual(first, second);
});

test('applyBankRange defaults `updated` to the current time in seconds', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const before = Math.floor(Date.now() / 1000);

  const next = applyBankRange(profile([a]), { 0: 7 }, {}, 0, 1, 1);

  const after = Math.floor(Date.now() / 1000);
  assert.ok(next.a.updated >= before && next.a.updated <= after, `updated ${next.a.updated} is now`);
});

test('applyBankRange copies the point metadata into the view', () => {
  const a = point('temp', 4, MB_TYPE_S16, { name: 'Boiler', unit: 'C', decimals: 2 });
  const next = applyBankRange(profile([a]), { 4: 0xffff }, {}, 4, 1, 1, 10);

  assert.deepEqual(next.temp, {
    id: 'temp',
    name: 'Boiler',
    type: MB_TYPE_S16,
    unit: 'C',
    decimals: 2,
    value: -1,
    text: '',
    quality: 1,
    updated: 10,
  });
});

test('applyBankRange decodes U16, S16, U32 and FLOAT32 cell layouts', () => {
  const u16 = point('u16', 0, MB_TYPE_U16);
  const s16 = point('s16', 1, MB_TYPE_S16);
  const u32 = point('u32', 2, MB_TYPE_U32);
  const f32 = point('f32', 4, MB_TYPE_FLOAT32);

  const bank = {
    0: 0xffff, // u16 max
    1: 0x8000, // s16 min
    2: 0x0001, // u32 0x00010000
    3: 0x0000,
    4: 0x3f80, // float32 1.0
    5: 0x0000,
  };
  const next = applyBankRange(profile([u16, s16, u32, f32]), bank, {}, 0, 6, 1, 1);

  assert.equal(next.u16.value, 65535);
  assert.equal(next.s16.value, -32768);
  assert.equal(next.u32.value, 65536);
  closeTo(next.f32.value, 1);
});

test('applyBankRange honours point scale and offset just like decodeCells', () => {
  const scaled = point('scaled', 0, MB_TYPE_U16, { scale: 0.1, offset: -10 });
  const next = applyBankRange(profile([scaled]), { 0: 100 }, {}, 0, 1, 1, 1);

  assert.equal(next.scaled.value, 0);
});

test('applyBankRange fills a string point from its register window', () => {
  const text = point('text', 2, MB_TYPE_STRING, { registers: 2 });
  const next = applyBankRange(profile([text]), { 2: 0x4142, 3: 0x4344 }, {}, 2, 2, 1, 1);

  assert.equal(next.text.text, 'ABCD');
  assert.equal(next.text.value, 0);
});

test('applyBankRange reads missing bank cells as zero', () => {
  const a = point('a', 0, MB_TYPE_U32);
  const next = applyBankRange(profile([a]), {}, {}, 0, 2, 1, 1);

  assert.equal(next.a.value, 0);
});

test('applyBankRange tolerates a range that runs past the bank contents', () => {
  // Only register 5 exists; registers 6 and 7 fall back to zero.
  const a = point('a', 5, MB_TYPE_U16);
  const b = point('b', 6, MB_TYPE_U32);
  const bank = { 5: 0xffff };
  const next = applyBankRange(profile([a, b]), bank, {}, 5, 100, 1, 1);

  assert.equal(next.a.value, 65535);
  assert.equal(next.b.value, 0);
});

test('applyBankRange returns the variables unchanged when no point overlaps', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const vars = { a: stale('a', 5, 2, 3) };

  const next = applyBankRange(profile([a]), { 0: 9 }, vars, 100, 5, 1, 1000);

  assert.deepEqual(next, vars);
});

test('applyBankRange keeps a zero-count range from dropping points it touches', () => {
  // Quirk of the real implementation: the overlap test is `local >= start + count`,
  // so count 0 still updates a multi-register point that starts before `start`
  // and ends after it. Documented here so a future refactor is a conscious change.
  const c = point('c', 10, MB_TYPE_U32);
  const next = applyBankRange(profile([c]), { 10: 0, 11: 7 }, { c: stale('c') }, 11, 0, 1, 1);

  assert.equal(next.c.value, 7);
});

test('applyBankRange handles an empty bank, empty vars and empty profile', () => {
  const a = point('a', 0, MB_TYPE_U16);

  const emptyBank = applyBankRange(profile([a]), {}, {}, 0, 1, 1, 1);
  assert.equal(emptyBank.a.value, 0);
  assert.equal(emptyBank.a.quality, 1);

  const emptyVars = applyBankRange(profile([a]), { 0: 3 }, {}, 0, 1, 2, 1);
  assert.deepEqual(Object.keys(emptyVars), ['a']);

  const emptyProfile = applyBankRange(profile([]), { 0: 3 }, { a: stale('a', 4) }, 0, 1, 1, 1);
  assert.deepEqual(Object.keys(emptyProfile), ['a']);
  assert.equal(emptyProfile.a.value, 4);
});

test('applyBankRange iterates pointCount, not points.length', () => {
  // pointCount is the profile contract from the device; extra array entries are ignored.
  const a = point('a', 0, MB_TYPE_U16);
  const b = point('b', 1, MB_TYPE_U16);
  const next = applyBankRange(profile([a, b], 1), { 0: 5, 1: 6 }, {}, 0, 2, 1, 1);

  assert.deepEqual(Object.keys(next), ['a']);
  assert.equal(next.a.value, 5);
});

// --------------------------------------------------------------------- rebuildVars

test('rebuildVars rebuilds every point from the bank with quality 1', () => {
  const u16 = point('u16', 0, MB_TYPE_U16);
  const u32 = point('u32', 1, MB_TYPE_U32, { name: 'Power', unit: 'W', decimals: 1 });
  const bank = { 0: 0x1234, 1: 0xffff, 2: 0xffff };

  const vars = rebuildVars(profile([u16, u32]), bank, 777);

  assert.deepEqual(vars.u16, {
    id: 'u16',
    name: 'name-u16',
    type: MB_TYPE_U16,
    unit: '',
    decimals: 0,
    value: 0x1234,
    text: '',
    quality: 1,
    updated: 777,
  });
  // U32 0xffffffff decodes to 4294967295, not sign-extended.
  assert.equal(vars.u32.value, 4294967295);
  assert.equal(vars.u32.quality, 1, 'a full rebuild marks every value fresh');
  assert.equal(vars.u32.name, 'Power');
  assert.equal(vars.u32.unit, 'W');
  assert.equal(vars.u32.decimals, 1);
});

test('rebuildVars ignores sparse bank data and zero-fills missing cells', () => {
  const a = point('a', 3, MB_TYPE_U32);
  const vars = rebuildVars(profile([a]), { 3: 0x0001 }, 1);

  // cell 4 is missing => 0
  assert.equal(vars.a.value, 0x00010000);
});

test('rebuildVars of an empty bank yields zeros with quality 1', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const vars = rebuildVars(profile([a]), {}, 5);

  assert.equal(vars.a.value, 0);
  assert.equal(vars.a.quality, 1);
  assert.equal(vars.a.updated, 5);
});

test('rebuildVars of an empty profile returns an empty record', () => {
  assert.deepEqual(rebuildVars(profile([]), { 0: 1 }, 1), {});
});

test('rebuildVars is deterministic for an injected timestamp', () => {
  const a = point('a', 0, MB_TYPE_FLOAT32);
  const bank = { 0: 0x3f80, 1: 0x0000 };

  const first = rebuildVars(profile([a]), bank, 99);
  const second = rebuildVars(profile([a]), bank, 99);

  assert.deepEqual(first, second);
  closeTo(first.a.value, 1);
});

test('rebuildVars defaults `updated` to the current time in seconds', () => {
  const a = point('a', 0, MB_TYPE_U16);
  const before = Math.floor(Date.now() / 1000);

  const vars = rebuildVars(profile([a]), { 0: 1 });

  const after = Math.floor(Date.now() / 1000);
  assert.ok(vars.a.updated >= before && vars.a.updated <= after);
});

test('rebuildVars sizes each window through mbRegisters', () => {
  // mbRegisters is the single source of truth for the window width: a falsy
  // count falls back to the per-type minimum, an explicit count widens a string.
  const a = point('a', 0, MB_TYPE_U16, { registers: 0 });
  const b = point('b', 1, MB_TYPE_STRING, { registers: 3 });
  const vars = rebuildVars(profile([a, b]), { 0: 7, 1: 0x4142, 2: 0x4344, 3: 0x4546 }, 1);

  assert.equal(mbRegisters(a.type, a.registers), 1);
  assert.equal(vars.a.value, 7);
  assert.equal(vars.b.text, 'ABCDEF');
});
