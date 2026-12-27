import QtQuick
import QtQuick.Controls

AbstractButton {
    id: button

    property bool selected: false
    property string hint: ""
    readonly property color ink: backend.themeForeground

    implicitWidth: Math.ceil(caption.implicitWidth) + 20
    implicitHeight: Math.max(30, caption.implicitHeight + 10)
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    ToolTip.visible: hovered && hint.length > 0
    ToolTip.delay: 550
    ToolTip.text: hint
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    background: Rectangle {
        color: Qt.rgba(button.ink.r, button.ink.g, button.ink.b,
                       button.down ? 0.15 : button.selected ? 0.10 : button.hovered ? 0.06 : 0)
        radius: 4
        border.width: button.visualFocus ? 1 : 0
        border.color: backend.themeAccent
    }
    contentItem: Text {
        id: caption
        text: button.text
        textFormat: Text.PlainText
        color: button.selected ? backend.themeAccent : button.ink
        opacity: button.enabled ? button.hovered || button.selected ? 1 : 0.78 : 0.4
        font.family: "IBM Plex Mono"
        font.pixelSize: Math.max(11, Math.round(12 * Math.min(backend.textScale, 1.5)))
        font.weight: button.selected ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
