.pragma library

// The small motion each rail icon plays when its page is selected, as in
// Halo Desktop's rail: a small anticipation, an overshoot, a settle, 340 to
// 420 ms, ending where it began so letting go shows no jump.
//
// A motion is a table of tracks, one per property of the icon. A track is
// its value at rest followed by beats `[ms, value]`, each reached on the
// same ease-out curve. Translations are in the 24-unit icon grid and scale
// with the drawn icon.

const motions = {
    home: {
        translateY: [0, [110, -5], [220, 0], [300, 0.6], [380, 0]],
        scaleX: [1, [110, 0.94], [220, 1], [270, 1.1], [380, 1]],
        scaleY: [1, [110, 1.08], [220, 1], [270, 0.88], [380, 1]]
    },
    search: {
        rotation: [0, [120, -18], [240, 8], [360, 0]],
        scaleX: [1, [120, 1.08], [360, 1]],
        scaleY: [1, [120, 1.08], [360, 1]]
    },
    library: {
        scaleX: [1, [100, 0.8], [220, 1.12], [340, 1]],
        scaleY: [1, [100, 1.1], [220, 0.94], [340, 1]]
    },
    history: {
        rotation: [0, [160, -40], [290, 6], [400, 0]]
    },
    downloads: {
        translateY: [0, [90, -4], [200, 3], [300, -1], [380, 0]]
    },
    addons: {
        // The piece tilts as if lifted, then clicks into place.
        rotation: [0, [110, -14], [230, 6], [340, 0]],
        scaleX: [1, [110, 1.08], [230, 0.96], [340, 1]],
        scaleY: [1, [110, 1.08], [230, 0.96], [340, 1]]
    },
    settings: {
        // One whole turn, overshooting a little: the gear rests where it began.
        rotation: [0, [300, 372], [420, 360]]
    }
};

/// How long `name`'s motion runs, in ms; 0 when it has none.
function duration(name) {
    const motion = motions[name];
    if (!motion)
        return 0;
    let end = 0;
    for (const key in motion) {
        const track = motion[key];
        end = Math.max(end, track[track.length - 1][0]);
    }
    return end;
}

/// The value of `property` in `name`'s motion at `ms`; `rest` when the
/// motion does not move that property.
function value(name, property, ms, rest) {
    const motion = motions[name];
    const track = motion ? motion[property] : undefined;
    if (!track)
        return rest;
    let fromTime = 0;
    let fromValue = track[0];
    for (let i = 1; i < track.length; ++i) {
        const [time, target] = track[i];
        if (ms < time) {
            const progress = (ms - fromTime) / (time - fromTime);
            return fromValue + (target - fromValue) * easeOut(Math.max(0, progress));
        }
        fromTime = time;
        fromValue = target;
    }
    return fromValue;
}

// The beats' curve: a cubic Bezier through (0.25, 0.8) and (0.4, 1), the
// key spline Halo Desktop uses. Solves x for the curve parameter, then
// returns y there.
function easeOut(x) {
    if (x <= 0)
        return 0;
    if (x >= 1)
        return 1;
    const x1 = 0.25, y1 = 0.8, x2 = 0.4, y2 = 1;
    const curve = (s, a, b) => 3 * a * s * (1 - s) * (1 - s) + 3 * b * s * s * (1 - s) + s * s * s;
    const slope = (s, a, b) => 3 * a * (1 - s) * (1 - s) + 6 * (b - a) * s * (1 - s) + 3 * (1 - b) * s * s;
    let s = x;
    for (let i = 0; i < 8; ++i) {
        const error = curve(s, x1, x2) - x;
        if (Math.abs(error) < 1e-5)
            return curve(s, y1, y2);
        const d = slope(s, x1, x2);
        if (Math.abs(d) < 1e-6)
            break;
        s -= error / d;
    }
    // Newton stalled: bisect, which always converges on [0, 1].
    let low = 0;
    let high = 1;
    s = x;
    for (let i = 0; i < 30; ++i) {
        const at = curve(s, x1, x2);
        if (Math.abs(at - x) < 1e-5)
            break;
        if (at < x)
            low = s;
        else
            high = s;
        s = (low + high) / 2;
    }
    return curve(s, y1, y2);
}
