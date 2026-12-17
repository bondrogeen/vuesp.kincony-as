#!/usr/bin/env node
// Generates vue/src/generated/scriptManifest.ts from src/generated/scriptManifest.h.
//
// The C++ header is the single source of truth for script events, external
// functions and limits. This script compiles a tiny host program that includes
// the header, prints it as JSON, and converts it to TypeScript.
//
// Usage:
//   node scripts/generators/script-manifest.mjs
//   node scripts/generators/script-manifest.mjs --check
//
// The generated header already reflects the project's feature flags (for example
// VUESP_MODBUS), so the web manifest matches the current build. The host build
// still gets the board and feature defines from vuesp.config.yaml, so platform
// guards such as ESP8266 / ESP32 / ARDUINO_ESP32C3_DEV are evaluated exactly as
// in firmware.
import { execFileSync } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const requireFromWeb = createRequire(new URL('../../vue/package.json', import.meta.url));
let YAML;
try {
  YAML = requireFromWeb('yaml');
} catch {
  console.error('[script-manifest] missing "yaml" dependency; run: cd vue && npm install');
  process.exit(1);
}

const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..');
const generator = join(root, 'scripts/generators/script_manifest_gen.cpp');
const output = join(root, 'vue/src/generated/scriptManifest.ts');
const check = process.argv.includes('--check');
const tempDir = mkdtempSync(join(tmpdir(), 'vuesp-manifest-'));
const binary = join(tempDir, 'manifest-gen');

// Defines the Arduino core passes for each board: scriptManifest.h and
// features.h branch on ESP8266, ESP32 and ARDUINO_ESP32C3_DEV.
const BOARD_DEFINES = {
  esp8266: ['ESP8266'],
  esp32: ['ESP32'],
  pico32: ['ESP32'],
  'esp32-c3': ['ESP32', 'ARDUINO_ESP32C3_DEV'],
  'esp32-c3-devkitm-1': ['ESP32', 'ARDUINO_ESP32C3_DEV'],
  'esp32-s3': ['ESP32'],
};

const configPath = join(root, 'vuesp.config.yaml');
let config;
try {
  config = YAML.parse(readFileSync(configPath, 'utf8')) ?? {};
} catch (error) {
  console.error(`[script-manifest] cannot read vuesp.config.yaml: ${error.message}`);
  process.exit(1);
}

const boardName = String(config.project?.board ?? 'esp8266');
const boardDefines = BOARD_DEFINES[boardName];
if (!boardDefines) {
  console.error(
    `[script-manifest] unknown project.board "${boardName}", expected ${Object.keys(BOARD_DEFINES).join(', ')}`,
  );
  process.exit(1);
}

const featureDefines = Object.entries(config.features ?? {})
  .filter(([, enabled]) => typeof enabled === 'boolean')
  .map(([name, enabled]) => `VUESP_${name.toUpperCase().replace(/-/g, '_')}=${enabled ? 1 : 0}`);

const defines = [...boardDefines, ...featureDefines].map((item) => `-D${item}`);

const quote = (value) =>
  `'${String(value)
    .replace(/\\/g, '\\\\')
    .replace(/'/g, "\\'")
    .replace(/\n/g, '\\n')
    .replace(/\r/g, '\\r')}'`;

try {
  execFileSync('g++', ['-std=c++11', ...defines, '-o', binary, generator], {
    stdio: 'pipe',
  });
  const manifest = JSON.parse(execFileSync(binary, { encoding: 'utf8' }));

  const splitArgs = (argsText) =>
    String(argsText)
      .split(',')
      .map((item) => item.trim())
      .filter(Boolean);

  const events = manifest.events.map((event) => ({
    id: event.id,
    name: event.name,
    params: event.params,
    args: splitArgs(event.args),
    description: event.description,
  }));
  const functions = manifest.functions.map((fn) => ({
    id: fn.id,
    name: fn.name,
    min: fn.minArgs,
    max: fn.maxArgs,
    ret: ['int', 'uint', 'float', 'string', 'array', 'none', 'any'][fn.ret] ?? 'int',
    description: fn.description,
  }));

  const lines = [
    '// AUTO-GENERATED from vuesp.config.yaml — do not edit by hand.',
    '// Run: node scripts/generators/script-manifest.mjs',
    '',
    'export const SCRIPT_EVENTS = [',
  ];

  for (const event of events) {
    lines.push(
      `  { id: ${event.id}, name: ${quote(event.name)}, params: ${event.params}, ` +
        `args: [${event.args.map(quote).join(', ')}], description: ${quote(event.description)} },`,
    );
  }

  lines.push('] as const;', '', 'export const SCRIPT_EVENT_ARG_NAMES: Readonly<Record<string, readonly string[]>> = {');
  for (const event of events) {
    lines.push(`  ${event.name}: [${event.args.map(quote).join(', ')}],`);
  }

  lines.push('};', '', 'export const SCRIPT_FUNCTIONS = [');
  for (const fn of functions) {
    lines.push(
      `  { id: ${fn.id}, name: ${quote(fn.name)}, min: ${fn.min}, max: ${fn.max}, ` +
        `ret: ${quote(fn.ret)}, description: ${quote(fn.description)} },`,
    );
  }

  lines.push('] as const;', '', 'export const SCRIPT_LIMITS = {');
  for (const [key, value] of Object.entries(manifest.limits)) {
    if (key === 'vars') {
      lines.push(`  vars: { ${Object.entries(value).map(([k, v]) => `${k}: ${v}`).join(', ')} },`);
    } else {
      lines.push(`  ${key}: ${value},`);
    }
  }
  lines.push('} as const;', '');

  const content = lines.join('\n');

  if (check) {
    if (!existsSync(output) || readFileSync(output, 'utf8') !== content) {
      console.error(
        '[script-manifest] generated file is stale; run: node scripts/generators/script-manifest.mjs',
      );
      process.exit(1);
    }
    console.log('[script-manifest] up to date');
  } else {
    writeFileSync(output, content);
    console.log(`[script-manifest] wrote ${output.replace(`${root}/`, '')}`);
  }
} finally {
  rmSync(tempDir, { recursive: true, force: true });
}
