import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: panel
    signal insertMarkdown(string text)
    signal pdfReady(url file)
    focus: true
    padding: 14
    width: Math.round(336 * Math.min(1.5, Math.max(1, backend.textScale)))
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Connections {
        target: backend.exporter
        function onPdfReady(file) { panel.pdfReady(file); }
        function onInsertMarkdown(text) { panel.insertMarkdown(text); }
    }

    background: Rectangle {
        color: backend.themePanelBackground
        border.color: Qt.alpha(backend.themeForeground, 0.17)
        radius: 7
    }

    function copy(format) {
        panel.close();
        backend.exporter.copy(backend.documentText(), backend.fileUrl, format);
    }

    contentItem: ColumnLayout {
        spacing: 7
        Label {
            Layout.fillWidth: true
            Layout.bottomMargin: 4
            text: qsTr("Export")
            font.weight: Font.DemiBold
            color: backend.themeForeground
            horizontalAlignment: Text.AlignHCenter
        }
        WritingButton {
            objectName: "pdfPreviewButton"
            Layout.fillWidth: true
            text: qsTr("Preview") + " · PDF"
            onClicked: {
                panel.close();
                backend.exporter.previewPdf(backend.documentText(), backend.fileUrl);
            }
        }
        GridLayout {
            columns: 3
            Layout.fillWidth: true
            uniformCellWidths: true
            Repeater {
                model: ["PDF", "DOCX", "ODT", "HTML", "Markdown"]
                WritingButton {
                    id: formatButton
                    required property string modelData
                    Layout.fillWidth: true
                    text: modelData
                    background: Rectangle {
                        radius: 4
                        color: Qt.alpha(backend.themeForeground,
                                        formatButton.hovered || formatButton.visualFocus ? 0.12 : 0.05)
                    }
                    onClicked: {
                        const format = modelData === "Markdown" ? "md" : modelData.toLowerCase();
                        panel.close();
                        backend.exporter.request(format, backend.documentText(), backend.fileUrl);
                    }
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Qt.alpha(backend.themeForeground, 0.13)
        }
        WritingButton {
            Layout.fillWidth: true
            text: qsTr("Copy formatted")
            onClicked: panel.copy("formatted")
        }
        WritingButton {
            Layout.fillWidth: true
            text: qsTr("Copy Markdown")
            onClicked: panel.copy("md")
        }
        WritingButton {
            Layout.fillWidth: true
            text: qsTr("Copy as HTML")
            onClicked: panel.copy("html")
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Qt.alpha(backend.themeForeground, 0.13)
        }
        WritingButton {
            Layout.fillWidth: true
            text: qsTr("Insert DOCX")
            onClicked: {
                panel.close();
                backend.exporter.insertDocx(backend.fileUrl);
            }
        }
    }
}
