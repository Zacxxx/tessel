const wasi_error = 8; // WASI EBADF. The engine has no file descriptors in the browser.

export function create_engine(module, sample_rate) {
    const {exports: audio} = new WebAssembly.Instance(module, {
        env: {emscripten_notify_memory_growth() {}},
        wasi_snapshot_preview1: {
            fd_write: () => wasi_error,
            fd_close: () => wasi_error,
            fd_seek: () => wasi_error,
        },
    });
    audio._initialize();
    if (!audio.tessel_init(sample_rate)) throw new Error('Unsupported device sample rate');
    return audio;
}

export function sample_points(audio, count) {
    return Array.from({length: count + 1}, (_, index) => audio.tessel_slice_point(index));
}

export function load_sample(audio, {left, right, rate, grid}) {
    if (left.length !== right.length || !audio.tessel_sample_prepare(left.length)) {
        throw new Error('Sample exceeds the frame limit');
    }
    for (const [channel, data] of [left, right].entries()) {
        const offset = audio.tessel_sample_channel(channel);
        new Float32Array(audio.memory.buffer, offset, data.length).set(data);
    }
    const count = audio.tessel_sample_commit(rate, grid);
    if (!count) throw new Error('Sample data could not be loaded');
    return sample_points(audio, count);
}
