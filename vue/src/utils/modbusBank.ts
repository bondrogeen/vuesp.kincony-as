import type { IModbusProfile } from '@/generated/protocol';
import type { IModbusVarView } from '@/types';
import { decodeCells, mbRegisters } from './modbusCodec.ts';

/** Timestamp in seconds used for `updated`; a parameter keeps the helpers deterministic in tests. */
const nowSeconds = (): number => Math.floor(Date.now() / 1000);

/**
 * Merge a Modbus bank range (start/count/quality) into the variable view.
 * Points that overlap the changed range are re-decoded; the rest are kept as is.
 */
export const applyBankRange = (
  profile: IModbusProfile,
  bank: Record<number, number>,
  vars: Record<string, IModbusVarView>,
  start: number,
  count: number,
  quality: number,
  now: number = nowSeconds(),
): Record<string, IModbusVarView> => {
  const next = { ...vars };

  for (let i = 0; i < profile.pointCount; i++) {
    const point = profile.points[i];
    const width = mbRegisters(point.type, point.registers);
    if (start >= point.local + width || point.local >= start + count) continue;

    const cells: number[] = [];
    for (let r = 0; r < width; r++) cells.push(bank[point.local + r] ?? 0);
    const decoded = decodeCells(point, cells);
    next[point.id] = {
      id: point.id,
      name: point.name,
      type: point.type,
      unit: point.unit,
      decimals: point.decimals,
      value: decoded.value,
      text: decoded.text,
      quality,
      updated: now,
    };
  }

  return next;
};

/** Rebuild every variable from the current bank contents, marking the values as fresh (quality 1). */
export const rebuildVars = (
  profile: IModbusProfile,
  bank: Record<number, number>,
  now: number = nowSeconds(),
): Record<string, IModbusVarView> => {
  const vars: Record<string, IModbusVarView> = {};

  for (let i = 0; i < profile.pointCount; i++) {
    const point = profile.points[i];
    const width = mbRegisters(point.type, point.registers);
    const cells: number[] = [];
    for (let r = 0; r < width; r++) cells.push(bank[point.local + r] ?? 0);
    const decoded = decodeCells(point, cells);
    vars[point.id] = {
      id: point.id,
      name: point.name,
      type: point.type,
      unit: point.unit,
      decimals: point.decimals,
      value: decoded.value,
      text: decoded.text,
      quality: 1,
      updated: now,
    };
  }

  return vars;
};
