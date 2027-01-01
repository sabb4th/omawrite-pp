// Minimal layout surface for page.js. Heights and animation frames are
// controlled by the test, without creating a WebEngine process.
var window = this, innerHeight = 500, scrollY = 0, frame;
var events = {};
var Node = {TEXT_NODE: 3}, reads = 0;
function addEventListener(name, fn) { events[name] = fn; }
function requestAnimationFrame(fn) { frame = fn; }
function getComputedStyle() { return {counterReset: "none"}; }
function scrollTo(x, y) { scrollY = Math.max(0, Math.min(y, document.documentElement.scrollHeight - innerHeight)); }
var above = {offsetTop: 32, style: {}}, below = {style: {}};
var paper = {
    children: [],
    get firstChild() { return this.children[0]; },
    get childElementCount() { return this.children.length; },
    insertBefore(node, next) {
        node.remove();
        this.children.splice(next ? this.children.indexOf(next) : this.children.length, 0, node);
    }
};
function section() {
    return {
        height: 50,
        nodeType: 1, nodeName: "SECTION", attributes: [],
        childNodes: [{nodeType: 3, nodeName: "#text", data: ""}],
        set innerHTML(s) { this.childNodes[0].data = s; },
        getBoundingClientRect() { ++reads; return {height: this.height}; },
        querySelectorAll() { return []; },
        get isConnected() { return paper.children.includes(this); },
        get nextSibling() { return paper.children[paper.children.indexOf(this) + 1]; },
        remove() {
            const i = paper.children.indexOf(this);
            if (i >= 0) paper.children.splice(i, 1);
        }
    };
}
var document = {
    querySelector(name) { return {"#paper": paper, "#above": above, "#below": below}[name]; },
    createElement: section,
    addEventListener,
    fonts: {addEventListener},
    documentElement: {
        get scrollHeight() {
            return 32 + parseFloat(above.style.height) + parseFloat(below.style.height)
                + paper.children.reduce((sum, n) => sum + n.height, 0);
        }
    }
};
var qt = {};
var ack, tick = 0, performance = {now() { return ++tick; }};
function QWebChannel(transport, ready) {
    ready({objects: {preview: {
        ready() {},
        applied(revision, elapsed) { ack = {revision, elapsed}; }
    }}});
}
