import QtQuick
import QtQuick.Controls

Item {
    id: picker

    property var fonts: []
    property string currentFont
    property string defaultFont
    property real textScale: 1
    property color panelColor: "#22221f"
    property color textColor: "#d0d0d0"
    property color mutedColor: "#909191"
    property color highlightColor: "#428bca"
    signal back()

    signal fontChosen(string family)

    readonly property var filteredFonts: {
        var query = filterField.text.trim().toLocaleLowerCase();
        if (query.length === 0)
            return fonts;
        return fonts.filter(function(family) {
            return family.toLocaleLowerCase().indexOf(query) !== -1;
        });
    }

    function scaledSize(pixels) {
        return Math.max(1, Math.round(pixels * textScale));
    }

    function choose(family) {
        if (family)
            fontChosen(family);
        back();
    }

    readonly property real headerHeight: scaledSize(34) + 13
    implicitHeight: Math.min(320, Math.max(200, scaledSize(260)))
    function begin() {
        filterField.text = "";
        fontList.currentIndex = Math.max(0, fonts.indexOf(currentFont));
        fontList.positionViewAtIndex(fontList.currentIndex, ListView.Center);
        filterField.forceActiveFocus();
    }

    Column {
        anchors.fill: parent
        spacing: 6

        Item {
            width: parent.width
            height: picker.scaledSize(34)

            TextInput {
                id: filterField
                objectName: "fontFilter"
                Keys.onEscapePressed: picker.back()
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: TextInput.AlignVCenter
                color: picker.textColor
                selectByMouse: true
                clip: true
                font.family: picker.defaultFont
                font.pixelSize: picker.scaledSize(14)
                onTextChanged: fontList.currentIndex = 0

                Keys.onUpPressed: fontList.decrementCurrentIndex()
                Keys.onDownPressed: fontList.incrementCurrentIndex()
                Keys.onReturnPressed: picker.choose(picker.filteredFonts[fontList.currentIndex])
                Keys.onEnterPressed: picker.choose(picker.filteredFonts[fontList.currentIndex])
            }

            Label {
                anchors.left: filterField.left
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Filter fonts")
                visible: filterField.text.length === 0
                color: picker.mutedColor
                font: filterField.font
            }
        }

        Rectangle {
            width: parent.width
            height: 1
            color: picker.mutedColor
            opacity: 0.3
        }

        ListView {
            id: fontList
            objectName: "fontList"
            width: parent.width
            height: picker.height - picker.headerHeight
            clip: true
            model: picker.filteredFonts
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: ItemDelegate {
                id: row
                required property string modelData
                required property int index

                width: fontList.width
                height: picker.scaledSize(36)
                leftPadding: 8
                rightPadding: 8
                highlighted: ListView.isCurrentItem
                onClicked: picker.choose(modelData)

                background: Rectangle {
                    radius: 5
                    color: picker.highlightColor
                    opacity: row.highlighted ? 0.22 : (row.hovered ? 0.12 : 0)
                }

                contentItem: Item {
                    Label {
                        anchors.left: parent.left
                        anchors.right: badge.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData
                        elide: Text.ElideRight
                        color: picker.textColor
                        font.family: row.modelData
                        font.pixelSize: picker.scaledSize(16)
                    }

                    Label {
                        id: badge
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: [row.modelData === picker.currentFont ? "✓" : "",
                               row.modelData === picker.defaultFont ? qsTr("Default") : ""]
                              .filter(function(part) { return part.length > 0; }).join(" ")
                        color: picker.mutedColor
                        font.family: picker.defaultFont
                        font.pixelSize: picker.scaledSize(11)
                    }
                }
            }
        }
    }
}
