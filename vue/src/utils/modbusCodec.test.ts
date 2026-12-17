import test from 'node:test';
import assert from 'node:assert/strict';

import {
  MB_FLAG_BYTE_LITTLE,
  MB_FLAG_WORD_LITTLE,
  MB_TYPE_BCD,
  MB_TYPE_BIT,
  MB_TYPE_BOOL,
  MB_TYPE_ENUM,
  MB_TYPE_FLOAT32,
  MB_TYPE_FLOAT64,
  MB_TYPE_S16,
  MB_TYPE_S32,
  MB_TYPE_S64,
  MB_TYPE_STRING,
  MB_TYPE_U16,
  MB_TYPE_U32,
  MB_TYPE_U64,
  decodeCells,
  mbRegisters,
} from './modbusCodec.ts';
import type { IBankPoint } from './modbusCodec.ts';
import { encodePointValue } from './modbusFrame.ts';

const point = (type: number, extra: Partial<IBankPoint> = {}): IBankPoint => ({
  type,
  registers: 0,
  flags: 0,
  scale: 0,
  offset: 0,
  ...extra,
});

const decode = (type: number, cells: number[], extra: Partial<IBankPoint> = {}) => decodeCells(point(type, extra), cells);

const closeTo = (actual: number, expected: number, eps = 1e-9): void => {
  const tolerance = eps * Math.max(1, Math.abs(expected));
  assert.ok(Math.abs(actual - expected) <= tolerance, `${actual} is not within ${tolerance} of ${expected}`);
};

// encodePointValue emits wire bytes; cells are the 16-bit registers as read back from the device.
const cellsFromBytes = (bytes: number[]): number[] => {
  const cells: number[] = [];
  for (let i = 0; i + 1 < bytes.length; i += 2) {
    cells.push(((bytes[i] & 0xff) << 8) | (bytes[i + 1] & 0xff));
  }
  return cells;
};

const roundTrip = (type: number, value: number, flags = 0): number => {
  const bytes = encodePointValue({ type, flags }, value);
  return decodeCells({ type, flags, registers: 0, scale: 0, offset: 0 }, cellsFromBytes(bytes)).value;
};

// -------------------------------------------------------------- wire contract

test('type and flag constants match the firmware protocol', () => {
  // Mirrors src/modbus/modbus.h (MODBUS_TYPE_*, MODBUS_FLAG_*); renumbering either side breaks the wire format.
  assert.deepEqual(
    {
      U16: MB_TYPE_U16,
      S16: MB_TYPE_S16,
      U32: MB_TYPE_U32,
      S32: MB_TYPE_S32,
      U64: MB_TYPE_U64,
      S64: MB_TYPE_S64,
      F32: MB_TYPE_FLOAT32,
      F64: MB_TYPE_FLOAT64,
      BOOL: MB_TYPE_BOOL,
      STRING: MB_TYPE_STRING,
      BIT: MB_TYPE_BIT,
      ENUM: MB_TYPE_ENUM,
      BCD: MB_TYPE_BCD,
    },
    { U16: 0, S16: 1, U32: 2, S32: 3, U64: 4, S64: 5, F32: 6, F64: 7, BOOL: 8, STRING: 9, BIT: 10, ENUM: 11, BCD: 12 },
  );
  assert.equal(MB_FLAG_WORD_LITTLE, 1 << 0);
  assert.equal(MB_FLAG_BYTE_LITTLE, 1 << 1);
});

// ---------------------------------------------------------------- mbRegisters

test('mbRegisters falls back to the per-type minimum', () => {
  assert.equal(mbRegisters(MB_TYPE_U16, 0), 1);
  assert.equal(mbRegisters(MB_TYPE_U16, 1), 1);
  assert.equal(mbRegisters(MB_TYPE_S16, 0), 1);
  assert.equal(mbRegisters(MB_TYPE_U32, 0), 2);
  assert.equal(mbRegisters(MB_TYPE_FLOAT32, 0), 2);
  assert.equal(mbRegisters(MB_TYPE_U64, 0), 4);
  assert.equal(mbRegisters(MB_TYPE_FLOAT64, 0), 4);
});

test('mbRegisters never drops below the minimum width', () => {
  assert.equal(mbRegisters(MB_TYPE_U32, 1), 2);
  assert.equal(mbRegisters(MB_TYPE_S64, 2), 4);
});

test('mbRegisters keeps an explicit register count within 1..16', () => {
  assert.equal(mbRegisters(MB_TYPE_STRING, 8), 8);
  assert.equal(mbRegisters(MB_TYPE_U16, 3), 3);
  assert.equal(mbRegisters(MB_TYPE_U16, 16), 16);
  assert.equal(mbRegisters(MB_TYPE_STRING, 17), 16);
  assert.equal(mbRegisters(MB_TYPE_U16, 1000), 16);
});

test('mbRegisters treats a falsy register count as "use the default"', () => {
  assert.equal(mbRegisters(MB_TYPE_U32, Number.NaN), 2);
  assert.equal(mbRegisters(MB_TYPE_U16, -5), 1);
  assert.equal(mbRegisters(MB_TYPE_STRING, 0), 1);
});

// -------------------------------------------------------------- 16-bit values

test('decodeCells reads uint16', () => {
  assert.deepEqual(decode(MB_TYPE_U16, [0x1234]), { value: 0x1234, text: '' });
  assert.equal(decode(MB_TYPE_U16, [0]).value, 0);
  assert.equal(decode(MB_TYPE_U16, [0xffff]).value, 65535);
});

test('decodeCells sign-extends int16 at both edges', () => {
  assert.equal(decode(MB_TYPE_S16, [0x7fff]).value, 32767);
  assert.equal(decode(MB_TYPE_S16, [0x8000]).value, -32768);
  assert.equal(decode(MB_TYPE_S16, [0xffff]).value, -1);
  assert.equal(decode(MB_TYPE_S16, [0]).value, 0);
});

test('decodeCells reads the default branch for bool, bit and enum', () => {
  assert.equal(decode(MB_TYPE_BOOL, [1]).value, 1);
  assert.equal(decode(MB_TYPE_BOOL, [0]).value, 0);
  assert.equal(decode(MB_TYPE_BIT, [1]).value, 1);
  assert.equal(decode(MB_TYPE_ENUM, [7]).value, 7);
});

test('decodeCells decodes BCD digits', () => {
  assert.equal(decode(MB_TYPE_BCD, [0x1234]).value, 1234);
  assert.equal(decode(MB_TYPE_BCD, [0x0099]).value, 99);
  assert.equal(decode(MB_TYPE_BCD, [0x0000]).value, 0);
});

test('decodeCells returns an empty text for numeric types', () => {
  assert.equal(decode(MB_TYPE_U16, [42]).text, '');
  assert.equal(decode(MB_TYPE_FLOAT32, [0x3f80, 0]).text, '');
});

// ------------------------------------------------------------- 32-bit values

test('decodeCells reads uint32 from two registers', () => {
  assert.equal(decode(MB_TYPE_U32, [0x0001, 0x0000]).value, 65536);
  assert.equal(decode(MB_TYPE_U32, [0x0000, 0x0001]).value, 1);
  assert.equal(decode(MB_TYPE_U32, [0xffff, 0xffff]).value, 4294967295);
  assert.equal(decode(MB_TYPE_U32, [0x1234, 0x5678]).value, 0x12345678);
});

test('decodeCells sign-extends int32 at both edges', () => {
  assert.equal(decode(MB_TYPE_S32, [0x7fff, 0xffff]).value, 2147483647);
  assert.equal(decode(MB_TYPE_S32, [0x8000, 0x0000]).value, -2147483648);
  assert.equal(decode(MB_TYPE_S32, [0xffff, 0xffff]).value, -1);
  assert.equal(decode(MB_TYPE_S32, [0x0000, 0x0000]).value, 0);
});

test('decodeCells reads float32 values', () => {
  assert.equal(decode(MB_TYPE_FLOAT32, [0x3f80, 0x0000]).value, 1);
  assert.equal(decode(MB_TYPE_FLOAT32, [0xc020, 0x0000]).value, -2.5);
  assert.equal(decode(MB_TYPE_FLOAT32, [0x0000, 0x0000]).value, 0);
  assert.equal(decode(MB_TYPE_FLOAT32, [0x3dcc, 0xcccd]).value, 0.10000000149011612);
});

test('decodeCells keeps float32 edge values', () => {
  assert.ok(Number.isNaN(decode(MB_TYPE_FLOAT32, [0x7fc0, 0x0000]).value));
  assert.equal(decode(MB_TYPE_FLOAT32, [0x7f80, 0x0000]).value, Number.POSITIVE_INFINITY);
  assert.equal(decode(MB_TYPE_FLOAT32, [0xff80, 0x0000]).value, Number.NEGATIVE_INFINITY);
  // The float decoder yields -0 for 0x80000000, but the final `raw * scale + offset` step adds +0 and
  // collapses the sign, so decodeCells always returns a positive zero here.
  assert.ok(Object.is(decode(MB_TYPE_FLOAT32, [0x8000, 0x0000]).value, 0));
});

// ------------------------------------------------------------- 64-bit values

test('decodeCells reads uint64 and saturates the double at the top', () => {
  assert.equal(decode(MB_TYPE_U64, [0, 0, 0, 1]).value, 1);
  assert.equal(decode(MB_TYPE_U64, [0, 0, 0, 2]).value, 2);
  assert.equal(decode(MB_TYPE_U64, [0x0000, 0x0001, 0, 0]).value, 4294967296);
  // 2^64-1 is not representable as a double: Number(bigint) rounds up to 2^64.
  assert.equal(decode(MB_TYPE_U64, [0xffff, 0xffff, 0xffff, 0xffff]).value, Number(0xffffffffffffffffn));
});

test('decodeCells sign-extends int64 at both edges', () => {
  assert.equal(decode(MB_TYPE_S64, [0xffff, 0xffff, 0xffff, 0xffff]).value, -1);
  assert.equal(decode(MB_TYPE_S64, [0x8000, 0x0000, 0x0000, 0x0000]).value, -(2 ** 63));
  assert.equal(decode(MB_TYPE_S64, [0x7fff, 0xffff, 0xffff, 0xffff]).value, Number(0x7fffffffffffffffn));
  assert.equal(decode(MB_TYPE_S64, [0, 0, 0, 0]).value, 0);
});

test('decodeCells reads float64 values', () => {
  assert.equal(decode(MB_TYPE_FLOAT64, [0x3ff8, 0x0000, 0x0000, 0x0000]).value, 1.5);
  assert.equal(decode(MB_TYPE_FLOAT64, [0x3fb9, 0x9999, 0x9999, 0x999a]).value, 0.1);
  assert.equal(decode(MB_TYPE_FLOAT64, [0xc000, 0x0000, 0x0000, 0x0000]).value, -2);
  assert.equal(decode(MB_TYPE_FLOAT64, [0xfff0, 0, 0, 0]).value, Number.NEGATIVE_INFINITY);
  assert.ok(Number.isNaN(decode(MB_TYPE_FLOAT64, [0x7ff8, 0, 0, 0]).value));
});

// ------------------------------------------------------------------- strings

test('decodeCells renders a string from register pairs', () => {
  const result = decode(MB_TYPE_STRING, [0x4142, 0x4344], { registers: 2 });
  assert.equal(result.text, 'ABCD');
  assert.equal(result.value, 0);
});

test('decodeCells skips zero string bytes', () => {
  assert.equal(decode(MB_TYPE_STRING, [0x4100], { registers: 1 }).text, 'A');
  assert.equal(decode(MB_TYPE_STRING, [0x0042], { registers: 1 }).text, 'B');
  assert.equal(decode(MB_TYPE_STRING, [0x0000], { registers: 1 }).text, '');
  assert.equal(decode(MB_TYPE_STRING, [0x4142, 0x0000], { registers: 2 }).text, 'AB');
});

test('decodeCells stops at the configured string register count', () => {
  assert.equal(decode(MB_TYPE_STRING, [0x4142, 0x4344], { registers: 1 }).text, 'AB');
  assert.equal(decode(MB_TYPE_STRING, [0x4142, 0x4344], { registers: 0 }).text, 'AB');
});

// --------------------------------------------------------------------- flags

test('byte-little flag swaps the bytes inside each register', () => {
  // Wire cell 0x3412 must decode back to 0x1234.
  assert.equal(decode(MB_TYPE_U16, [0x3412], { flags: MB_FLAG_BYTE_LITTLE }).value, 0x1234);
  assert.equal(decode(MB_TYPE_S16, [0x00ff], { flags: MB_FLAG_BYTE_LITTLE }).value, -256);
  // float32 1.0 is 0x3f80 0x0000 on the wire; byte-swapped reads as 0x803f 0x0000.
  assert.equal(decode(MB_TYPE_FLOAT32, [0x803f, 0x0000], { flags: MB_FLAG_BYTE_LITTLE }).value, 1);
});

test('word-little flag reverses register order for 2 and 4 registers', () => {
  assert.equal(decode(MB_TYPE_U32, [0x0002, 0x0001], { flags: MB_FLAG_WORD_LITTLE }).value, 0x00010002);
  // U64 cells 0000 0000 0001 0000 reverse into high=1, low=0 => 2^32.
  assert.equal(decode(MB_TYPE_U64, [0, 0, 0x0001, 0], { flags: MB_FLAG_WORD_LITTLE }).value, 4294967296);
});

test('word-little flag is ignored for 1 and 3 registers', () => {
  assert.equal(decode(MB_TYPE_U16, [0x1234], { flags: MB_FLAG_WORD_LITTLE }).value, 0x1234);
  assert.equal(
    decode(MB_TYPE_STRING, [0x4142, 0x4344, 0x4546], { flags: MB_FLAG_WORD_LITTLE, registers: 3 }).text,
    'ABCDEF',
  );
});

test('both flags combine word and byte swapping', () => {
  // float32 -2.5 = 0xc0200000; with both flags the wire cell order is 0x0000 0xc020 and bytes are swapped.
  assert.equal(
    decode(MB_TYPE_FLOAT32, [0x0000, 0x20c0], { flags: MB_FLAG_WORD_LITTLE | MB_FLAG_BYTE_LITTLE }).value,
    -2.5,
  );
});

// --------------------------------------------------------------- scale/offset

test('scale and offset are applied after decoding', () => {
  assert.equal(decode(MB_TYPE_U16, [100], { scale: 0.1, offset: -10 }).value, 0);
  assert.equal(decode(MB_TYPE_U16, [100], { scale: 0.5 }).value, 50);
  assert.equal(decode(MB_TYPE_U16, [100], { offset: 5 }).value, 105);
  assert.equal(decode(MB_TYPE_S16, [0xffff], { scale: 2, offset: 1 }).value, -1);
});

test('a zero scale is treated as 1', () => {
  assert.equal(decode(MB_TYPE_U16, [7], { scale: 0 }).value, 7);
});

test('scale and offset are applied to string values too', () => {
  const result = decode(MB_TYPE_STRING, [0x4142], { registers: 1, scale: 3, offset: 2 });
  assert.equal(result.text, 'AB');
  assert.equal(result.value, 2);
});

test('missing cells decode as zero instead of throwing', () => {
  assert.equal(decode(MB_TYPE_U16, []).value, 0);
  assert.equal(decode(MB_TYPE_U32, []).value, 0);
  assert.deepEqual(decode(MB_TYPE_STRING, [], { registers: 2 }).text, '');
});

// ---------------------------------------------------------------- round trip

test('decodeCells reverses encodePointValue for 16-bit types', () => {
  assert.equal(roundTrip(MB_TYPE_U16, 0x1234), 0x1234);
  assert.equal(roundTrip(MB_TYPE_U16, 0x1234, MB_FLAG_BYTE_LITTLE), 0x1234);
  assert.equal(roundTrip(MB_TYPE_S16, -2), -2);
  assert.equal(roundTrip(MB_TYPE_S16, -2, MB_FLAG_BYTE_LITTLE), -2);
  assert.equal(roundTrip(MB_TYPE_S16, -32768), -32768);
  assert.equal(roundTrip(MB_TYPE_BOOL, 1), 1);
  assert.equal(roundTrip(MB_TYPE_BIT, 1), 1);
  assert.equal(roundTrip(MB_TYPE_ENUM, 5), 5);
});

test('decodeCells reverses encodePointValue for 32-bit types in every byte/word order', () => {
  for (const flags of [0, MB_FLAG_WORD_LITTLE, MB_FLAG_BYTE_LITTLE, MB_FLAG_WORD_LITTLE | MB_FLAG_BYTE_LITTLE]) {
    assert.equal(roundTrip(MB_TYPE_U32, 0x12345678, flags), 0x12345678);
    assert.equal(roundTrip(MB_TYPE_U32, 0xffffffff, flags), 0xffffffff);
    assert.equal(roundTrip(MB_TYPE_S32, -2, flags), -2);
    assert.equal(roundTrip(MB_TYPE_S32, -2147483648, flags), -2147483648);
    closeTo(roundTrip(MB_TYPE_FLOAT32, 0.5, flags), 0.5);
  }
});

test('decodeCells reverses encodePointValue for 64-bit types', () => {
  for (const flags of [0, MB_FLAG_WORD_LITTLE]) {
    assert.equal(roundTrip(MB_TYPE_U64, 4294967297, flags), 4294967297);
    assert.equal(roundTrip(MB_TYPE_S64, -1, flags), -1);
    closeTo(roundTrip(MB_TYPE_FLOAT64, 0.5, flags), 0.5);
  }
  assert.equal(roundTrip(MB_TYPE_S64, -1), -1);
  assert.equal(roundTrip(MB_TYPE_U64, 1), 1);
});

test('float32 round trips keep the single-precision result', () => {
  closeTo(roundTrip(MB_TYPE_FLOAT32, 0.1), 0.10000000149011612);
  assert.equal(roundTrip(MB_TYPE_FLOAT32, -0.5), -0.5);
  assert.equal(roundTrip(MB_TYPE_FLOAT32, 2), 2);
});
