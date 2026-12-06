import {create_engine, load_sample, sample_points} from './engine_runtime.mjs';
import {PARAMS} from './instrument_data.mjs';

class TesselProcessor extends AudioWorkletProcessor {
    constructor(options) {
        super();
        this.engine = create_engine(options.processorOptions.module, sampleRate);
        this.frame_count = 0;
        this.peak = 0;
        this.output = null;
        this.port.onmessage = ({data}) => this.receive(data);
        this.port.postMessage({type: 'ready', rate: sampleRate});
    }

    receive(message) {
        const audio = this.engine;
        switch (message.type) {
            case 'settings':
                for (const [name, value] of Object.entries(message.values)) {
                    if (Object.hasOwn(PARAMS, name)) audio.tessel_set(PARAMS[name], value);
                }
                break;
            case 'pattern':
                audio.tessel_pattern(message.mask);
                break;
            case 'note':
                audio.tessel_note(message.note, message.velocity);
                break;
            case 'panic':
                audio.tessel_panic();
                break;
            case 'audition':
                audio.tessel_audition(message.index);
                break;
            case 'sample':
                try {
                    const points = load_sample(audio, message);
                    this.port.postMessage({type: 'sample', id: message.id, points});
                } catch (error) {
                    this.port.postMessage({type: 'sample-error', id: message.id, message: error.message});
                }
                break;
            case 'slice-map': {
                const count = audio.tessel_slice_map(message.grid);
                this.port.postMessage({type: 'sample', id: message.id, points: sample_points(audio, count)});
                break;
            }
        }
    }

    process(_inputs, outputs) {
        const [left, right] = outputs[0];
        if (!left) return true;
        const audio = this.engine;
        for (let offset = 0; offset < left.length; offset += 512) {
            const frames = Math.min(left.length - offset, 512);
            const pointer = audio.tessel_render(frames);
            if (this.output?.buffer !== audio.memory.buffer) {
                this.output = new Float32Array(audio.memory.buffer, pointer, 1024);
            }
            const data = this.output;
            for (let i = 0; i < frames; i++) {
                const l = data[i * 2];
                const r = data[i * 2 + 1];
                left[offset + i] = l;
                if (right) right[offset + i] = r;
                this.peak = Math.max(this.peak, Math.abs(l), Math.abs(r));
            }
        }
        this.frame_count += left.length;
        if (this.frame_count >= sampleRate / 28) {
            this.port.postMessage({type: 'meter', peak: this.peak, step: audio.tessel_step(), slice: audio.tessel_played_slice()});
            this.frame_count = this.peak = 0;
        }
        return true;
    }
}

registerProcessor('tessel-engine', TesselProcessor);
