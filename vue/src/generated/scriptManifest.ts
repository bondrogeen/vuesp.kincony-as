// AUTO-GENERATED from vuesp.config.yaml — do not edit by hand.
// Run: node scripts/generators/script-manifest.mjs

export const SCRIPT_EVENTS = [
  { id: 1, name: 'btn', params: 2, args: ['gpio', 'value'], description: 'button edge' },
  { id: 2, name: 'btn_c', params: 3, args: ['gpio', 'value', 'count'], description: 'button click' },
  { id: 3, name: 'btn_l', params: 2, args: ['gpio', 'value'], description: 'button long press' },
  { id: 4, name: 'btn_r', params: 2, args: ['gpio', 'value'], description: 'button hold repeat' },
  { id: 5, name: 'ir', params: 1, args: ['code'], description: 'NEC IR code' },
  { id: 6, name: 'time', params: 2, args: ['hours', 'minutes'], description: 'uptime clock' },
  { id: 7, name: 'record_done', params: 1, args: ['ok'], description: 'recording finished' },
  { id: 8, name: 'play_done', params: 1, args: ['ok'], description: 'playback finished' },
  { id: 10, name: 'udp', params: 3, args: ['peer', 'type', 'size'], description: 'UDP packet' },
] as const;

export const SCRIPT_EVENT_ARG_NAMES: Readonly<Record<string, readonly string[]>> = {
  btn: ['gpio', 'value'],
  btn_c: ['gpio', 'value', 'count'],
  btn_l: ['gpio', 'value'],
  btn_r: ['gpio', 'value'],
  ir: ['code'],
  time: ['hours', 'minutes'],
  record_done: ['ok'],
  play_done: ['ok'],
  udp: ['peer', 'type', 'size'],
};

export const SCRIPT_FUNCTIONS = [
  { id: 1, name: 'fade', min: 3, max: 3, ret: 'int', description: 'PWM fade' },
  { id: 2, name: 'udp', min: 2, max: 2, ret: 'int', description: 'send UDP data' },
  { id: 3, name: 'beep', min: 1, max: 2, ret: 'int', description: 'speaker tone frequency and duration' },
  { id: 4, name: 'micLevel', min: 0, max: 0, ret: 'uint', description: 'microphone level 0..100' },
  { id: 5, name: 'irCode', min: 0, max: 0, ret: 'uint', description: 'last NEC IR code' },
  { id: 6, name: 'rgb', min: 2, max: 4, ret: 'int', description: 'set RGB strip color' },
  { id: 8, name: 'udpData', min: 1, max: 1, ret: 'any', description: 'read UDP payload' },
  { id: 9, name: 'play', min: 1, max: 2, ret: 'int', description: 'play WAV/MP3 file from storage' },
  { id: 10, name: 'playStop', min: 0, max: 0, ret: 'int', description: 'stop WAV playback' },
  { id: 11, name: 'record', min: 0, max: 2, ret: 'int', description: 'start WAV recording' },
  { id: 12, name: 'recordStop', min: 0, max: 0, ret: 'int', description: 'stop WAV recording' },
  { id: 14, name: 'ds', min: 1, max: 1, ret: 'float', description: 'Dallas temperature' },
  { id: 15, name: 'dsCount', min: 0, max: 0, ret: 'uint', description: 'Dallas sensor count' },
] as const;

export const SCRIPT_LIMITS = {
  maxSavedScripts: 15,
  cacheSlots: 6,
  maxScripts: 15,
  maxContexts: 15,
  maxCodeBytes: 512,
  stackSize: 64,
  scratchBytes: 256,
  maxStringLen: 32,
  maxArrayLen: 64,
  maxEventParams: 4,
  instrPerTick: 32,
  usPerTick: 300,
  updateBudgetUs: 3000,
  vars: { u: 10, i: 10, f: 5, s: 2, a: 5, p: 40, e: 4, c: 4 },
} as const;
