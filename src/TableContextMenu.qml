import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: panel
    focus: true
    padding: 6
    width: Math.min(parent.width - 20, Math.round(285 * Math.min(backend.textScale, 1.4)))
    height: Math.min(parent.height - 24, choices.contentHeight + 12)
    property bool table: false
    signal action(string name, string value)
    readonly property var markdown: [
        [qsTr("Insert table"), "table", "insert"],
        [qsTr("Bold"), "wrap", "**"], [qsTr("Italic"), "wrap", "*"],
        [qsTr("Strikethrough"), "wrap", "~~"], [qsTr("Highlight"), "wrap", "=="],
        [qsTr("Inline code"), "wrap", "`"], [qsTr("Math"), "wrap", "$"],
        [qsTr("Wikilink"), "wrap", "[["], [qsTr("Quote"), "quote", ""],
        ...[1,2,3,4,5,6].map(n => [qsTr("Heading") + " " + n, "heading", String(n)]),
        ...["NOTE","TIP","IMPORTANT","WARNING","CAUTION"].map(t => [qsTr("Alert") + " · " + t, "alert", t])
    ]
    readonly property var tableActions: [
        [qsTr("Row above"), "above"], [qsTr("Row below"), "below"],
        [qsTr("Column before"), "before"], [qsTr("Column after"), "after"],
        [qsTr("Move row up"), "up"], [qsTr("Move row down"), "down"],
        [qsTr("Move column left"), "moveLeft"], [qsTr("Move column right"), "moveRight"],
        [qsTr("Align left"), "left"], [qsTr("Center"), "center"], [qsTr("Align right"), "right"],
        [qsTr("Clear alignment"), "none"], [qsTr("Sort ascending"), "ascending"],
        [qsTr("Sort descending"), "descending"], [qsTr("Transpose"), "transpose"],
        [qsTr("Compact"), "compact"], [qsTr("Pad columns"), "padded"],
        [qsTr("Join with next cell"), "merge"], [qsTr("Split cell"), "split"],
        [qsTr("Delete row"), "deleteRow"], [qsTr("Delete column"), "deleteColumn"]
    ]
    function showAt(point, inTable) {
        table = inTable;
        choices.currentIndex = 0;
        choices.positionViewAtBeginning();
        x = Math.max(10, Math.min(parent.width - width - 10, point.x));
        y = Math.max(10, Math.min(parent.height - height - 10, point.y));
        open();
    }
    function choose(index) {
        const entry = choices.model[index];
        if (!entry) return;
        close();
        action(entry[1], entry[2]);
    }
    background: Rectangle {
        radius: 7
        color: backend.themePanelBackground
        border.color: Qt.alpha(backend.themeForeground, 0.15)
    }
    onOpened: choices.forceActiveFocus()
    contentItem: ListView {
        id: choices
        clip: true
        model: panel.table ? panel.tableActions.map(t => [t[0], "table", t[1]]).concat(panel.markdown)
                           : panel.markdown
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationWraps: true
        Keys.onReturnPressed: panel.choose(currentIndex)
        Keys.onEnterPressed: panel.choose(currentIndex)
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            required property int index
            required property var modelData
            width: ListView.view.width
            height: Math.max(32, label.implicitHeight + 12)
            onClicked: panel.choose(index)
            onHoveredChanged: if (hovered) choices.currentIndex = index
            background: Rectangle {
                radius: 4
                color: index === choices.currentIndex ? Qt.alpha(backend.themeAccent, 0.16) : "transparent"
            }
            contentItem: Label {
                id: label
                text: modelData[0]
                color: backend.themeForeground
                font.pixelSize: Math.round(14 * Math.min(1.4, backend.textScale))
                elide: Text.ElideRight
            }
        }
    }
}
