import QtQuick

Rectangle {
    id: pill
    objectName: "titlePill"
    required property string caption
    required property color ink
    required property int pixelSize

    implicitWidth: label.implicitWidth + 28
    implicitHeight: label.implicitHeight + 10
    color: Qt.alpha(ink, 0.054)
    radius: height / 2

    Text {
        id: label
        anchors.centerIn: parent
        width: Math.max(0, parent.width - 24)
        horizontalAlignment: Text.AlignHCenter
        text: pill.caption
        textFormat: Text.PlainText
        font.pixelSize: pill.pixelSize
        font.weight: Font.Medium
        font.family: "IBM Plex Mono"
        elide: Text.ElideMiddle
        color: pill.ink
    }
}
