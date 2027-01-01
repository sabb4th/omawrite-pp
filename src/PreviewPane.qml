import QtQuick
import QtWebEngine
import QtWebChannel
import "ScrollMap.js" as ScrollMap

Item {
    id: pane
    objectName: "previewPane"
    required property var host
    required property TextEdit source
    // The editor viewport also implements startReading() and jump().
    required property var viewport
    required property string face
    readonly property var model: backend.preview
    readonly property var appearance: ({
        face: face, ink: host.textColor.toString(), paper: host.pageColor.toString(),
        accent: backend.themeAccent, size: Math.max(12, Math.round(host.editorFontPixelSize * 0.86))
    })
    property bool loaded: false
    property bool sending: false
    property bool followingPreview: false
    property int displayed: -1
    property real lastApplyMs: 0
    property int sequence: 0
    property int editorRequest: -1
    readonly property bool current: loaded && displayed === model.revision && !sending

    function updatePage() {
        if (!loaded || sending || displayed === model.revision)
            return;
        sending = true;
        editorRequest = -1;
        ++sequence;
        web.runJavaScript("applyPage(" + model.packet(displayed) + ")");
    }

    // A short-lived WebEngineView must never retain JavaScript callbacks
    // after its QML context disappears. Replies travel over the page channel.
    QtObject {
        id: channelEndpoint
        WebChannel.id: "preview"
        function ready() {
            pane.loaded = true;
            pane.displayed = -1;
            pane.sending = false;
            pane.restyle();
            pane.updatePage();
        }
        function applied(result: int, elapsed: real) {
            pane.lastApplyMs = elapsed;
            pane.sending = false;
            pane.displayed = result;
            if (result !== pane.model.revision)
                pane.updatePage();
            else
                pane.trackEditor();
        }
        function measured(serial: int, fromPage: bool, payload: string) {
            // Programmatic page scrolling may send a request with no reply.
            // Only a real page measurement may supersede an editor request.
            if (!pane.current || serial !== (fromPage ? pane.sequence : pane.editorRequest))
                return;
            pane.editorRequest = -1;
            pane.align(fromPage, JSON.parse(payload));
        }
    }

    function restyle() {
        if (loaded) {
            web.runJavaScript("paperView.style(" + JSON.stringify(appearance) + ")");
            trackEditor();
        }
    }

    function trackEditor() {
        if (!current || followingPreview || !viewport.visible || !model.count)
            return;
        sync(false);
    }

    // Scroll commands in the page mark their origin there. The guard here
    // prevents reflection in the other direction during a browser gesture.
    function sync(fromPage) {
        if (!current || !model.count)
            return;
        const serial = ++sequence;
        if (!fromPage)
            editorRequest = serial;
        const offset = viewport.contentY - source.y;
        const index = fromPage ? -1 : model.indexAt(source.positionAt(0, Math.max(0, offset)));
        web.runJavaScript("sendMeasurement(" + serial + "," + index + "," + displayed + ")");
    }

    function align(fromPage, data) {
        const matches = [];
        const v = pane.viewport;
        const editorMax = Math.max(0, v.contentHeight - v.height);
        for (const point of data.points) {
            const y = point[0] === 0 ? 0 : pane.source.y
                + pane.source.positionToRectangle(pane.model.position(point[0])).y;
            matches.push(fromPage ? [point[1], y] : [y, point[1]]);
        }
        if (fromPage) {
            const y = ScrollMap.position(matches, data.y, data.max, editorMax, data.height);
            pane.followingPreview = true;
            v.startReading();
            v.jump(y);
            pane.followingPreview = false;
        } else {
            const y = ScrollMap.position(matches, v.contentY, editorMax, data.max, v.height);
            web.runJavaScript("paperView.seek(" + y + "," + pane.displayed + "," + data.gesture + ")");
        }
    }

    onAppearanceChanged: restyle()
    onWidthChanged: Qt.callLater(trackEditor)
    Connections {
        target: pane.model
        function onChanged() { pane.updatePage(); }
    }
    Connections {
        target: pane.viewport
        function onContentYChanged() { pane.trackEditor(); }
        function onVisibleChanged() { Qt.callLater(pane.trackEditor); }
    }
    WebEngineView {
        id: web
        objectName: "previewWeb"
        anchors.fill: parent
        backgroundColor: pane.host.pageColor
        webChannel: WebChannel { registeredObjects: [channelEndpoint] }
        profile: WebEngineProfile { offTheRecord: true }
        settings.javascriptCanOpenWindows: false
        settings.javascriptCanAccessClipboard: false
        settings.localContentCanAccessFileUrls: false
        settings.localContentCanAccessRemoteUrls: false
        settings.focusOnNavigationEnabled: false
        settings.navigateOnDropEnabled: false
        settings.pdfViewerEnabled: false
        url: "qrc:/preview/index.html"
        onNavigationRequested: function(request) {
            if (request.url.toString() !== "qrc:/preview/index.html")
                request.reject();
        }
        onScrollPositionChanged: pane.sync(true)
        onContextMenuRequested: function(request) { request.accepted = true; }
    }
}
