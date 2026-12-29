// node firmware/host/pack_pelusa.mjs [--check]
// Necesita FFmpeg en el PATH. El firmware consume los .inc ya generados.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';

const source = new URL('../graficos/pelusa/', import.meta.url);
const target = new URL('../main/pelusa/', import.meta.url);
const manifest = JSON.parse(readFileSync(new URL('animaciones.json', source), 'utf8'));
const actions = [
    'saludar', 'preguntar', 'contestar', 'dormir', 'preocuparse', 'enfadarse', 'hablar',
    'escuchar', 'pensar', 'activar', 'duda', 'exito', 'abrazo', 'cumpleanos', 'felicitar',
    'regalo', 'calendario', 'correo', 'buscar', 'parpadear', 'respirar'
];
const check = process.argv[2] === '--check';
assert.equal(process.argv.length, check ? 3 : 2, 'Uso: node pack_pelusa.mjs [--check]');
assert.deepEqual(manifest.screen, [480, 480]);
assert.deepEqual(manifest.sprite, [150, 150, 180, 180]);
assert.deepEqual(manifest.mouth_absolute, [224, 238, 32, 28]);
assert.deepEqual(manifest.mouth_relative, [74, 88, 32, 28]);
assert.deepEqual(Object.keys(manifest.animations).sort(), [...actions].sort());

const [, , side] = manifest.sprite;
const [mx, my, mw, mh] = manifest.mouth_relative;
const files = new Map();
let words = 0, bodies = 0, mouths = 0, loops = 0;

// Componer sobre negro antes de cuantizar evita bordes claros en las transparencias.
function rgb565(image, offset) {
    const a = image[offset + 3];
    const red = Math.round(image[offset] * a / 255);
    const green = Math.round(image[offset + 1] * a / 255);
    const blue = Math.round(image[offset + 2] * a / 255);
    return ((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3);
}

function decode(name) {
    const cols = name === 'hablar' ? 3 : 4;
    const rows = name === 'hablar' ? 3 : 1;
    const width = cols * side;
    const height = rows * side;
    const png = readFileSync(new URL('atlas/' + name + '.png', source));
    assert.equal(png.readUInt32BE(16), width, name + ' ancho');
    assert.equal(png.readUInt32BE(20), height, name + ' alto');
    const rgba = execFileSync('ffmpeg', [
        '-v', 'error', '-f', 'png_pipe', '-i', 'pipe:0', '-frames:v', '1',
        '-pix_fmt', 'rgba', '-f', 'rawvideo', 'pipe:1'
    ], { input: png, maxBuffer: width * height * 4 + 1024 });
    assert.equal(rgba.length, width * height * 4);
    return Array.from({ length: cols * rows }, (_, i) => {
        const base = (i % cols) * side + Math.floor(i / cols) * side * width;
        const frame = new Uint16Array(side * side);
        for (let y = 0; y < side; y++) {
            for (let x = 0; x < side; x++) {
                const offset = (base + y * width + x) * 4;
                if (name === 'hablar' && i && (x < mx || x >= mx + mw || y < my || y >= my + mh)) {
                    assert.equal(rgba.readUInt32LE(offset), rgba.readUInt32LE((y * width + x) * 4),
                        'El cuerpo cambia fuera del parche de boca en el fotograma ' + i);
                }
                frame[y * side + x] = rgb565(rgba, offset);
            }
        }
        return frame;
    });
}

// Una fila vacía ocupa dos ceros. Los huecos negros interiores se conservan.
function pack(frame) {
    const result = [];
    for (let y = 0; y < side; y++) {
        const row = frame.subarray(y * side, (y + 1) * side);
        let x = 0, end = side;
        while (end && !row[end - 1]) end--;
        while (x < end && !row[x]) x++;
        result.push(x, end - x, ...row.subarray(x, end));
    }
    return result;
}

function patch(frame) {
    const result = [];
    for (let y = my; y < my + mh; y++) {
        const start = y * side + mx;
        result.push(...frame.subarray(start, start + mw));
    }
    return result;
}

function hex(values) {
    words += values.length;
    return values.map((v, i) => (i % 16 ? '' : '\n') + '0x' + v.toString(16).padStart(4, '0')).join(',');
}

function sequence(id, frames, ms, count) {
    assert.equal(frames.length, ms.length);
    assert.ok(frames.length > 0);
    const steps = frames.map((f, i) => {
        assert.ok(Number.isInteger(f) && f >= 0 && f < count, id + ' fotograma ' + i);
        assert.ok(Number.isInteger(ms[i]) && ms[i] > 0 && ms[i] <= 65535, id + ' duración ' + i);
        return (i % 8 ? '' : '\n') + '{' + f + ',' + ms[i] + '}';
    });
    return 'static const struct pelusa_step ' + id + '[]={' + steps.join(',') + '\n};\n';
}

let timeline = '';
for (const name of actions) {
    const poses = decode(name);
    const { frames, ms, repeat } = manifest.animations[name];
    timeline += sequence('pasos_' + name, frames, ms, poses.length);
    if (repeat !== null) {
        // repeat contiene índices de poses. Usar la primera duración de cada pose.
        assert.ok(Array.isArray(repeat), name + ' repetición');
        const durations = repeat.map(f => ms[frames.indexOf(f)]);
        timeline += sequence('bucle_' + name, repeat, durations, poses.length);
        loops++;
    }

    const key = 'pelusa_' + name;
    const count = name === 'hablar' ? 1 : poses.length;
    bodies += count;
    const ids = [];
    let code = '';
    for (let i = 0; i < count; i++) {
        const id = key + '_' + i;
        ids.push(id);
        code += 'static const uint16_t ' + id + '[]={' + hex(pack(poses[i])) + '\n};\n';
    }
    code += 'static const uint16_t *const ' + key + '[' + count + ']={\n' + ids.join(',') + '\n};\n';
    if (name === 'hablar') {
        mouths += poses.length;
        code += 'static const uint16_t pelusa_bocas[9][32*28]={\n';
        code += poses.map(p => '{' + hex(patch(p)) + '\n}').join(',\n') + '\n};\n';
    }
    files.set(name + '.inc', code);
}
files.set('timeline.inc', timeline);
if (!check) mkdirSync(target, { recursive: true });
for (const [file, code] of files) {
    const path = new URL(file, target);
    if (check) assert.ok(readFileSync(path, 'utf8') === code, 'Regenera ' + file);
    else writeFileSync(path, code);
}
console.log('Pelusa. ' + (check ? 'Verificados ' : 'Generados ') + bodies + ' cuerpos, ' + mouths +
            ' bocas, ' + actions.length + ' secuencias y ' + loops + ' bucles. ' +
            (words * 2) + ' bytes de datos gráficos.');
