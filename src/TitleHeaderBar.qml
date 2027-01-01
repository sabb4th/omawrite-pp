import QtQuick

Item {
    id: bar
    required property var host
    required property bool typePanelOpen
    readonly property alias typeAnchor: typeButton
    signal toggleTypePanel()

    objectName: "headerBar"
    width: parent.width
    height: bar.host.footerHeight
    opacity: bar.host.barsVisible && !bar.host.searchOpen ? 1 : 0
    enabled: opacity > 0.5
    transform: Translate { y: -7 * (1 - bar.opacity) }
    Behavior on opacity {
        enabled: bar.host.interfaceAnimations
        NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
    }

    MouseArea {
        anchors.fill: parent
        onPressed: bar.host.startSystemMove()
    }
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Qt.alpha(bar.host.textColor, 0.1)
    }
    Row {
        id: fileButtons
        anchors.left: parent.left
        anchors.leftMargin: 20
        anchors.verticalCenter: parent.verticalCenter
        spacing: Math.max(18, bar.host.scaledSize(16))
        // Brighter while there are unsaved changes, as in Plain.
        FooterIconButton {
            objectName: "saveButton"
            iconName: "save"
            size: Math.max(16, bar.host.scaledSize(16))
            iconColor: backend.modified ? bar.host.textColor : bar.host.mutedColor
            opacity: backend.modified ? 1 : 0.95
            tooltip: qsTr("Save")
            tooltipColor: bar.host.panelColor
            tooltipTextColor: bar.host.textColor
            onClicked: backend.save()
        }

        FooterIconButton {
            objectName: "openButton"
            iconName: "open"
            size: Math.max(16, bar.host.scaledSize(16))
            iconColor: bar.host.mutedColor
            opacity: 0.95
            tooltip: qsTr("Open")
            tooltipColor: bar.host.panelColor
            tooltipTextColor: bar.host.textColor
            onClicked: backend.openDialog()
        }

        FooterIconButton {
            objectName: "libraryButton"
            iconName: "library"
            size: Math.max(16, bar.host.scaledSize(16))
            iconColor: bar.host.libraryOpen ? backend.themeAccent : bar.host.mutedColor
            tooltip: qsTr("Library") + "  Ctrl+E"
            label: qsTr("Library")
            tooltipColor: bar.host.panelColor
            tooltipTextColor: bar.host.textColor
            onClicked: bar.host.toggleLibrary()
        }
        FooterIconButton {
            objectName: "previewButton"
            iconName: "preview"
            size: Math.max(16, bar.host.scaledSize(16))
            iconColor: bar.host.previewMode ? backend.themeAccent : bar.host.mutedColor
            tooltip: qsTr("Preview") + "  Ctrl+R"
            label: qsTr("Preview")
            tooltipColor: bar.host.panelColor
            tooltipTextColor: bar.host.textColor
            onClicked: bar.host.togglePreview()
        }
        FooterIconButton {
            visible: bar.host.previewMode !== 0
            objectName: "fullPreviewButton"
            iconName: "full"
            size: Math.max(16, bar.host.scaledSize(16))
            iconColor: bar.host.previewMode === 2 ? backend.themeAccent : bar.host.mutedColor
            tooltip: qsTr("Full preview") + "  Ctrl+Shift+R"
            tooltipColor: bar.host.panelColor
            tooltipTextColor: bar.host.textColor
            onClicked: bar.host.toggleFullPreview()
        }
    }

    TitlePill {
        anchors.centerIn: parent
        width: Math.max(0, Math.min(implicitWidth,
               parent.width - 2 * (Math.max(fileButtons.width, typeButton.width) + 38)))
        caption: (backend.modified ? "•  " : "") + backend.fileName
        ink: bar.host.textColor
        pixelSize: Math.max(12, bar.host.scaledSize(13))
    }

    WritingButton {
        id: typeButton
        objectName: "typeButton"
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, parent.width * 0.27)
        text: (backend.profile < 0 ? backend.editorFont
               : ["Mono", "Duo", "Quattro"][backend.profile]) + "  ⌄"
        Accessible.name: qsTr("Typography")
        hint: bar.typePanelOpen ? "" : backend.editorFont + " · " + qsTr("Typography") + "  Ctrl+Shift+F"
        selected: bar.typePanelOpen
        onClicked: bar.toggleTypePanel()
    }
}
