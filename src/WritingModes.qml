import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: panel
    required property var host
    focus: true
    padding: 6
    width: Math.min(host.width - 24, Math.max(276, host.scaledSize(276)))
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
    background: Rectangle {
        radius: 8
        color: panel.host.pageColor
        border.color: Qt.alpha(panel.host.textColor, 0.2)
    }
    component ModeSwitch: Switch {
        id: control
        Layout.fillWidth: true
        implicitHeight: Math.max(40, caption.implicitHeight + 18)
        leftPadding: 52
        indicator: Rectangle {
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 34
            height: 20
            radius: 10
            color: control.checked ? backend.themeAccent : Qt.alpha(panel.host.textColor, 0.17)
            Behavior on color {
                enabled: panel.host.interfaceAnimations
                ColorAnimation { duration: 130 }
            }
            border.color: control.visualFocus ? panel.host.textColor : "transparent"
            Rectangle {
                x: control.checked ? 16 : 2
                y: 2
                width: 16
                height: 16
                radius: 8
                color: control.checked ? backend.themeAccentForeground : panel.host.pageColor
                Behavior on x {
                    enabled: panel.host.interfaceAnimations
                    NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                }
            }
        }
        contentItem: Label {
            id: caption
            text: control.text
            font.pixelSize: Math.min(20, Math.max(13, panel.host.scaledSize(14)))
            color: panel.host.textColor
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
        background: Rectangle {
            color: control.hovered ? Qt.alpha(panel.host.textColor, 0.05) : "transparent"
            radius: 4
        }
    }
    component Divider: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Qt.alpha(panel.host.textColor, 0.14)
    }
    contentItem: ColumnLayout {
        spacing: 4
        ModeSwitch {
            objectName: "focusButton"
            text: qsTr("Focus")
            checked: panel.host.focusMode !== 0
            onToggled: panel.host.focusMode = checked ? 1 : 0
        }
        RowLayout {
            visible: panel.host.focusMode !== 0
            Layout.leftMargin: 44
            WritingButton {
                text: qsTr("Sentence")
                selected: panel.host.focusMode === 1
                onClicked: panel.host.focusMode = 1
            }
            WritingButton {
                text: qsTr("Paragraph")
                selected: panel.host.focusMode === 2
                onClicked: panel.host.focusMode = 2
            }
        }
        Divider {}
        ModeSwitch {
            objectName: "typewriterButton"
            text: qsTr("Typewriter")
            checked: panel.host.typewriter
            onToggled: panel.host.typewriter = checked
        }
        Divider {}
        ModeSwitch {
            objectName: "animationsButton"
            text: qsTr("Interface animations")
            checked: panel.host.interfaceAnimations
            onToggled: panel.host.interfaceAnimations = checked
        }
        Divider {}
        ModeSwitch {
            objectName: "syntaxButton"
            text: qsTr("Syntax highlighting")
            checked: backend.review.syntax
            onToggled: backend.review.syntax = checked
        }
        Divider {}
        ModeSwitch {
            objectName: "styleButton"
            text: qsTr("Style check")
            checked: backend.review.style
            onToggled: backend.review.style = checked
        }
        Divider {}
        ModeSwitch {
            objectName: "authorsButton"
            text: qsTr("Show authors")
            checked: backend.review.authors
            onToggled: backend.review.authors = checked
        }
        Label {
            visible: backend.review.authors
            text: backend.review.authorshipStats || (qsTr("Mark as") + "  ·  Ctrl+Shift+P")
            color: panel.host.mutedColor
            font.pixelSize: Math.min(15, Math.max(11, panel.host.scaledSize(11)))
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 6
            wrapMode: Text.Wrap
        }
    }
}
