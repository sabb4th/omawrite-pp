import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: panel
    required property int columns
    required property int pixelSize
    signal setColumns(int value)
    signal resetDefaults()
    required property var host
    property bool choosing: false
    onAboutToShow: choosing = false
    onChoosingChanged: if (choosing) Qt.callLater(list.begin)

    focus: true
    padding: 14
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
    background: Rectangle {
        color: backend.themePanelBackground
        border.width: 1
        border.color: Qt.alpha(backend.themeForeground, 0.15)
        radius: 5
    }

    component SettingName: Label {
        font.pixelSize: Math.round(13 * Math.min(1.5, backend.textScale))
        color: backend.themeForeground
        Layout.fillWidth: true
        wrapMode: Text.Wrap
    }

    contentItem: ColumnLayout {
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        spacing: 9
        WritingButton {
            id: family
            objectName: "familyButton"
            Layout.fillWidth: true
            text: panel.choosing ? "‹  " + qsTr("Typography") : qsTr("Font") + "   " + backend.editorFont + "  ›"
            hint: backend.editorFont
            selected: !panel.choosing && backend.profile < 0
            onClicked: panel.choosing = !panel.choosing
        }
        FontPicker {
            id: list
            objectName: "fontPicker"
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: panel.choosing
            fonts: backend.availableFonts
            currentFont: backend.editorFont
            defaultFont: "IBM Plex Mono"
            textScale: Math.min(1.5, backend.textScale)
            textColor: panel.host.textColor
            mutedColor: panel.host.mutedColor
            highlightColor: backend.themeAccent
            onFontChosen: family => backend.editorFont = family
            onBack: { panel.choosing = false; family.forceActiveFocus(); }
        }
        ColumnLayout {
            visible: !panel.choosing
            Layout.fillWidth: true
            spacing: 8
            RowLayout {
                spacing: 4
                Repeater {
                    model: ["Mono", "Duo", "Quattro"]
                    WritingButton {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        selected: backend.profile === index
                        onClicked: backend.profile = index
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Qt.alpha(backend.themeForeground, 0.13)
            }
            RowLayout {
                SettingName { text: qsTr("Text size") }
                WritingButton {
                    text: "−"
                    Accessible.name: qsTr("Decrease Text Size")
                    onClicked: backend.decreaseTextSize()
                }
                SettingName {
                    text: panel.pixelSize + " px"
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: false
                    Layout.preferredWidth: 64
                }
                WritingButton {
                    text: "+"
                    Accessible.name: qsTr("Increase Text Size")
                    onClicked: backend.increaseTextSize()
                }
            }
            RowLayout {
                SettingName { text: qsTr("Column width") }
                WritingButton {
                    text: "−"
                    enabled: panel.columns > 64
                    Accessible.name: qsTr("Narrower column")
                    onClicked: panel.setColumns(panel.columns - 4)
                }
                SettingName {
                    text: panel.columns + " ch"
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: false
                    Layout.preferredWidth: 64
                }
                WritingButton {
                    text: "+"
                    enabled: panel.columns < 80
                    Accessible.name: qsTr("Wider column")
                    onClicked: panel.setColumns(panel.columns + 4)
                }
            }
            RowLayout {
                SettingName { text: qsTr("Line spacing") }
                WritingButton {
                    text: "−"
                    enabled: backend.lineSpacing > 110
                    Accessible.name: qsTr("Decrease line spacing")
                    onClicked: backend.lineSpacing -= 10
                }
                SettingName {
                    text: backend.lineSpacing + "%"
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: false
                    Layout.preferredWidth: 64
                }
                WritingButton {
                    text: "+"
                    enabled: backend.lineSpacing < 180
                    Accessible.name: qsTr("Increase line spacing")
                    onClicked: backend.lineSpacing += 10
                }
            }
            SettingName {
                visible: backend.spacingPending
                text: qsTr("New spacing applies to the next document to preserve undo history.")
                Layout.preferredWidth: 1
            }
            RowLayout {
                visible: panel.host.previewMode > 0
                SettingName { text: qsTr("Preview") }
                WritingButton {
                    objectName: "previewFaceButton"
                    text: panel.host.previewFace + "  ⌄"
                    onClicked: models.open()
                    Menu {
                        id: models
                        Repeater {
                            model: ["Mono", "Duo", "Quattro", "Sans", "Serif", "GitHub"]
                            MenuItem {
                                required property string modelData
                                text: modelData
                                checkable: true
                                checked: panel.host.previewFace === modelData
                                onTriggered: panel.host.previewFace = modelData
                            }
                        }
                    }
                }
            }
            WritingButton {
                text: qsTr("Reset typography")
                Layout.alignment: Qt.AlignHCenter
                onClicked: panel.resetDefaults()
            }
        }
    }
}
