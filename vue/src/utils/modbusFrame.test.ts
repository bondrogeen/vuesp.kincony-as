import test from 'node:test';
import assert from 'node:assert/strict';

import {
  buildReadFrame,
  buildReadResponse,
  crc16,
  encodePointValue,
  formatHex,
  registersForType,
  withCrc,
} from './modbusFrame.ts';
import { MB_TYPE_FLOAT32, MB_TYPE_U16, decodeCells } from './modbusCodec.ts';

const ascii = (text: string): number[] => [...text].map((char) => char.charCodeAt(0));

const crcOfFrame = (frame: number[]): number => crc16(frame.slice(0, -2));

const closeTo = (actual: number, expected: number, eps = 1e-9): void => {
  const tolerance = eps * Math.max(1, Math.abs(expected));
  assert.ok(Math.abs(actual - expected) <= tolerance, `${actual} is not within ${tolerance} of ${expected}`);
};

// ------------------------------------------------------------ registersForType

test('registersForType maps fixed-width types to their register count', () => {
  assert.equal(registersForType(0), 1); // u16
  assert.equal(registersForType(1), 1); // s16
  assert.equal(registersForType(2), 2); // u32
  assert.equal(registersForType(3), 2); // s32
  assert.equal(registersForType(6), 2); // float32
  assert.equal(registersForType(4), 4); // u64
  assert.equal(registersForType(5), 4); // s64
  assert.equal(registersForType(7), 4); // float64
});

test('registersForType ignores the string width for fixed-width types', () => {
  assert.equal(registersForType(6, 9), 2);
  assert.equal(registersForType(7, 9), 4);
  assert.equal(registersForType(0, 9), 1);
});

test('registersForType clamps a string to 1..16 registers', () => {
  assert.equal(registersForType(9), 1);
  assert.equal(registersForType(9, 0), 1);
  assert.equal(registersForType(9, 4), 4);
  assert.equal(registersForType(9, 16), 16);
  assert.equal(registersForType(9, 17), 16);
  assert.equal(registersForType(9, 999), 16);
  assert.equal(registersForType(9, -3), 1);
});

// --------------------------------------------------------------- 16-bit encode

test('encodePointValue writes 16-bit types big-endian on the wire', () => {
  assert.deepEqual(encodePointValue({ type: 0, flags: 0 }, 0x1234), [0x12, 0x34]);
  assert.deepEqual(encodePointValue({ type: 0, flags: 0 }, 0), [0x00, 0x00]);
  assert.deepEqual(encodePointValue({ type: 0, flags: 0 }, 0xffff), [0xff, 0xff]);
});

test('encodePointValue swaps bytes with the byte-little flag', () => {
  assert.deepEqual(encodePointValue({ type: 0, flags: 2 }, 0x1234), [0x34, 0x12]);
  assert.deepEqual(encodePointValue({ type: 0, flags: 2 }, 0x00ff), [0xff, 0x00]);
});

test('encodePointValue truncates and masks 16-bit values', () => {
  assert.deepEqual(encodePointValue({ type: 0, flags: 0 }, 3.9), [0x00, 0x03]);
  assert.deepEqual(encodePointValue({ type: 0, flags: 0 }, -1), [0xff, 0xff]);
  assert.deepEqual(encodePointValue({ type: 0, flags: 0 }, 65536), [0x00, 0x00]);
});

test('encodePointValue writes signed 16-bit edge values', () => {
  assert.deepEqual(encodePointValue({ type: 1, flags: 0 }, -1), [0xff, 0xff]);
  assert.deepEqual(encodePointValue({ type: 1, flags: 0 }, -32768), [0x80, 0x00]);
  assert.deepEqual(encodePointValue({ type: 1, flags: 0 }, 32767), [0x7f, 0xff]);
});

test('encodePointValue writes bool, bit and enum as a single register', () => {
  assert.deepEqual(encodePointValue({ type: 8, flags: 0 }, 1), [0x00, 0x01]);
  assert.deepEqual(encodePointValue({ type: 8, flags: 0 }, 0), [0x00, 0x00]);
  assert.deepEqual(encodePointValue({ type: 10, flags: 0 }, 1), [0x00, 0x01]);
  assert.deepEqual(encodePointValue({ type: 11, flags: 0 }, 7), [0x00, 0x07]);
});

test('encodePointValue falls back to uint16 for unknown types', () => {
  assert.deepEqual(encodePointValue({ type: 99, flags: 0 }, 42), [0x00, 0x2a]);
});

// --------------------------------------------------------------- 32-bit encode

test('encodePointValue writes 32-bit integers', () => {
  assert.deepEqual(encodePointValue({ type: 2, flags: 0 }, 0x12345678), [0x12, 0x34, 0x56, 0x78]);
  assert.deepEqual(encodePointValue({ type: 2, flags: 0 }, 1), [0x00, 0x00, 0x00, 0x01]);
  assert.deepEqual(encodePointValue({ type: 2, flags: 0 }, 0xffffffff), [0xff, 0xff, 0xff, 0xff]);
  assert.deepEqual(encodePointValue({ type: 2, flags: 0 }, -1), [0xff, 0xff, 0xff, 0xff]);
});

test('encodePointValue reverses register order with the word-little flag', () => {
  assert.deepEqual(encodePointValue({ type: 2, flags: 1 }, 0x12345678), [0x56, 0x78, 0x12, 0x34]);
});

test('encodePointValue combines word and byte ordering', () => {
  assert.deepEqual(encodePointValue({ type: 2, flags: 3 }, 0x12345678), [0x78, 0x56, 0x34, 0x12]);
});

test('encodePointValue writes signed 32-bit edge values', () => {
  assert.deepEqual(encodePointValue({ type: 3, flags: 0 }, -1), [0xff, 0xff, 0xff, 0xff]);
  assert.deepEqual(encodePointValue({ type: 3, flags: 0 }, -2147483648), [0x80, 0x00, 0x00, 0x00]);
  assert.deepEqual(encodePointValue({ type: 3, flags: 0 }, 2147483647), [0x7f, 0xff, 0xff, 0xff]);
});

test('encodePointValue writes float32 values', () => {
  assert.deepEqual(encodePointValue({ type: 6, flags: 0 }, 1), [0x3f, 0x80, 0x00, 0x00]);
  assert.deepEqual(encodePointValue({ type: 6, flags: 0 }, 1.5), [0x3f, 0xc0, 0x00, 0x00]);
  assert.deepEqual(encodePointValue({ type: 6, flags: 0 }, -2.5), [0xc0, 0x20, 0x00, 0x00]);
  assert.deepEqual(encodePointValue({ type: 6, flags: 0 }, 0), [0x00, 0x00, 0x00, 0x00]);
});

test('encodePointValue byte-swaps float32 words', () => {
  assert.deepEqual(encodePointValue({ type: 6, flags: 2 }, -2.5), [0x20, 0xc0, 0x00, 0x00]);
});

// --------------------------------------------------------------- 64-bit encode

test('encodePointValue writes 64-bit unsigned values', () => {
  assert.deepEqual(encodePointValue({ type: 4, flags: 0 }, 1), [0, 0, 0, 0, 0, 0, 0, 1]);
  assert.deepEqual(encodePointValue({ type: 4, flags: 0 }, 4294967296), [0, 0, 0, 1, 0, 0, 0, 0]);
});

test('encodePointValue sign-extends 64-bit signed values', () => {
  assert.deepEqual(encodePointValue({ type: 5, flags: 0 }, -1), [0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff]);
  assert.deepEqual(encodePointValue({ type: 5, flags: 0 }, -(2 ** 63)), [0x80, 0, 0, 0, 0, 0, 0, 0]);
});

test('encodePointValue writes float64 values', () => {
  assert.deepEqual(encodePointValue({ type: 7, flags: 0 }, 1.5), [0x3f, 0xf8, 0, 0, 0, 0, 0, 0]);
  assert.deepEqual(encodePointValue({ type: 7, flags: 0 }, -2), [0xc0, 0x00, 0, 0, 0, 0, 0, 0]);
});

test('encodePointValue reverses 4-register byte order with the word-little flag', () => {
  // The 4-register path reverses the whole word order (DCBA), not the usual CDAB word swap.
  // decodeCells applies the same reversal, so the pair still round-trips.
  assert.deepEqual(encodePointValue({ type: 4, flags: 1 }, 1), [0x00, 0x01, 0, 0, 0, 0, 0, 0]);
  assert.deepEqual(
    encodePointValue({ type: 4, flags: 1 }, 0x0001000200030004),
    [0x00, 0x04, 0x00, 0x03, 0x00, 0x02, 0x00, 0x01],
  );
});

// ------------------------------------------------------------ scale / offset

test('encodePointValue applies inverse scale and offset', () => {
  assert.deepEqual(encodePointValue({ type: 0, flags: 0, scale: 0.5 }, 5), [0x00, 0x0a]);
  assert.deepEqual(encodePointValue({ type: 0, flags: 0, offset: 10 }, 20), [0x00, 0x0a]);
  assert.deepEqual(encodePointValue({ type: 0, flags: 0, scale: 0.1, offset: -5 }, 0), [0x00, 0x32]);
});

test('encodePointValue treats a zero scale as 1', () => {
  assert.deepEqual(encodePointValue({ type: 0, flags: 0, scale: 0 }, 5), [0x00, 0x05]);
});

// ------------------------------------------------------------------ lengths

test('encodePointValue returns two bytes per register', () => {
  const cases: Array<[number, number, number]> = [
    [0, 1, 2],
    [2, 1, 4],
    [6, 1, 4],
    [4, 1, 8],
    [7, 1, 8],
    [9, 4, 8],
  ];
  for (const [type, registers, expected] of cases) {
    assert.equal(encodePointValue({ type, flags: 0, registers }, 0).length, expected, `type ${type}`);
  }
});

test('encodePointValue pads a string shorter than its register count with zeros', () => {
  assert.deepEqual(encodePointValue({ type: 9, flags: 0, registers: 2 }, 0x4142), [0x41, 0x42, 0x00, 0x00]);
});

// ---------------------------------------------------------------------- crc16

test('crc16 matches the published Modbus check value', () => {
  // Standard check value for CRC-16/MODBUS over "123456789".
  assert.equal(crc16(ascii('123456789')), 0x4b37);
});

test('crc16 of an empty payload is the initial value', () => {
  assert.equal(crc16([]), 0xffff);
});

test('crc16 matches a known read frame prefix', () => {
  assert.equal(crc16([0x01, 0x03, 0x00, 0x00, 0x00, 0x01]), 0x0a84);
  assert.equal(crc16([0x01, 0x03, 0x00, 0x00, 0x00, 0x0a]), 0xcdc5);
});

test('crc16 masks each byte to 8 bits', () => {
  assert.equal(crc16([0x101]), crc16([0x01]));
  assert.equal(crc16([-1]), crc16([0xff]));
});

test('crc16 is order sensitive', () => {
  assert.notEqual(crc16([0x01, 0x02]), crc16([0x02, 0x01]));
});

// -------------------------------------------------------------------- withCrc

test('withCrc appends the CRC low byte first', () => {
  assert.deepEqual(withCrc([0x01, 0x03, 0x00, 0x00, 0x00, 0x01]), [0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0a]);
});

test('withCrc grows the payload by exactly two bytes', () => {
  const payload = [0x01, 0x03, 0x00, 0x00, 0x00, 0x0a];
  assert.equal(withCrc(payload).length, payload.length + 2);
  assert.deepEqual(withCrc([]), [0xff, 0xff]);
});

test('withCrc does not mutate its input', () => {
  const payload = [0x01, 0x02];
  const before = [...payload];
  withCrc(payload);
  assert.deepEqual(payload, before);
});

test('withCrc output carries a verifiable CRC', () => {
  const frame = withCrc([0x11, 0x22, 0x33]);
  assert.equal(crcOfFrame(frame), (frame[frame.length - 1] << 8) | frame[frame.length - 2]);
});

// -------------------------------------------------------------- buildReadFrame

test('buildReadFrame assembles a request with addressing and length', () => {
  const frame = buildReadFrame(1, 3, 0x0010, 0x0002);
  assert.equal(frame.length, 8);
  assert.deepEqual(frame.slice(0, 6), [0x01, 0x03, 0x00, 0x10, 0x00, 0x02]);
  assert.equal(crcOfFrame(frame), (frame[7] << 8) | frame[6]);
});

test('buildReadFrame matches the reference frame for 1/3/0/1', () => {
  assert.deepEqual(buildReadFrame(1, 3, 0, 1), [0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0a]);
});

test('buildReadFrame masks slave and function codes to 8 bits', () => {
  assert.equal(buildReadFrame(0x101, 3, 0, 1)[0], 0x01);
  assert.equal(buildReadFrame(-1, 3, 0, 1)[0], 0xff);
  assert.equal(buildReadFrame(1, 0x103, 0, 1)[1], 0x03);
});

test('buildReadFrame splits 16-bit start and count big-endian with masking', () => {
  const frame = buildReadFrame(1, 4, 0x12345, 0x10000);
  assert.deepEqual(frame.slice(2, 6), [0x23, 0x45, 0x00, 0x00]);
});

test('buildReadFrame handles the maximum single-read count', () => {
  const frame = buildReadFrame(247, 3, 0xffff, 125);
  assert.deepEqual(frame.slice(0, 6), [247, 3, 0xff, 0xff, 0x00, 0x7d]);
  assert.equal(crcOfFrame(frame), (frame[7] << 8) | frame[6]);
});

test('buildReadFrame changes the CRC when any field changes', () => {
  const base = buildReadFrame(1, 3, 0, 1);
  assert.notDeepEqual(buildReadFrame(2, 3, 0, 1), base);
  assert.notDeepEqual(buildReadFrame(1, 4, 0, 1), base);
  assert.notDeepEqual(buildReadFrame(1, 3, 1, 1), base);
  assert.notDeepEqual(buildReadFrame(1, 3, 0, 2), base);
});

// ----------------------------------------------------------- buildReadResponse

test('buildReadResponse prefixes the byte count and appends the CRC', () => {
  const frame = buildReadResponse(1, 3, [0x12, 0x34]);
  assert.equal(frame.length, 7);
  assert.deepEqual(frame.slice(0, 5), [0x01, 0x03, 0x02, 0x12, 0x34]);
  assert.equal(crcOfFrame(frame), (frame[6] << 8) | frame[5]);
  assert.deepEqual(frame, [0x01, 0x03, 0x02, 0x12, 0x34, 0xb5, 0x33]);
});

test('buildReadResponse supports an empty payload', () => {
  const frame = buildReadResponse(1, 3, []);
  assert.equal(frame.length, 5);
  assert.deepEqual(frame.slice(0, 3), [0x01, 0x03, 0x00]);
});

test('buildReadResponse masks the byte count to 8 bits', () => {
  const data = new Array<number>(256).fill(0x00);
  const frame = buildReadResponse(1, 3, data);
  assert.equal(frame[2], 0x00);
  assert.equal(frame.length, 3 + 256 + 2);
});

// --------------------------------------------------------------- broken frames

test('a flipped payload byte breaks the CRC of a read frame', () => {
  const frame = buildReadFrame(1, 3, 0, 1);
  const broken = [...frame];
  broken[3] ^= 0x01;
  assert.notEqual(crcOfFrame(broken), (broken[7] << 8) | broken[6]);
});

test('a truncated frame no longer has the expected length', () => {
  const frame = buildReadFrame(1, 3, 0x10, 2);
  assert.equal(frame.length, 8);
  assert.equal(frame.slice(0, -2).length, 6);
  assert.equal(frame.slice(0, -1).length, 7);
  // A read request is always 8 bytes, so a shorter buffer is rejected by length before the CRC is checked.
  assert.notEqual(frame.slice(0, -1).length, 8);
});

test('a frame with swapped CRC bytes is rejected', () => {
  const frame = buildReadFrame(1, 3, 0, 1);
  const swapped = [...frame.slice(0, -2), frame[7], frame[6]];
  assert.notEqual(crcOfFrame(swapped), (swapped[7] << 8) | swapped[6]);
});

test('a response with a wrong byte count is detectable by length', () => {
  const frame = buildReadResponse(1, 3, [0x12, 0x34]);
  assert.equal(frame[2], 2);
  assert.equal(frame.length, 3 + frame[2] + 2);

  const corrupted = [...frame];
  corrupted[2] = 3;
  assert.notEqual(corrupted.length, 3 + corrupted[2] + 2);
});

// --------------------------------------------------------- encode/decode chain

test('a built read response decodes back through the codec', () => {
  const value = 0.1;
  const data = encodePointValue({ type: MB_TYPE_FLOAT32, flags: 0 }, value);
  const frame = buildReadResponse(1, 3, data);
  const payload = frame.slice(3, 3 + frame[2]);
  const cells = [((payload[0] & 0xff) << 8) | payload[1], ((payload[2] & 0xff) << 8) | payload[3]];
  const decoded = decodeCells({ type: MB_TYPE_FLOAT32, registers: 0, flags: 0, scale: 0, offset: 0 }, cells);
  closeTo(decoded.value, 0.10000000149011612);
});

test('a 16-bit value survives the frame round trip', () => {
  const data = encodePointValue({ type: MB_TYPE_U16, flags: 0 }, 300);
  const frame = buildReadResponse(1, 3, data);
  assert.equal(frame[2], 2);
  const cells = [((frame[3] & 0xff) << 8) | frame[4]];
  assert.equal(decodeCells({ type: MB_TYPE_U16, registers: 0, flags: 0, scale: 0, offset: 0 }, cells).value, 300);
});

// ------------------------------------------------------------------ formatHex

test('formatHex renders upper-case zero-padded bytes', () => {
  assert.equal(formatHex([0x01, 0xab, 0xff]), '01 AB FF');
  assert.equal(formatHex([0x0a]), '0A');
  assert.equal(formatHex([0x00]), '00');
  assert.equal(formatHex([]), '');
});

test('formatHex masks each byte to 8 bits', () => {
  assert.equal(formatHex([0x1ff, -1]), 'FF FF');
});

test('formatHex matches withCrc output layout', () => {
  assert.equal(formatHex(withCrc([0x01, 0x03, 0x00, 0x00, 0x00, 0x01])), '01 03 00 00 00 01 84 0A');
});
