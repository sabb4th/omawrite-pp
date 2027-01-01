"use strict";

// Only local, application-generated markup reaches this module.
window.paperView = (() => {
    const paper = document.querySelector("#paper");
    const above = document.querySelector("#above");
    const below = document.querySelector("#below");
    let entries = [], revision = -1, start = 0, end = 0, offsets = [0];
    let windowed = false, expanding = false, manual = false, scheduled = false;
    let intercept = 32, slope = 0.075, textUpdates = 0, gesture = 0;
    const limit = () => Math.max(0, document.documentElement.scrollHeight - innerHeight);
    const top = () => above.offsetTop;
    // Encoded image bytes are not lines of text. Do not let an offscreen
    // photo add hundreds of thousands of pixels to the estimated document.
    const height = e => e.height || Math.max(8, intercept + slope * e.textLength);

    function locate(y) {
        let lo = 0, hi = entries.length;
        while (lo + 1 < hi) {
            const k = (lo + hi) >> 1;
            if (offsets[k] <= y) lo = k;
            else hi = k;
        }
        return lo;
    }

    function measure() {
        let n = 0, x = 0, y = 0, xx = 0, xy = 0;
        for (let i = start; i < end; ++i) {
            const e = entries[i];
            e.height = e.node.getBoundingClientRect().height;
            if (e.textLength !== e.html.length || e.textLength > 3000 || e.height > innerHeight) continue;
            ++n;
            x += e.html.length;
            y += e.height;
            xx += e.html.length ** 2;
            xy += e.height * e.html.length;
        }
        if (windowed && n > 6) {
            // Fit line height against text length. Dampen changes as new
            // samples enter the window so the scroll thumb stays stable.
            const denominator = n * xx - x * x;
            if (denominator > 0)
                slope = slope * 0.8 + 0.2 * Math.min(2, Math.max(0, (n * xy - x * y) / denominator));
            intercept = intercept * 0.8 + 0.2 * Math.max(8, (y - slope * x) / n);
        }
        offsets = [0];
        for (const e of entries)
            offsets.push(offsets[offsets.length - 1] + height(e));
        above.style.height = offsets[start] + "px";
        below.style.height = Math.max(0, offsets[entries.length] - offsets[end]) + "px";
    }

    function reuse(a, b) {
        if (a.nodeType !== b.nodeType || a.nodeName !== b.nodeName) return false;
        if (a.nodeType === Node.TEXT_NODE) {
            if (a.data !== b.data) { a.data = b.data; ++textUpdates; }
            return true;
        }
        if (a.childNodes.length !== b.childNodes.length || a.attributes.length !== b.attributes.length)
            return false;
        for (const attr of b.attributes)
            if (a.getAttribute(attr.name) !== attr.value) return false;
        for (let i = 0; i < a.childNodes.length; ++i)
            if (!reuse(a.childNodes[i], b.childNodes[i])) return false;
        return true;
    }

    function nodeFor(entry) {
        if (!entry.dirty && entry.node) return entry.node;
        const node = document.createElement("section");
        node.dir = "auto";
        node.innerHTML = entry.html;
        for (const math of node.querySelectorAll(".math")) {
            if (window.katex && math.textContent.length <= 8192)
                katex.render(math.textContent, math, {displayMode: math.classList.contains("display"),
                    throwOnError: false, trust: false, maxExpand: 500, maxSize: 30});
        }
        if (!entry.node || !reuse(entry.node, node)) {
            if (entry.node) entry.node.remove();
            entry.node = node;
        }
        entry.dirty = false;
        return entry.node;
    }

    function draw(index) {
        const a = windowed ? Math.max(0, index - 48) : 0;
        const b = windowed ? Math.min(entries.length, index + Math.max(90, Math.ceil(innerHeight / 8) + 12)) : entries.length;
        // Evict detached DOM while retaining measurements and HTML.
        for (let i = start; i < Math.min(end, entries.length); ++i) {
            if ((i < a || i >= b) && entries[i].node) {
                entries[i].node.remove();
                entries[i].node = null;
            }
        }
        start = a;
        end = b;
        let next = paper.firstChild;
        for (let i = a; i < b; ++i) {
            const node = nodeFor(entries[i]);
            if (next && !next.isConnected) next = paper.children[i - a] || null;
            if (node !== next) paper.insertBefore(node, next);
            next = node.nextSibling;
        }
        while (next) {
            const old = next;
            next = next.nextSibling;
            old.remove();
        }
        measure();
    }

    function anchor() {
        const i = locate(scrollY - top());
        return {entry: entries[i], index: i, distance: scrollY - (offsets[i] || 0)};
    }

    function restore(saved) {
        const i = entries[saved.index] === saved.entry ? saved.index : entries.indexOf(saved.entry);
        if (i >= 0 && offsets[i] !== undefined)
            scrollTo(0, offsets[i] + saved.distance);
    }

    function layout() {
        scheduled = false;
        const saved = anchor();
        if (windowed && (saved.index < start + 14 || saved.index > end - 28))
            draw(saved.index);
        else
            measure();
        restore(saved);
    }
    function queueLayout() {
        if (!scheduled) {
            scheduled = true;
            requestAnimationFrame(layout);
        }
    }

    function apply(change) {
        if (change.base !== -1 && change.base !== revision) return -1;
        const at = change.start;
        const count = change.base === -1 ? entries.length : change.removed;
        revision = change.revision;
        if (change.base !== -1 && !count && !change.html.length) return revision;
        const saved = anchor();
        const removed = entries.slice(at, at + count);
        const oldHeight = removed[0]?.height;
        const inserted = change.html.map((html, i) => {
            const e = removed[i] || {};
            e.html = html;
            e.textLength = html.includes('src="data:image/')
                ? html.replace(/src="data:image\/[^"]*"/g, "").length : html.length;
            e.dirty = true;
            e.height = 0;
            return e;
        });
        // A single mounted section can change without moving either spacer.
        // Keep the measured neighbours and the scroll anchor intact.
        if (change.base !== -1 && !scheduled && count === 1 && inserted.length === 1 &&
                at >= start && at < end && oldHeight && inserted[0].node?.isConnected) {
            const entry = inserted[0];
            const next = entry.node.nextSibling;
            const node = nodeFor(entry);
            if (!node.isConnected) paper.insertBefore(node, next);
            entry.height = node.getBoundingClientRect().height;
            const delta = height(entry) - oldHeight;
            if (delta) {
                for (let j = at + 1; j < offsets.length; ++j) offsets[j] += delta;
                restore(saved);
            }
            return revision;
        }
        for (let i = inserted.length; i < removed.length; ++i)
            removed[i].node?.remove();
        // Concatenation also handles very large pastes without an argument limit.
        entries = entries.slice(0, at).concat(inserted, entries.slice(at + count));
        const counter = getComputedStyle(paper).counterReset;
        if (entries.length <= 2000 || counter !== "none" || expanding) windowed = false;
        else if (entries.length > 4000) windowed = true;
        const i = entries.indexOf(saved.entry);
        if (windowed) {
            for (const e of entries)
                if (e.node && !e.node.isConnected) e.node = null;
        }
        draw(Math.max(0, i < 0 ? Math.min(saved.index, entries.length - 1) : i));
        restore(saved);
        return revision;
    }

    function style(config) {
        const saved = anchor();
        const el = document.documentElement;
        document.body.dataset.face = config.face;
        el.style.setProperty("--size", config.size + "px");
        el.style.setProperty("--ink", config.ink);
        el.style.setProperty("--accent", config.accent);
        el.style.setProperty("--paper", config.paper);
        entries.forEach(e => e.height = 0);
        measure();
        restore(saved);
    }

    function sample(index, expected) {
        if (expected !== revision || !entries.length || (index < 0 && !manual)) return null;
        const i = index < 0 ? locate(scrollY - top()) : Math.min(index, entries.length - 1);
        const points = [];
        const first = top();
        for (let k = Math.max(0, i - 3); k < Math.min(entries.length, i + 5); ++k)
            points.push([k, k === 0 ? 0 : first + offsets[k]]);
        return {points, max: limit(), y: scrollY, height: innerHeight, gesture};
    }

    function seek(y, expected, sampledGesture) {
        // The WebChannel round trip can span a change of scroll direction.
        if (expected !== revision || sampledGesture !== gesture) return;
        manual = false;
        const i = locate(y - top());
        const dy = y - offsets[i];
        if (windowed && (i < start + 12 || i > end - 24)) {
            const bottom = y > 0 && y >= limit() - 1;
            draw(i);
            y = bottom ? limit() : offsets[i] + dy;
        }
        scrollTo(0, Math.max(0, y));
    }

    function showAll() {
        if (!windowed) return;
        const saved = anchor();
        windowed = false;
        expanding = true;
        draw(0);
        restore(saved);
    }
    for (const event of ["wheel", "pointerdown", "keydown", "touchstart"])
        addEventListener(event, () => {
            ++gesture;
            manual = true;
        }, {passive:true});
    addEventListener("scroll", () => {
        if (!windowed || !manual) return;
        const i = locate(scrollY - top());
        if ((i < start + 14 && start > 0) || (i > end - 28 && end < entries.length)) queueLayout();
    });
    addEventListener("resize", () => {
        for (const e of entries) e.height = 0;
        queueLayout();
    });
    document.addEventListener("load", e => { if (e.target.tagName === "IMG") queueLayout(); }, true);
    document.fonts.addEventListener("loadingdone", queueLayout);
    document.addEventListener("keydown", e => {
        if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "a") showAll();
    });
    document.addEventListener("selectionchange", () => {
        const selection = getSelection();
        if (selection.isCollapsed) { expanding = false; return; }
        if (windowed && (selection.containsNode(paper.firstChild, true) ||
                         selection.containsNode(paper.lastChild, true))) showAll();
    });
    document.addEventListener("click", e => { if (e.target.closest("a")) e.preventDefault(); });
    return {apply, style, sample, seek, info: () => ({revision, count: entries.length,
        windowed, displayed: paper.childElementCount, textUpdates, start, end})};
})();

let bridge;
new QWebChannel(qt.webChannelTransport, channel => {
    bridge = channel.objects.preview;
    bridge.ready();
});

function applyPage(change) {
    const start = performance.now();
    const result = paperView.apply(change);
    bridge.applied(result, performance.now() - start);
}

function sendMeasurement(serial, index, revision) {
    const data = paperView.sample(index, revision);
    if (data) bridge.measured(serial, index < 0, JSON.stringify(data));
}
