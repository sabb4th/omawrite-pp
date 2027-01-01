import QtQuick
import QtQuick.Layouts

Item {
    id: bar
    required property var host
    signal formatRequested()
    signal commandsRequested()
    signal exportRequested()
    function showModes() { modes.open(); }
    objectName: "statusBar"
    anchors.bottom: parent.bottom
    width: parent.width
    height: bar.host.footerHeight
    opacity: bar.host.barsVisible ? 1 : 0
    enabled: opacity > 0.5
    transform: Translate { y: 7 * (1 - bar.opacity) }
    Behavior on opacity {
        enabled: bar.host.interfaceAnimations
        NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
    }
    Rectangle {
        width: parent.width
        height: 1
        color: Qt.alpha(bar.host.textColor, 0.1)
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 4
        WritingButton {
            id: modesButton
            objectName: "modesButton"
            text: qsTr("Modes")
            selected: modes.visible || bar.host.focusMode !== 0 || bar.host.typewriter
            hint: qsTr("Writing modes") + "  Ctrl+Shift+L"
            onClicked: modes.visible ? modes.close() : modes.open()
            WritingModes {
                id: modes
                objectName: "writingModes"
                host: bar.host
                x: Qt.application.layoutDirection === Qt.RightToLeft ? parent.width - width : 0
                y: -height - 8
                onClosed: bar.host.returnToEditor()
            }
        }
        WritingButton {
            visible: bar.host.previewMode !== 2
            text: qsTr("Format")
            hint: qsTr("Format") + "  Ctrl+Shift+M"
            onClicked: bar.formatRequested()
        }
        WritingButton {
            text: "⌘"
            Accessible.name: qsTr("Command palette")
            hint: qsTr("Command palette") + "  Ctrl+Shift+P"
            onClicked: bar.commandsRequested()
        }
        WritingButton {
            text: qsTr("Export")
            hint: qsTr("Export") + "  Ctrl+Alt+E"
            onClicked: bar.exportRequested()
        }
        Text {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            horizontalAlignment: Text.AlignHCenter
            color: bar.host.mutedColor
            text: backend.review.authors && backend.review.authorshipStats ? backend.review.authorshipStats : backend.status
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.family: "IBM Plex Mono"
            font.pixelSize: Math.max(11, bar.host.scaledSize(11))
        }
        WritingButton {
            objectName: "statistics"
            property int index: 0
            readonly property var entries: [
                qsTr("%n Words", "", backend.wordCount),
                qsTr("%n characters", "", backend.characterCount),
                qsTr("%n min read", "", Math.ceil(backend.wordCount / 220))
            ]
            text: entries[index]
            hint: entries.join(" · ")
            onClicked: index = (index + 1) % entries.length
        }
    }
}
