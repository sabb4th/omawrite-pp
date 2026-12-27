import QtQuick

// The four rectangles follow the first and last visual lines of the range.
// They leave the actual document, selection, IME and search formats alone.
Item {
    id: mask
    required property TextEdit source
    required property Flickable viewport
    required property int mode
    required property color paper
    property rect start
    property rect finish
    property bool backwards: false
    readonly property real offset: source.y - viewport.contentY
    clip: true
    opacity: mode && source.selectionStart === source.selectionEnd ? 0.66 : 0
    Behavior on opacity { NumberAnimation { duration: 120 } }
    onModeChanged: Qt.callLater(refresh)

    function refresh() {
        if (!mode || !source)
            return;
        const range = backend.focusRange(source.cursorPosition, mode === 1);
        start = source.positionToRectangle(range.x);
        finish = source.positionToRectangle(range.y);
        backwards = source.isRightToLeft(range.x, range.y);
    }

    Rectangle {
        width: mask.width
        height: Math.max(0, mask.offset + mask.start.y)
        color: mask.paper
    }
    Rectangle {
        y: mask.offset + mask.finish.y + mask.finish.height
        width: mask.width
        height: Math.max(0, mask.height - y)
        color: mask.paper
    }
    Rectangle {
        readonly property real edge: mask.source.x + mask.start.x
        x: mask.backwards ? edge : 0
        y: mask.offset + mask.start.y
        width: Math.max(0, mask.backwards ? mask.width - edge : edge)
        height: mask.start.height
        color: mask.paper
    }
    Rectangle {
        readonly property real edge: mask.source.x + mask.finish.x + mask.finish.width
        x: mask.backwards ? 0 : edge
        y: mask.offset + mask.finish.y
        width: Math.max(0, mask.backwards ? edge : mask.width - edge)
        height: mask.finish.height
        color: mask.paper
    }
}
