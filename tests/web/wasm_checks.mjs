import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {test} from 'node:test';
import {create_engine, load_sample} from '../../src/web/engine_runtime.mjs';
import {DEFAULTS, PARAMS, demo_sample} from '../../src/web/instrument_data.mjs';

const module = await WebAssembly.compile(await readFile(process.argv[2] + '/tessel-engine.wasm'));

function instrument(rate = 48000) {
    const engine = create_engine(module, rate);
    for (const [parameter, value] of Object.entries(DEFAULTS)) {
        engine.tessel_set(PARAMS[parameter], value);
    }
    return engine;
}

function peak(engine, blocks = 20) {
    let maximum = 0;
    for (let block = 0; block < blocks; block++) {
        const offset = engine.tessel_render(128);
        for (const value of new Float32Array(engine.memory.buffer, offset, 256)) {
            assert(Number.isFinite(value));
            maximum = Math.max(maximum, Math.abs(value));
        }
    }
    return maximum;
}

test('demo transport renders from the original engine at 44.1 kHz and 48 kHz', () => {
    for (const rate of [44100, 48000]) {
        const engine = instrument(rate);
        assert.equal(peak(engine), 0);
        engine.tessel_set(PARAMS.preview, 1);
        assert(peak(engine, 75) > .04);
        assert(engine.tessel_step() >= 0);
        engine.tessel_panic();
        assert.equal(peak(engine), 0);
    }
});

test('the pattern gate mutes the demo and held notes reach the polyphonic synth', () => {
    const engine = instrument();
    engine.tessel_pattern(0);
    engine.tessel_set(PARAMS.preview, 1);
    assert.equal(peak(engine, 30), 0);
    engine.tessel_set(PARAMS.preview, 0);
    engine.tessel_set(PARAMS.arp, 0);
    engine.tessel_note(60, .9);
    assert(peak(engine) > .02);
    engine.tessel_note(60, 0);
    peak(engine, 800);
    assert(peak(engine) < .001);
});

test('the sampler loads stereo data by value, maps slices, and grows WebAssembly memory', () => {
    const engine = instrument();
    const sample = demo_sample();
    sample.left = new Float32Array(1536000).map((_, index) => sample.right[index % sample.right.length]);
    sample.right = sample.left.slice();
    const points = load_sample(engine, {...sample, grid: 1});
    assert.equal(points.length, 17);
    assert.equal(points.at(-1), sample.left.length);
    assert.equal(engine.tessel_sample_prepare(1536001), 0);
    engine.tessel_audition(0);
    assert(peak(engine) > .03);
});
