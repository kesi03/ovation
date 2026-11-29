// Scripted OVATION smoke test: notes, both pages, CLAP status buttons, WAV + PNGs.
//   node scripts/test.mjs
// Uses the vendored sdk/tools/wasmtest.mjs; no host CLAP API required.
import fs from 'fs';
import os from 'os';
import path from 'path';
import { execFileSync } from 'child_process';
import { fileURLToPath } from 'url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.dirname(here);
const wasm = path.join(root, 'sdk', 'build', 'ovation.wasm');
const scene = path.join(here, 'test-scene.json');
const out = process.env.OVATION_TEST_OUT || path.join(os.tmpdir(), 'ovation-test');

if (!fs.existsSync(wasm)) {
  console.error('missing sdk/build/ovation.wasm — run: sh scripts/build.sh');
  process.exit(2);
}
fs.mkdirSync(out, { recursive: true });
for (const f of fs.readdirSync(out)) if (f.endsWith('.png') || f.endsWith('.wav')) fs.unlinkSync(path.join(out, f));

const raw = execFileSync(process.execPath, [
  path.join(root, 'sdk', 'tools', 'wasmtest.mjs'), wasm, scene, out,
], { encoding: 'utf8', cwd: root });
const line = raw.trim().split(/\r?\n/).filter(Boolean).pop();
const result = JSON.parse(line);

const shots = ['01-sound-page', '02-clap-page', '03-load-status', '04-back-to-sound'];
const missing = shots.filter((n) => !fs.existsSync(path.join(out, n + '.png')));
const problems = [];
if (!(result.peak > 0.05)) problems.push('audio peak too low: ' + result.peak);
if (result.nan !== 0) problems.push('NaN samples: ' + result.nan);
if (!(result.draw_max_ms < 10)) problems.push('slow draw: ' + result.draw_max_ms + ' ms');
if (missing.length) problems.push('missing screenshots: ' + missing.join(', '));

console.log(JSON.stringify({
  peak: result.peak, rms: result.rms, nan: result.nan,
  out_hash: result.out_hash, draw_max_ms: result.draw_max_ms,
  shots: shots.map((n) => path.join(out, n + '.png')),
  audio: path.join(out, 'audio.wav'),
  problems,
}, null, 2));
if (problems.length) process.exit(1);
