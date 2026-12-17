export interface IDemoDevice {
  voltage: number;
  current: number;
  SOC: number;
  capacity: number;
  fccRaw: number;
  cycle: number;
  cell1: number;
  cell2: number;
  cell3: number;
  cell4: number;
  temp1: number;
  temp2: number;
  temp3: number;
  temp4: number;
  cellCount: number;
  tempCount: number;
  status3: number;
  protectionStatus: number;
  version: string;
  serial: string;
  lastTime: number;
}

export interface IDemoEnvironment {
  humidity: number;
  co2: number;
  power: number;
}

export const demoDevice: IDemoDevice = {
  voltage: 12984,
  current: -125,
  SOC: 78,
  capacity: 5200,
  fccRaw: 10000,
  cycle: 42,
  cell1: 3248,
  cell2: 3251,
  cell3: 3246,
  cell4: 3249,
  temp1: 221,
  temp2: 224,
  temp3: 219,
  temp4: 222,
  cellCount: 4,
  tempCount: 4,
  status3: 6,
  protectionStatus: 0,
  version: 'Saihang 1.2',
  serial: 'SN-001',
  lastTime: Date.now(),
};

export const demoChartValues: number[] = [12, 18, 9, 22, 17, 25, 20, 28, 24, 30, 26, 33];

export const demoEnvironment: IDemoEnvironment = {
  humidity: 46,
  co2: 612,
  power: 1.8,
};
