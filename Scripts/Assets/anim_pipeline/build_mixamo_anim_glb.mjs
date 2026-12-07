// Merge Mixamo skeleton-only FBX clips into ONE GLB (Y Bot mesh + skeleton),
// converting FBX cm -> glTF meters and stripping horizontal root motion so the
// clips stay in place (UE drives movement, animation must not).
//
// Usage: node build_mixamo_anim_glb.mjs <manifest.json> <out.glb>
// manifest: { "carrier": "path/Y_Bot.glb", "clips": [ { "name": "TC_Idle", "fbx": "..." } ] }
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import { basename } from 'node:path';
import * as THREE from 'three';
import { FBXLoader } from 'three/addons/loaders/FBXLoader.js';

const manifestPath = process.argv[2];
const outPath = process.argv[3];
if (!manifestPath || !outPath) {
  console.error('usage: node build_mixamo_anim_glb.mjs <manifest.json> <out.glb>');
  process.exit(2);
}
const manifest = JSON.parse(readFileSync(manifestPath, 'utf8'));

// ---------------------------------------------------------------- GLB reader
function readGlb(path) {
  const buf = readFileSync(path);
  const magic = buf.readUInt32LE(0);
  const version = buf.readUInt32LE(4);
  const length = buf.readUInt32LE(8);
  if (magic !== 0x46546c67 || version !== 2) throw new Error('not a GLB2: ' + path);
  let off = 12;
  let json = null;
  let bin = Buffer.alloc(0);
  while (off < length) {
    const chunkLen = buf.readUInt32LE(off);
    const chunkType = buf.readUInt32LE(off + 4);
    const data = buf.subarray(off + 8, off + 8 + chunkLen);
    off += 8 + chunkLen;
    if (chunkType === 0x4e4f534a) json = JSON.parse(data.toString('utf8'));
    else if (chunkType === 0x004e4942) bin = Buffer.from(data);
  }
  return { json, bin };
}

const { json: gltf, bin: baseBin } = readGlb(manifest.carrier);
if (!gltf.animations) gltf.animations = [];

// Ensure a single buffer (Y Bot GLB has one).
if (gltf.buffers.length !== 1) throw new Error('expected single glTF buffer');
let bufferBytes = Buffer.from(baseBin);
// glTF buffer byteLength may be smaller than padded BIN chunk.
const usedBytes = gltf.buffers[0].byteLength;
bufferBytes = bufferBytes.subarray(0, usedBytes);

function align4(n) { return (n + 3) & ~3; }

const chunks = [];           // { offset, data }
let cursor = bufferBytes.length;
function appendBuffer(data) {
  const pad = align4(cursor) - cursor;
  if (pad > 0) chunks.push({ offset: cursor, data: Buffer.alloc(pad) });
  cursor += pad;
  const offset = cursor;
  chunks.push({ offset, data });
  cursor += data.length;
  return offset;
}

// ---------------------------------------------------------------- node map
const nodeIndexByName = new Map();
gltf.nodes.forEach((n, i) => {
  const raw = n.name || '';
  const norm = raw.replace(/^mixamorig:?/, '');
  nodeIndexByName.set(norm, i);
  nodeIndexByName.set(raw, i);
});
const hipsIndex = nodeIndexByName.get('Hips');
if (hipsIndex === undefined) throw new Error('carrier has no Hips node');

const fbxLoader = new FBXLoader();

function addAccessorForFloats(floats, type, minMax = false) {
  const data = Buffer.alloc(floats.length * 4);
  for (let i = 0; i < floats.length; i++) data.writeFloatLE(floats[i], i * 4);
  const byteOffset = appendBuffer(data);
  const comps = type === 'SCALAR' ? 1 : type === 'VEC3' ? 3 : 4;
  const count = floats.length / comps;
  const acc = {
    bufferView: gltf.bufferViews.length,
    componentType: 5126,
    count,
    type,
  };
  if (minMax) {
    const min = new Array(comps).fill(Infinity);
    const max = new Array(comps).fill(-Infinity);
    for (let i = 0; i < count; i++) {
      for (let c = 0; c < comps; c++) {
        const v = floats[i * comps + c];
        if (v < min[c]) min[c] = v;
        if (v > max[c]) max[c] = v;
      }
    }
    acc.min = min;
    acc.max = max;
  }
  gltf.accessors.push(acc);
  gltf.bufferViews.push({
    buffer: 0,
    byteOffset,
    byteLength: data.length,
    target: 34962, // ARRAY_BUFFER
  });
  return gltf.accessors.length - 1;
}

let merged = 0;
const report = [];

for (const clipDef of manifest.clips) {
  if (!existsSync(clipDef.fbx)) {
    report.push(`MISS ${clipDef.name} ${clipDef.fbx}`);
    continue;
  }
  const buf = readFileSync(clipDef.fbx);
  const ab = buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.byteLength);
  let obj;
  try {
    obj = fbxLoader.parse(ab, '');
  } catch (e) {
    report.push(`FAIL ${clipDef.name} parse: ${e.message}`);
    continue;
  }
  const clip = obj.animations && obj.animations[0];
  if (!clip || !clip.tracks.length) {
    report.push(`FAIL ${clipDef.name} no tracks`);
    continue;
  }

  const samplers = [];
  const channels = [];
  let dropped = 0;

  for (const track of clip.tracks) {
    const dot = track.name.lastIndexOf('.');
    if (dot < 0) { dropped++; continue; }
    const rawNode = track.name.slice(0, dot);
    const prop = track.name.slice(dot + 1);
    if (!['position', 'quaternion', 'scale'].includes(prop)) { dropped++; continue; }
    const norm = rawNode.replace(/^mixamorig:?/, '');
    const nodeIdx = nodeIndexByName.get(norm);
    if (nodeIdx === undefined) { dropped++; continue; }

    const times = Array.from(track.times);
    const values = Array.from(track.values);
    const comps = prop === 'quaternion' ? 4 : 3;

    if (prop === 'position') {
      // FBX cm -> glTF m, and lock horizontal motion (in-place clips).
      let baseX = values[0];
      let baseZ = values[2];
      for (let i = 0; i < values.length; i += comps) {
        values[i] = baseX * 0.01;
        values[i + 1] = values[i + 1] * 0.01;
        values[i + 2] = baseZ * 0.01;
      }
    }

    const input = addAccessorForFloats(times, 'SCALAR', true);
    const output = addAccessorForFloats(values, comps === 4 ? 'VEC4' : 'VEC3', false);
    samplers.push({ input, output, interpolation: 'LINEAR' });
    channels.push({ sampler: samplers.length - 1, target: { node: nodeIdx, path: prop } });
  }

  if (!channels.length) {
    report.push(`FAIL ${clipDef.name} no mappable tracks (dropped ${dropped})`);
    continue;
  }

  // For looping clips, append the first frame at duration to close the cycle.
  // (Mixamo loops usually already end at the start pose; keep as-is when close.)
  const duration = Math.max(...clip.tracks.map(t => t.times[t.times.length - 1] || 0));

  gltf.animations.push({
    name: clipDef.name,
    samplers,
    channels,
  });
  merged++;
  report.push(`OK ${clipDef.name} dur=${duration.toFixed(2)}s tracks=${channels.length} dropped=${dropped}`);
}

// ---------------------------------------------------------------- write GLB
const totalLen = cursor;
if (gltf.buffers[0].byteLength < totalLen) gltf.buffers[0].byteLength = totalLen;

let jsonText = JSON.stringify(gltf);
const jsonBufRaw = Buffer.from(jsonText, 'utf8');
const jsonPad = align4(jsonBufRaw.length) - jsonBufRaw.length;
const jsonBuf = Buffer.concat([jsonBufRaw, Buffer.alloc(jsonPad, 0x20)]);

const binBufRaw = Buffer.alloc(totalLen);
bufferBytes.copy(binBufRaw, 0);
for (const c of chunks) c.data.copy(binBufRaw, c.offset);
const binPad = align4(binBufRaw.length) - binBufRaw.length;
const binBuf = Buffer.concat([binBufRaw, Buffer.alloc(binPad)]);

const header = Buffer.alloc(12);
header.writeUInt32LE(0x46546c67, 0);
header.writeUInt32LE(2, 4);
header.writeUInt32LE(12 + 8 + jsonBuf.length + 8 + binBuf.length, 8);
const jsonHeader = Buffer.alloc(8);
jsonHeader.writeUInt32LE(jsonBuf.length, 0);
jsonHeader.writeUInt32LE(0x4e4f534a, 4);
const binHeader = Buffer.alloc(8);
binHeader.writeUInt32LE(binBuf.length, 0);
binHeader.writeUInt32LE(0x004e4942, 4);

writeFileSync(outPath, Buffer.concat([header, jsonHeader, jsonBuf, binHeader, binBuf]));
writeFileSync(outPath + '.report.txt', report.join('\n') + `\nmerged=${merged} size=${(totalLen/1024/1024).toFixed(1)}MB\n`);
console.log(report.join('\n'));
console.log(`merged=${merged} -> ${outPath}`);
