import {
    DEFAULTS, DEFAULT_PATTERN, KEY_CODES, KEY_LABELS, MACROS, MAX_SAMPLE_FRAMES,
    MODES, NOTE_NAMES, PRESETS, demo_sample,
} from './instrument_data.mjs';
import {create_waveform} from './waveform.mjs';

const select = (query) => document.querySelector(query);
const settings = {...DEFAULTS};
const held = new Map();
const note_counts = new Map();
const controls = new Map();
const switches = new Map();
let pattern = DEFAULT_PATTERN;
let keyboard_octave = 4;
let keyboard_layout = 'qwerty';
let current_sample = demo_sample();
let sample_request = 0;
let message_id = 0;
let grid = false;
let active_step = -1;
let active_slice = -1;
let context;
let node;
let opening;

const play = select('#play');
const status = select('#audio-status');
const preset = select('#preset');
const sample_status = select('#sample-status');
const meter = select('#meter');
const slice_pads = select('#slice-pads');
const waveform = create_waveform(select('#sample-view'));

function set_status(text, kind) {
    status.textContent = text;
    status.toggleAttribute('data-error', kind === 'error');
    status.toggleAttribute('data-ready', kind === 'ready');
}

function send(message) {
    node?.port.postMessage(message);
}

function show_slices(points) {
    const count = Math.max(0, points.length - 1);
    waveform.set_points(points);
    active_slice = -1;
    select('#sample-count').textContent = count ? count + (count === 1 ? ' slice' : ' slices') : '';
    slice_pads.replaceChildren(...Array.from({length: count}, (_, index) => {
        const pad = button(String(index + 1).padStart(2, '0'));
        pad.setAttribute('aria-label', 'Audition slice ' + (index + 1));
        pad.addEventListener('click', () => with_audio(() => send({type: 'audition', index})));
        return pad;
    }));
}

function receive({data}) {
    if (data.type === 'meter') {
        meter.value = Math.max(data.peak * 2, meter.value * .76);
        const step = data.step;
        if (step !== active_step) {
            step_buttons[active_step]?.classList.remove('is-current');
            step_buttons[step]?.classList.add('is-current');
            active_step = step;
        }
        const slice = data.slice;
        if (slice !== active_slice) {
            slice_pads.children[active_slice]?.classList.remove('is-current');
            slice_pads.children[slice]?.classList.add('is-current');
            waveform.highlight(slice);
            active_slice = slice;
        }
    }
    if (data.id !== message_id) return;
    if (data.type === 'sample') {
        show_slices(data.points);
        sample_status.classList.add('sr');
        sample_status.textContent = current_sample.name + ' loaded';
    } else if (data.type === 'sample-error') {
        show_sample_error(data.message);
    }
}

async function make_node() {
    const wasm_url = new URL('./tessel-engine.wasm', import.meta.url);
    const compiled = fetch(wasm_url).then(async (response) => {
        if (!response.ok) throw new Error('Engine download failed');
        return WebAssembly.compile(await response.arrayBuffer());
    });
    const [module] = await Promise.all([
        compiled,
        context.audioWorklet.addModule(new URL('./audio_worklet.mjs', import.meta.url)),
    ]);
    const next = new AudioWorkletNode(context, 'tessel-engine', {
        numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2], processorOptions: {module},
    });
    try {
        await new Promise((resolve, reject) => {
            const timeout = setTimeout(() => reject(new Error('Audio engine timed out')), 8000);
            next.port.onmessage = ({data}) => {
                if (data.type !== 'ready') return;
                clearTimeout(timeout);
                resolve();
            };
            next.onprocessorerror = () => {
                clearTimeout(timeout);
                reject(new Error('Audio engine failed to start'));
            };
            next.connect(context.destination);
        });
    } catch (error) {
        next.disconnect();
        next.port.close();
        throw error;
    }
    next.port.onmessage = receive;
    next.onprocessorerror = () => {
        next.disconnect();
        next.port.close();
        node = undefined;
        opening = undefined;
        release_all();
        set_transport(false);
        set_status('Audio stopped. Press play to restart.', 'error');
    };
    node = next;
    send({type: 'settings', values: settings});
    send({type: 'pattern', mask: pattern});
    send_sample();
    for (const note of note_counts.keys()) send({type: 'note', note, velocity: .86});
    set_status((context.sampleRate / 1000).toFixed(1) + ' kHz · Stereo', 'ready');
}

async function enable_audio() {
    if (!window.AudioContext) throw new Error('This browser does not support Web Audio');
    context ??= new AudioContext({latencyHint: 'interactive'});
    if (!context.audioWorklet) throw new Error('Open this instrument in a browser with AudioWorklet support over HTTPS');
    const resume = context.state === 'running' ? Promise.resolve() : context.resume();
    if (!opening) {
        set_status('Starting audio…');
        opening = make_node().catch((error) => {
            opening = undefined;
            throw error;
        });
    }
    await Promise.all([resume, opening]);
}

function with_audio(action) {
    void enable_audio().then(action).catch((error) => {
        set_transport(false);
        release_all();
        set_status(error.message || 'Audio could not start', 'error');
    });
}

function update_parameter(name, value) {
    if (!Number.isFinite(value)) return;
    settings[name] = value;
    send({type: 'settings', values: {[name]: value}});
}

function button(label, class_name = '') {
    const element = document.createElement('button');
    element.type = 'button';
    element.className = class_name;
    element.textContent = label;
    return element;
}

function apply_form_values() {
    for (const [name, input] of controls) {
        if (input.tagName === 'SELECT') {
            const option = Array.from(input.options).find((item) => Number(item.value) === settings[name]);
            if (option) input.value = option.value;
        } else {
            input.value = String(settings[name]);
        }
        update_output(name);
    }
    for (const [name, control] of switches) control.setAttribute('aria-pressed', String(Boolean(settings[name])));
    voice_buttons.forEach((element, index) => element.setAttribute('aria-pressed', String(index === settings.mode)));
    update_steps();
}

function update_output(name) {
    const output = document.getElementById(name + '-value');
    if (!output) return;
    const value = settings[name];
    const precision = ['attack', 'decay', 'release'].includes(name);
    output.value = precision ? Math.round(value * 1000) + ' ms' : name === 'cutoff' ? value + ' Hz' : Math.round(value * 100);
}

function update_steps() {
    step_buttons.forEach((element, index) => {
        element.setAttribute('aria-pressed', String(Boolean(pattern & (1 << index))));
        element.disabled = index >= settings.steps;
    });
}

function mark_custom() { preset.value = ''; }

function set_transport(playing) {
    settings.preview = Number(playing);
    send({type: 'settings', values: {preview: settings.preview}});
    play.setAttribute('aria-pressed', String(playing));
    select('#play-label').textContent = playing ? 'Stop demo' : 'Play demo';
    select('#play-glyph').textContent = playing ? '■' : '▶';
}

function select_mode(index) {
    update_parameter('mode', index);
    voice_buttons.forEach((element, voice) => element.setAttribute('aria-pressed', String(voice === index)));
    mark_custom();
}

function send_sample() {
    send({type: 'sample', id: ++message_id, grid, ...current_sample});
}

function show_sample_error(message) {
    sample_status.textContent = message;
    sample_status.classList.remove('sr');
    sample_status.dataset.error = '';
}

function open_sample(sample) {
    current_sample = sample;
    select('#sample-name').textContent = sample.name;
    sample_status.removeAttribute('data-error');
    sample_status.classList.add('sr');
    show_slices([]);
    waveform.load(sample.left);
    send_sample();
    select_mode(3);
}

async function import_file(file) {
    if (!file) return;
    const request = ++sample_request;
    try {
        if (file.size > 24 * 1024 * 1024) throw new Error('Choose an audio file under 24 MB.');
        sample_status.removeAttribute('data-error');
        sample_status.classList.remove('sr');
        sample_status.textContent = 'Decoding sample…';
        // Decode without starting or interrupting the live AudioContext.
        const decoder = new OfflineAudioContext(2, 1, 48000);
        const decoded = await decoder.decodeAudioData(await file.arrayBuffer());
        if (request !== sample_request) return;
        if (decoded.length < 1 || decoded.length > MAX_SAMPLE_FRAMES) throw new Error('Choose a sample 32 seconds or shorter.');
        const left = decoded.getChannelData(0);
        const right = decoded.getChannelData(decoded.numberOfChannels > 1 ? 1 : 0);
        open_sample({name: file.name, rate: decoded.sampleRate, left, right});
        if (!node) sample_status.textContent = file.name + ' ready. Play a note to hear it.';
    } catch (error) {
        if (request === sample_request) {
            show_sample_error(error.name === 'EncodingError' ? 'This audio file could not be decoded.' : error.message);
        }
    }
}

function pitch_for(index) { return (keyboard_octave + 1) * 12 + index; }

function press(source, index, velocity = .86) {
    if (held.has(source)) return;
    const note = pitch_for(index);
    held.set(source, {note, index});
    const count = note_counts.get(note) || 0;
    note_counts.set(note, count + 1);
    keys[index].classList.add('is-down');
    if (node) {
        if (!count) send({type: 'note', note, velocity});
        if (context.state !== 'running') with_audio();
    } else {
        with_audio();
    }
}

function release(source) {
    const played = held.get(source);
    if (!played) return;
    held.delete(source);
    const count = note_counts.get(played.note);
    if (count === 1) {
        note_counts.delete(played.note);
        send({type: 'note', note: played.note, velocity: 0});
    } else {
        note_counts.set(played.note, count - 1);
    }
    if (![...held.values()].some(({index}) => index === played.index)) keys[played.index].classList.remove('is-down');
}

function release_all() {
    for (const source of held.keys()) release(source);
}

function update_key_labels() {
    select('#octave-label').textContent = 'C' + keyboard_octave + '–C' + (keyboard_octave + 1);
    select('#octave-down').disabled = keyboard_octave <= 2;
    select('#octave-up').disabled = keyboard_octave >= 6;
    keys.forEach((key, index) => {
        const octave = keyboard_octave + Number(index === 12);
        key.setAttribute('aria-label', 'Play ' + NOTE_NAMES[index] + octave);
        key.setAttribute('aria-keyshortcuts', KEY_LABELS[keyboard_layout][index]);
        key.lastElementChild.textContent = KEY_LABELS[keyboard_layout][index];
    });
}

const voice_buttons = MODES.map(([name, description], index) => {
    const voice = button('');
    const title = document.createElement('strong');
    const meta = document.createElement('span');
    title.textContent = name;
    meta.textContent = description;
    voice.append(title, meta);
    voice.addEventListener('click', () => select_mode(index));
    return voice;
});
select('#voices').append(...voice_buttons);

const step_buttons = Array.from({length: 16}, (_, index) => {
    const step = button(String(index + 1).padStart(2, '0'), 'step');
    step.setAttribute('aria-label', 'Step ' + (index + 1));
    step.addEventListener('click', () => {
        pattern ^= 1 << index;
        update_steps();
        send({type: 'pattern', mask: pattern});
        mark_custom();
    });
    return step;
});
select('#steps').append(...step_buttons);

function range(name, minimum, maximum, increment) {
    const input = document.createElement('input');
    input.type = 'range';
    input.dataset.value = name;
    input.min = String(minimum);
    input.max = String(maximum);
    input.step = String(increment);
    return input;
}

function value_output(name) {
    const output = document.createElement('output');
    output.id = name + '-value';
    return output;
}

select('#macros').append(...MACROS.map(([name, label, description]) => {
    const card = document.createElement('label');
    card.className = 'macro';
    const heading = document.createElement('span');
    heading.className = 'macro-head';
    const title = document.createElement('strong');
    title.textContent = label;
    heading.append(title, value_output(name));
    const input = range(name, 0, 1, .01);
    input.title = description;
    card.append(heading, input);
    return card;
}));

const extra_ranges = [
    ['burn', 'Burn', 0, 1, .02], ['cutoff', 'Cutoff', 60, 18000, 1], ['resonance', 'Resonance', 0, 1, .01],
    ['attack', 'Attack', .001, 1, .001], ['decay', 'Decay', .015, 2, .001],
    ['sustain', 'Sustain', 0, 1, .01], ['release', 'Release', .015, 3, .001],
];
const extra_choices = [
    ['octave', 'Arp octave span', ['1', '2', '3', '4'], 1], ['filter', 'Filter', ['Low-pass', 'High-pass', 'Band-pass', 'Notch', 'Bypass']],
    ['play_mode', 'Play mode', ['Classic', 'Tune', 'Chroma', 'Chords']],
    ['perfect', 'Scale quantize', ['Off', 'On']], ['key', 'Root', NOTE_NAMES.slice(0, 12)],
    ['scale', 'Scale', ['Major', 'Minor', 'Dorian', 'Mixolydian', 'Major pent.', 'Minor pent.', 'Harmonic minor', 'Phrygian', 'Chromatic']],
    ['chord', 'Chord', ['Scale triad', 'Major', 'Minor', 'Dominant 7', 'Sus4', 'Fifth']],
    ['inversion', 'Chord inversion', ['Root', 'First', 'Second', 'Third']],
];
const extra = select('#extra');
for (const [name, label, ...bounds] of extra_ranges) {
    const field = document.createElement('label');
    field.append(label, range(name, ...bounds), value_output(name));
    extra.append(field);
}
for (const [name, label, choices, first = 0] of extra_choices) {
    const field = document.createElement('label');
    const input = document.createElement('select');
    input.dataset.value = name;
    input.append(...choices.map((choice, i) => new Option(choice, String(first + i))));
    field.append(label, input);
    extra.append(field);
}
const length = select('[data-value=steps]');
for (let steps = 3; steps <= 16; steps++) length.add(new Option(String(steps), String(steps)));
preset.add(new Option('Custom', ''));
PRESETS.forEach(([name], index) => preset.add(new Option(name, String(index))));
preset.value = '0';

for (const input of document.querySelectorAll('[data-value]')) {
    const name = input.dataset.value;
    controls.set(name, input);
    input.addEventListener(input.type === 'range' ? 'input' : 'change', () => {
        let value = Number(input.value);
        if (input.type === 'number') {
            value = input.value === '' ? settings[name] : Math.max(Number(input.min), Math.min(Number(input.max), Math.round(value)));
            input.value = String(value);
        }
        update_parameter(name, value);
        update_output(name);
        if (name === 'steps') update_steps();
        mark_custom();
    });
}
for (const control of document.querySelectorAll('[data-switch]')) {
    const name = control.dataset.switch;
    switches.set(name, control);
    control.addEventListener('click', () => {
        update_parameter(name, Number(!settings[name]));
        control.setAttribute('aria-pressed', String(Boolean(settings[name])));
        mark_custom();
    });
}

const keys = NOTE_NAMES.map((name, index) => {
    const black = name.includes('♯');
    const key = button('', black ? 'key black' : 'key');
    const note_name = document.createElement('span');
    note_name.textContent = name;
    key.append(note_name, document.createElement('small'));
    if (black) key.style.setProperty('--boundary', [1, 3, 6, 8, 10].indexOf(index) + (index < 5 ? 1 : 2));
    key.addEventListener('pointerdown', (event) => {
        if (event.button !== 0) return;
        key.setPointerCapture(event.pointerId);
        press('pointer:' + event.pointerId, index);
    });
    const up = (event) => release('pointer:' + event.pointerId);
    for (const event of ['pointerup', 'pointercancel', 'lostpointercapture']) key.addEventListener(event, up);
    key.addEventListener('click', (event) => {
        if (event.detail !== 0) return;
        const source = 'activate:' + index;
        press(source, index);
        setTimeout(() => release(source), 240);
    });
    return key;
});
select('#keyboard').append(...keys);
update_key_labels();

document.addEventListener('keydown', (event) => {
    const index = KEY_CODES.indexOf(event.code);
    if (index < 0 || event.repeat || event.ctrlKey || event.metaKey || event.altKey
        || event.target.closest('input, select, textarea, [contenteditable]')) return;
    event.preventDefault();
    press(event.code, index, event.shiftKey ? 1 : .86);
});
document.addEventListener('keyup', (event) => release(event.code));
window.addEventListener('blur', release_all);
document.addEventListener('visibilitychange', () => { if (document.hidden) release_all(); });

for (const [direction, button_id] of [[-1, 'octave-down'], [1, 'octave-up']]) {
    document.getElementById(button_id).addEventListener('click', () => {
        release_all();
        keyboard_octave += direction;
        update_key_labels();
    });
}
select('#key-layout').addEventListener('change', (event) => {
    release_all();
    keyboard_layout = event.target.value;
    update_key_labels();
});

play.addEventListener('click', () => {
    const playing = !settings.preview;
    set_transport(playing);
    if (playing) with_audio();
});
select('#panic').addEventListener('click', () => {
    set_transport(false);
    release_all();
    send({type: 'panic'});
    meter.value = 0;
});
preset.addEventListener('change', () => {
    if (preset.value === '') return;
    Object.assign(settings, DEFAULTS, PRESETS[Number(preset.value)][1], {preview: settings.preview});
    send({type: 'settings', values: settings});
    pattern = DEFAULT_PATTERN;
    send({type: 'pattern', mask: pattern});
    apply_form_values();
});
select('#slice-map').addEventListener('change', (event) => {
    grid = event.target.value === '1';
    send({type: 'slice-map', grid, id: ++message_id});
});
const file = select('#sample-file');
select('#open-sample').addEventListener('click', () => file.click());
file.addEventListener('change', () => {
    void import_file(file.files[0]);
    file.value = '';
});
select('#demo-sample').addEventListener('click', () => {
    sample_request++;
    open_sample(demo_sample());
});
const drop = select('#drop-zone');
drop.addEventListener('dragover', (event) => {
    if (!event.dataTransfer.types.includes('Files')) return;
    event.preventDefault();
    drop.classList.add('is-dragging');
});
drop.addEventListener('dragleave', () => drop.classList.remove('is-dragging'));
drop.addEventListener('drop', (event) => {
    event.preventDefault();
    drop.classList.remove('is-dragging');
    void import_file(event.dataTransfer.files[0]);
});

apply_form_values();
waveform.load(current_sample.left);
