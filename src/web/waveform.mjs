export function create_waveform(canvas) {
    const context = canvas.getContext('2d');
    const bins = 1024;
    const lows = new Float32Array(bins);
    const highs = new Float32Array(bins);
    let sample_length = 1;
    let points = [];
    let active = -1;

    function draw() {
        const {width, height} = canvas.getBoundingClientRect();
        if (!width || !height) return;
        const ratio = Math.min(devicePixelRatio || 1, 2);
        canvas.width = Math.round(width * ratio);
        canvas.height = Math.round(height * ratio);
        context.scale(ratio, ratio);
        const middle = height / 2;

        if (active >= 0 && active + 1 < points.length) {
            const start = points[active] / sample_length * width;
            const end = points[active + 1] / sample_length * width;
            context.fillStyle = '#d7ec3421';
            context.fillRect(start, 0, end - start, height);
        }
        context.beginPath();
        context.strokeStyle = '#46543b';
        context.moveTo(0, middle + .5);
        context.lineTo(width, middle + .5);
        context.stroke();

        context.beginPath();
        context.strokeStyle = '#c9dc7b';
        for (let x = 0; x < width; x++) {
            const index = Math.min(bins - 1, Math.floor(x * bins / width));
            context.moveTo(x + .5, middle - highs[index] * middle * .92);
            context.lineTo(x + .5, middle - lows[index] * middle * .92);
        }
        context.stroke();

        context.beginPath();
        context.strokeStyle = '#a1ac647a';
        for (const point of points.slice(1, -1)) {
            const x = Math.floor(point * width / sample_length) + .5;
            context.moveTo(x, 0);
            context.lineTo(x, height);
        }
        context.stroke();
    }

    new ResizeObserver(draw).observe(canvas);

    return {
        load(data) {
            sample_length = data.length;
            lows.fill(0);
            highs.fill(0);
            for (let index = 0; index < data.length; index++) {
                const bin = Math.floor(index * bins / sample_length);
                lows[bin] = Math.min(lows[bin], data[index]);
                highs[bin] = Math.max(highs[bin], data[index]);
            }
            points = [];
            active = -1;
            draw();
        },
        set_points(next) {
            points = next;
            active = -1;
            draw();
        },
        highlight(next) {
            if (next === active) return;
            active = next;
            draw();
        },
    };
}
