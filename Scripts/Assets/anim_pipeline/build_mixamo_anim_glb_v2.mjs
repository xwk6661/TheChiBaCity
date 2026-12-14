// Build one GLB (skinned Y Bot mesh + N Mixamo clips) via three.js GLTFExporter.
// FBX in -> GLB out, so the exporter owns all coordinate / bone-axis conversion.
//
// Usage: node build_mixamo_anim_glb_v2.mjs <manifest.json> <out.glb>
// manifest: { "carrier_fbx": "...", "clips": [ { "name": "TC_Idle", "fbx": "..." } ] }
//
// 入库的 manifest 使用相对路径（DevAsset/...），换机器时只需设置 dev asset 根目录：
//   DEV_ASSET_ROOT=E:/llmUsage  （指向 DevAsset 的父目录）
// 绝对路径（带盘符或以 / 开头）仍按原样使用，兼容旧的本地 manifest。
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import * as THREE from 'three';
import { FBXLoader } from 'three/addons/loaders/FBXLoader.js';
import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js';

const DEV_ROOT = process.env.DEV_ASSET_ROOT || '';
const isAbs = (p) => /^([A-Za-z]:[\\/]|[\\/])/.test(p);
function resolveAsset(p) {
  if (!p || isAbs(p)) return p;
  if (!DEV_ROOT) {
    throw new Error(
      'manifest 使用相对路径，但未设置 DEV_ASSET_ROOT（应指向 DevAsset 的父目录，如 E:/llmUsage）');
  }
  return DEV_ROOT.replace(/[\\/]+$/, '') + '/' + p.replace(/^[\\/]+/, '');
}

const manifest = JSON.parse(readFileSync(process.argv[2], 'utf8'));
const outPath = process.argv[3];
const loader = new FBXLoader();

// Minimal FileReader for Node: GLTFExporter uses it to flatten the binary blob.
if (typeof globalThis.FileReader === 'undefined') {
  globalThis.FileReader = class {
    readAsArrayBuffer(blob) {
      blob.arrayBuffer().then((buf) => {
        this.result = buf;
        if (this.onloadend) this.onloadend();
      });
    }
    readAsDataURL(blob) {
      blob.arrayBuffer().then((buf) => {
        this.result = `data:${blob.type || 'application/octet-stream'};base64,${Buffer.from(buf).toString('base64')}`;
        if (this.onloadend) this.onloadend();
      });
    }
  };
}

function loadFbx(path) {
  const b = readFileSync(path);
  return loader.parse(b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength), '');
}

const norm = (s) => (s || '').replace(/^mixamorig:?/, '');

// ---------------------------------------------------------------- carrier
const root = loadFbx(resolveAsset(manifest.carrier_fbx));
root.animations = [];
// FBX is authored in centimetres; glTF (and UE's glTF importer) assumes metres.
// Keep bone translations in cm and put the unit conversion on the scene root,
// exactly like the original Mixamo character GLBs.
root.scale.setScalar(0.01);
root.updateMatrixWorld(true);

// No textures / lights / cameras: only mesh + skeleton matters for animation import.
root.traverse((o) => {
  if (o.isLight || o.isCamera) o.visible = false;
  if (o.isMesh || o.isSkinnedMesh) {
    o.material = new THREE.MeshStandardMaterial({ color: 0x9aa0a6, roughness: 0.9, metalness: 0.0 });
    o.frustumCulled = false;
    o.castShadow = false;
    o.receiveShadow = false;
  }
});

// The Mixamo "with skin" FBX carries TWO skinned meshes, each with its own cloned
// bone hierarchy (130 bones, duplicate names). Interchange then appends hash
// suffixes to every animation track and the clips stop binding to the skeleton.
// Keep the densest mesh (Alpha_Surface, bound to the real Armature bones) and
// delete the cloned bone set so the exported GLB has exactly one 65-bone skin.
const skinnedMeshes = [];
root.traverse((o) => { if (o.isSkinnedMesh) skinnedMeshes.push(o); });
skinnedMeshes.sort((a, b) => b.geometry.attributes.position.count - a.geometry.attributes.position.count);
const keptMesh = skinnedMeshes[0];
for (const m of skinnedMeshes) {
  if (m !== keptMesh && m.parent) m.parent.remove(m);
}
const keptBones = new Set(keptMesh.skeleton.bones);
const duplicateBones = [];
root.traverse((o) => { if (o.isBone && !keptBones.has(o)) duplicateBones.push(o); });
for (const b of duplicateBones.reverse()) {
  if (b.parent) b.parent.remove(b);
}
const boneByNorm = new Map();
root.traverse((o) => { if (o.isBone) boneByNorm.set(norm(o.name), o.name); });

// ---------------------------------------------------------------- clips
const clips = [];
const report = [];
for (const def of manifest.clips) {
  const clipFbx = resolveAsset(def.fbx);
  if (!existsSync(clipFbx)) { report.push(`MISS ${def.name}`); continue; }
  let src;
  try { src = loadFbx(clipFbx); } catch (e) { report.push(`FAIL ${def.name} ${e.message}`); continue; }
  const srcClip = src.animations && src.animations[0];
  if (!srcClip) { report.push(`FAIL ${def.name} no clip`); continue; }

  const tracks = [];
  let dropped = 0;
  for (const t of srcClip.tracks) {
    const dot = t.name.lastIndexOf('.');
    const rawNode = t.name.slice(0, dot);
    const prop = t.name.slice(dot + 1);
    if (!['position', 'quaternion', 'scale'].includes(prop)) { dropped++; continue; }
    const boneName = boneByNorm.get(norm(rawNode));
    if (!boneName) { dropped++; continue; }
    const isHips = norm(rawNode) === 'Hips';
    const values = t.values.slice();
    if (isHips && prop === 'position') {
      // In-place: keep vertical bob, lock horizontal drift (three/FBX is Y-up).
      const x0 = values[0];
      const z0 = values[2];
      for (let i = 0; i < values.length; i += 3) {
        values[i] = x0;
        values[i + 2] = z0;
      }
    }
    const Ctor = prop === 'quaternion' ? THREE.QuaternionKeyframeTrack : THREE.VectorKeyframeTrack;
    tracks.push(new Ctor(`${boneName}.${prop}`, t.times, values));
  }
  if (!tracks.length) { report.push(`FAIL ${def.name} no tracks`); continue; }

  const clip = new THREE.AnimationClip(def.name, srcClip.duration, tracks);
  clips.push(clip);
  report.push(`OK ${def.name} dur=${srcClip.duration.toFixed(2)} tracks=${tracks.length} dropped=${dropped}`);
}

root.animations = clips;

// ---------------------------------------------------------------- export
const exporter = new GLTFExporter();
exporter.parse(
  root,
  (result) => {
    const buf = Buffer.from(result);
    writeFileSync(outPath, buf);
    writeFileSync(outPath + '.report.txt', report.join('\n') + `\nclips=${clips.length} size=${(buf.length / 1048576).toFixed(1)}MB\n`);
    console.log(report.join('\n'));
    console.log(`clips=${clips.length} -> ${outPath}`);
  },
  (err) => {
    console.error('EXPORT FAILED', err);
    writeFileSync(outPath + '.report.txt', report.join('\n') + '\nEXPORT FAILED ' + String(err) + '\n');
    process.exit(1);
  },
  { binary: true, animations: clips, embedImages: false, onlyVisible: false }
);
