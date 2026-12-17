export const pathListDef = '/default.json';

/** Firmware serves every JSON/binary HTTP route under this prefix. */
export const API = '/api';

export const PATH_FS = `${API}/fs`;

export const pathTmp = '/tmp';
export const pathList = `${pathTmp}/dashboard.json`;
export const pathGPIO = `${pathTmp}/gpio.bin`;

export { KEY } from '@/generated/protocol';
