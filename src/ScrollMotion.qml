import QtQuick

// A single continuous trajectory, including when several wheel events arrive
// between two frames. Only the painted offset is rounded to device pixels.
FrameAnimation {
    id: motion
    required property Flickable viewport
    required property real pixelRatio
    property real position: 0
    property real target: 0
    property real velocity: 0
    property bool paging: false
    readonly property real limit: Math.max(0, viewport.contentHeight - viewport.height)

    function bound(y) {
        return Math.max(0, Math.min(limit, y));
    }

    function paint(y) {
        viewport.contentY = bound(Math.round(y * pixelRatio) / pixelRatio);
    }

    function jump(y) {
        stop();
        paint(y);
    }

    function wheel(distance) {
        if (!distance)
            return;
        // A reversal cancels outstanding travel in the old direction.
        const accumulate = running && !paging && (target - position) * distance > 0;
        move((accumulate ? target : viewport.contentY) + distance, false);
    }

    function move(y, page) {
        if (!running) {
            position = viewport.contentY;
            velocity = 0;
        }
        target = bound(y);
        if (paging !== page || velocity * (target - position) <= 0)
            velocity = 0;
        paging = page;
        if (Math.abs(target - position) < 0.5 / pixelRatio)
            jump(target);
        else if (!running)
            start();
    }

    onTriggered: {
        // Exact solution for a critically damped spring over this frame.
        // Keep velocity across retargets, without bouncing past a new limit.
        const dt = Math.min(0.05, frameTime);
        const rate = paging ? 29 : 38;
        const decay = Math.exp(-rate * dt);
        target = bound(target);
        const error = position - target;
        const slope = velocity + rate * error;
        const next = (error + slope * dt) * decay;
        if (error * next <= 0 || Math.abs(next) < 0.5 / pixelRatio) {
            jump(target);
            return;
        }
        velocity = (velocity - rate * slope * dt) * decay;
        position = target + next;
        paint(position);
    }
}
