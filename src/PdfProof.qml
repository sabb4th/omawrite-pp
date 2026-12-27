import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Pdf

Popup {
    id: proof
    objectName: "pdfProof"
    required property url file
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(960, parent.width - 40)
    height: parent.height - 40
    padding: 12
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { color: backend.themePanelBackground; radius: 6 }
    onOpened: pdf.source = file
    readonly property int pageCount: pdf.pageCount
    PdfDocument {
        id: pdf
        onStatusChanged: if (pdf.status === PdfDocument.Ready) Qt.callLater(view.scaleToWidth, view.width - 40, view.height)
    }
    contentItem: ColumnLayout {
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                color: backend.themeForeground
                text: qsTr("Preview") + " · PDF    " + (view.currentPage + 1) + " / " + pdf.pageCount
            }
            WritingButton { text: "−"; onClicked: view.renderScale = Math.max(0.2, view.renderScale / 1.2) }
            WritingButton { text: "+"; onClicked: view.renderScale = Math.min(4, view.renderScale * 1.2) }
            WritingButton { text: qsTr("Close"); onClicked: proof.close() }
        }
        PdfMultiPageView {
            id: view
            objectName: "proofView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            document: pdf
            clip: true
        }
    }
}
