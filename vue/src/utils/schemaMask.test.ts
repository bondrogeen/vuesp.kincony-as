import test from 'node:test';
import assert from 'node:assert/strict';

import { compareSchemaMask } from './schemaMask.ts';

test('compareSchemaMask reports no difference for identical masks', () => {
  const check = compareSchemaMask(['dashboard', 'script', 'storage'], ['storage', 'script', 'dashboard']);

  assert.deepEqual(check.missing, []);
  assert.deepEqual(check.extra, []);
  assert.deepEqual(check.expected, ['dashboard', 'script', 'storage']);
  assert.deepEqual(check.actual, ['storage', 'script', 'dashboard']);
});

test('compareSchemaMask lists modules the device does not report as missing', () => {
  const check = compareSchemaMask(['dashboard', 'script'], ['dashboard']);

  assert.deepEqual(check.missing, ['script']);
  assert.deepEqual(check.extra, []);
});

test('compareSchemaMask lists modules the web build does not expect as extra', () => {
  const check = compareSchemaMask(['dashboard'], ['dashboard', 'modbus']);

  assert.deepEqual(check.missing, []);
  assert.deepEqual(check.extra, ['modbus']);
});

test('compareSchemaMask reports missing and extra in the same check', () => {
  const check = compareSchemaMask(['dashboard', 'script'], ['dashboard', 'serial']);

  assert.deepEqual(check.missing, ['script']);
  assert.deepEqual(check.extra, ['serial']);
});

test('compareSchemaMask handles empty masks', () => {
  assert.deepEqual(compareSchemaMask([], []), { expected: [], actual: [], missing: [], extra: [] });
  assert.deepEqual(compareSchemaMask(['script'], []), {
    expected: ['script'],
    actual: [],
    missing: ['script'],
    extra: [],
  });
  assert.deepEqual(compareSchemaMask([], ['script']), {
    expected: [],
    actual: ['script'],
    missing: [],
    extra: ['script'],
  });
});

test('compareSchemaMask collapses duplicates on both sides', () => {
  const check = compareSchemaMask(['script', 'script', 'storage'], ['storage', 'storage', 'script']);

  assert.deepEqual(check.expected, ['script', 'storage']);
  assert.deepEqual(check.actual, ['storage', 'script']);
  assert.deepEqual(check.missing, []);
  assert.deepEqual(check.extra, []);
});

test('compareSchemaMask collapses duplicates when the module is missing', () => {
  const check = compareSchemaMask(['script', 'script'], ['storage']);

  assert.deepEqual(check.missing, ['script']);
  assert.deepEqual(check.extra, ['storage']);
});
