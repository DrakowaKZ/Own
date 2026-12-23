// Makes light meshes from the scans of Poly Haven (CC0). Run by bake.py: node simplify.mjs <folder with the glTF files> <out folder> <jobs as JSON>
// A job: {name, source, node?: number of the piece in the file, triangles}
import { readFileSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
const need = createRequire(process.cwd() + '/');
const { NodeIO } = need('@gltf-transform/core');
const { MeshoptSimplifier: simplifier } = need('meshoptimizer');
await simplifier.ready;
const [source, out, list] = process.argv.slice(2), io = new NodeIO(), files = {};
for (const job of JSON.parse(readFileSync(list))) {
    const doc = files[job.source] ??= await io.read(`${source}/${job.folder}/${job.source}/${job.source}.gltf`);
    let nodes = doc.getRoot().listNodes().filter(n => n.getMesh());
    if (job.node !== undefined) nodes = nodes.filter((_, k) => [job.node].flat().includes(k));
    const parts = [];
    for (const node of nodes) for (const prim of node.getMesh().listPrimitives()) {
        const m = node.getWorldMatrix(), get = k => prim.getAttribute(k)?.getArray();
        const p = get('POSITION'), n = get('NORMAL'), t = get('TEXCOORD_0'), count = p.length / 3, v = new Float32Array(count * 8);
        for (let i = 0; i < count; i++) {
            const [x, y, z] = p.subarray(3 * i, 3 * i + 3), [a, b, c] = n.subarray(3 * i, 3 * i + 3);
            for (let k = 0; k < 3; k++) {
                v[8 * i + k] = m[k] * x + m[4 + k] * y + m[8 + k] * z + m[12 + k];
                v[8 * i + 3 + k] = m[k] * a + m[4 + k] * b + m[8 + k] * c;
            }
            v[8 * i + 6] = t[2 * i]; v[8 * i + 7] = t[2 * i + 1];
        }
        parts.push({ v, index: Uint32Array.from(prim.getIndices().getArray()), material: prim.getMaterial().getName() });
    }
    const all = parts.reduce((s, q) => s + q.index.length / 3, 0), share = Math.min(1, job.triangles / all), result = [];
    for (const { v, index, material } of parts) {
        const place = new Float32Array(v.length / 8 * 3), rest = new Float32Array(v.length / 8 * 5);
        for (let i = 0; i < v.length / 8; i++) { place.set(v.subarray(8 * i, 8 * i + 3), 3 * i); rest.set(v.subarray(8 * i + 3, 8 * i + 8), 5 * i); }
        const target = Math.max(3, Math.floor(index.length / 3 * share)) * 3;
        const [low, error] = share < 1 ? simplifier.simplifyWithAttributes(index, place, 3, rest, 5, [.3, .3, .3, .6, .6], null, target, 1.0, job.loose ? ['Prune'] : []) : [index, 0];
        const map = new Map(), vertices = [], faces = [];
        for (const i of low) {
            if (!map.has(i)) { map.set(i, map.size); vertices.push(...v.subarray(8 * i, 8 * i + 8)); }
            faces.push(map.get(i));
        }
        const file = `${job.name}_${result.length}`;
        writeFileSync(`${out}/${file}.v`, Buffer.from(Float32Array.from(vertices).buffer));
        writeFileSync(`${out}/${file}.i`, Buffer.from(Uint32Array.from(faces).buffer));
        result.push({ file, material });
        console.log(job.name, material, index.length / 3, '->', faces.length / 3, 'error', error.toFixed(4));
    }
    writeFileSync(`${out}/${job.name}.json`, JSON.stringify(result));
}
