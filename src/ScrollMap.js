// Keep source and rendered coordinates strictly increasing, including when
// several included sections belong to the same line of the parent note.
function anchors(points) {
    const paths = [];
    let best = [];
    for (let i = 0; i < points.length; ++i) {
        const p = points[i];
        let prefix = [];
        for (let j = 0; j < i; ++j) {
            if (points[j][0] < p[0] && points[j][1] < p[1] && paths[j].length > prefix.length)
                prefix = paths[j];
        }
        paths.push(prefix.concat([p]));
        if (paths[i].length > best.length)
            best = paths[i];
    }
    return best;
}

function slope(a, b) {
    return (b[1] - a[1]) / (b[0] - a[0]);
}

function tangent(points, i) {
    if (i === 0)
        return slope(points[0], points[1]);
    if (i + 1 === points.length)
        return slope(points[i - 1], points[i]);
    const left = points[i - 1], center = points[i], right = points[i + 1];
    const h = center[0] - left[0], k = right[0] - center[0];
    const w = h + 2 * k, v = 2 * h + k;
    return (w + v) / (w / slope(left, center) + v / slope(center, right));
}

function interpolate(points, x) {
    let i = 0;
    while (i + 2 < points.length && points[i + 1][0] < x)
        ++i;
    const a = points[i], b = points[i + 1];
    const width = b[0] - a[0];
    const t = Math.max(0, Math.min(1, (x - a[0]) / width));
    const u = 1 - t;
    return a[1] * (1 + 2 * t) * u * u + b[1] * (1 + 2 * u) * t * t
        + width * t * u * (u * tangent(points, i) - t * tangent(points, i + 1));
}

function position(matches, y, maxSource, maxTarget, height) {
    if (maxSource <= 0 || maxTarget <= 0 || y <= 0)
        return 0;
    if (maxSource - y < 1)
        return maxTarget;
    const middle = anchors(matches.filter(p => p[0] > 0 && p[1] > 0
        && p[0] < maxSource && p[1] < maxTarget));
    const curve = [[0, 0]].concat(middle, [[maxSource, maxTarget]]);
    const value = interpolate(curve, y);
    const end = Math.max(0, 1 - (maxSource - y) / Math.max(1, height / 2));
    return value + end * end * (maxTarget - value);
}
