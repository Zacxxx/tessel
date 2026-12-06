export const MAX_SAMPLE_FRAMES = 1536000;
export const PARAMS = Object.freeze(Object.fromEntries([
    'mode', 'tempo', 'division', 'steps', 'swing', 'gate', 'order', 'octave', 'arp', 'latch', 'preview',
    'level', 'body', 'mind', 'soul', 'karma', 'color', 'glitch', 'ether', 'blur', 'burn', 'cutoff', 'resonance',
    'attack', 'decay', 'sustain', 'release', 'play_mode', 'key', 'scale', 'perfect', 'chord', 'inversion', 'filter',
].map((name, index) => [name, index])));

export const MODES = [
    ['Dune', 'Analog'], ['Wire', 'FM'], ['Reed', 'Pluck'], ['Cut', 'Sampler'],
    ['Halo', 'Additive'], ['Prism', 'Ring mod'], ['Mist', 'Breath'],
];

export const MACROS = [
    ['body', 'Body', 'Sub-octave and density'], ['mind', 'Mind', 'Sequence variation'],
    ['soul', 'Soul', 'Stereo width and vibrato'], ['karma', 'Karma', 'Accents and misses'],
    ['color', 'Color', 'Filter and saturation'], ['glitch', 'Glitch', 'Bit reduction and retriggers'],
    ['ether', 'Ether', 'Tempo-synced feedback delay'], ['blur', 'Blur', 'Soft focus and short echoes'],
];

export const DEFAULTS = Object.freeze({
    mode: 0, tempo: 120, division: .25, steps: 16, swing: .08, gate: .68, order: 0, octave: 2,
    arp: 1, latch: 0, preview: 0, level: .64, body: .42, mind: .18, soul: .36, karma: .14,
    color: .28, glitch: .12, ether: .21, blur: .13, burn: 0, cutoff: 7500, resonance: .15,
    attack: .008, decay: .27, sustain: .58, release: .32, play_mode: 0, key: 0, scale: 0,
    perfect: 0, chord: 0, inversion: 0, filter: 0,
});

export const DEFAULT_PATTERN = 0xffff ^ (1 << 5) ^ (1 << 11) ^ (1 << 14);

export const PRESETS = [
    ['Init', {}],
    ['Low Orbit', {body: .74, color: .37, cutoff: 2400, soul: .42, attack: .024, ether: .38, glitch: .1, order: 2}],
    ['Glass Relay', {mode: 1, mind: .41, color: .63, glitch: .3, sustain: .26, ether: .4, octave: 3, division: 1 / 6}],
    ['Folded Keys', {mode: 2, arp: 0, body: .6, soul: .54, blur: .31, ether: .37, attack: .002, release: .66}],
    ['Broken Loop', {mode: 3, glitch: .65, karma: .38, ether: .27, swing: .24, gate: .83, octave: 1}],
    ['Afterglow', {mode: 4, play_mode: 3, perfect: 1, scale: 2, inversion: 1, attack: .036, ether: .38, body: .22, steps: 12}],
    ['Ember Circuit', {mode: 5, play_mode: 2, order: 5, steps: 7, division: .2, glitch: 1, burn: .48, filter: 2, cutoff: 2050, resonance: .22}],
    ['Night Bloom', {mode: 6, perfect: 1, key: 9, scale: 6, arp: 0, cutoff: 3100, soul: .73, ether: .48, blur: .32, attack: .052}],
];

export function demo_sample() {
    const rate = 32000;
    const left = new Float32Array(rate * 2);
    const right = new Float32Array(left.length);
    let seed = 9375;
    for (let i = 0; i < left.length; i++) {
        const beat = Math.floor(i / 8000);
        const t = (i % 8000) / rate;
        seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
        const noise = (seed >>> 8) / 8388608 - 1;
        const kick = beat % 3 === 0;
        const frequency = kick ? 56 : beat % 2 === 0 ? 134 : 490;
        const drop = (1 - Math.exp(-t * 58)) * (kick ? 2.7 : .73);
        const hit = Math.sin(2 * Math.PI * (frequency * t + drop)) * Math.exp(-t * (kick ? 18 : 36));
        const texture = noise * Math.exp(-t * 67);
        left[i] = .69 * hit + .22 * texture;
        right[i] = .66 * hit - .17 * texture;
    }
    return {name: 'Pocket Relay', rate, left, right};
}

export const NOTE_NAMES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B', 'C'];
export const KEY_CODES = ['KeyA', 'KeyW', 'KeyS', 'KeyE', 'KeyD', 'KeyF', 'KeyT', 'KeyG', 'KeyY', 'KeyH', 'KeyU', 'KeyJ', 'KeyK'];
export const KEY_LABELS = {
    qwerty: ['A', 'W', 'S', 'E', 'D', 'F', 'T', 'G', 'Y', 'H', 'U', 'J', 'K'],
    azerty: ['Q', 'Z', 'S', 'E', 'D', 'F', 'T', 'G', 'Y', 'H', 'U', 'J', 'K'],
};
