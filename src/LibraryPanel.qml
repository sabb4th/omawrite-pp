import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Rectangle {
    id: panel
    required property var host
    // Includes the editor’s undoable replaceText operation.
    required property var source
    signal fileRequested(url file)
    signal headingRequested(int position)
    signal dismissed()

    readonly property var library: backend.library
    readonly property color ink: host.textColor
    readonly property color accent: backend.themeAccent
    readonly property int size: Math.round(13 * Math.min(host.textScale, 1.35))
    property bool showingOutline: false
    property var sections: []
    property var folders: []
    readonly property string folder: folders.length ? folders[folders.length - 1] : ""
    readonly property bool onRoots: !showingOutline && folder === "" && !search.text.trim()
    property int dropIndex: -1
    readonly property int currentSection: {
        if (!showingOutline || !visible)
            return -1;
        const cursor = source.cursorPosition;
        let lo = 0, hi = sections.length;
        while (lo < hi) {
            const middle = (lo + hi) >> 1;
            if (sections[middle].start <= cursor) lo = middle + 1;
            else hi = middle;
        }
        return lo - 1;
    }

    color: Qt.tint(host.pageColor, Qt.alpha(ink, 0.025))
    clip: true

    function refresh() {
        if (!visible)
            return;
        if (showingOutline)
            sections = library.outline(backend.documentText());
        else if (!onRoots)
            library.find(search.text, folder);
    }
    function openSearch() {
        showingOutline = false;
        folders = [];
        Qt.callLater(function() {
            search.forceActiveFocus();
            search.selectAll();
        });
    }
    function switchPage(outline) {
        showingOutline = outline;
        search.clear();
        refresh();
        results.forceActiveFocus();
        if (showingOutline && currentSection >= 0)
            results.currentIndex = currentSection;
    }
    function choose(index) {
        if (index < 0 || index >= results.count)
            return;
        const row = results.model[index];
        if (showingOutline) {
            headingRequested(row.start);
            source.forceActiveFocus();
        } else if (row.folder) {
            folders = folders.concat([row.path]);
            search.clear();
            refresh();
        } else {
            fileRequested(row.file);
            source.forceActiveFocus();
        }
    }
    function reorder(from, to) {
        if (!showingOutline || search.text || source.inputMethodComposing || source.readOnly
                || outlineDelay.running || from < 0 || to < 0 || to >= sections.length)
            return;
        const plan = library.moveSection(backend.documentText(), from, to);
        if (plan.start === undefined)
            return;
        source.replaceText(plan.start, plan.end, plan.replacement);
        source.cursorPosition = plan.cursor;
        outlineDelay.stop();
        refresh();
        results.currentIndex = currentSection;
        results.forceActiveFocus();
    }
    function moveBy(direction) {
        const i = results.currentIndex;
        reorder(i, library.sibling(sections, i, direction));
    }

    // The popup lives in the window overlay so completion also works with
    // the sidebar closed. Discard a result if typing moved its insertion point.
    function complete() {
        if (source.inputMethodComposing || source.readOnly || source.selectedText)
            return;
        const end = source.cursorPosition;
        const start = Math.max(0, end - 512);
        suggestions.prefix = source.getText(start, end);
        suggestions.begin = start;
        suggestions.end = end;
        suggestions.file = String(backend.fileUrl);
        library.complete(suggestions.prefix, backend.fileUrl);
    }

    onVisibleChanged: {
        if (visible) {
            library.activate();
            refresh();
        }
    }
    Timer {
        id: outlineDelay
        interval: 100
        onTriggered: panel.refresh()
    }
    Connections {
        target: panel.source
        function onTextChanged() {
            if (panel.visible && panel.showingOutline)
                outlineDelay.restart();
        }
    }
    Connections {
        target: panel.library
        function onRootsChanged() { panel.folders = []; panel.refresh(); }
        function onSuggestions(rows, start) {
            if (!rows.length || !suggestions.valid())
                return;
            suggestions.replaceFrom = suggestions.begin + start;
            choices.model = rows;
            choices.currentIndex = 0;
            const rect = panel.source.cursorRectangle;
            const p = panel.source.mapToItem(suggestions.parent, rect.x, rect.y);
            suggestions.x = Math.max(8, Math.min(p.x, panel.host.width - suggestions.width - 8));
            suggestions.y = p.y + rect.height + suggestions.height > panel.host.height
                ? Math.max(8, p.y - suggestions.height) : p.y + rect.height;
            suggestions.open();
            choices.forceActiveFocus();
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Add folder")
        onAccepted: {
            if (panel.library.addFolder(selectedFolder))
                panel.switchPage(false);
        }
    }

    Rectangle {
        anchors.right: parent.right
        height: parent.height
        width: 1
        color: Qt.alpha(panel.ink, 0.12)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        RowLayout {
            spacing: 2
            WritingButton {
                id: filesTab
                objectName: "libraryFiles"
                text: qsTr("Library")
                selected: !panel.showingOutline
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                onClicked: panel.switchPage(false)
            }
            WritingButton {
                id: outlineTab
                objectName: "libraryOutline"
                text: qsTr("Outline")
                selected: panel.showingOutline
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                onClicked: panel.switchPage(true)
            }
            WritingButton {
                text: "×"
                hint: qsTr("Close")
                Accessible.name: hint
                onClicked: panel.dismissed()
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.topMargin: -8
            implicitHeight: 2
            Rectangle {
                readonly property Item tab: panel.showingOutline ? outlineTab : filesTab
                x: tab.x + (tab.width - width) / 2
                width: Math.min(26, tab.width)
                height: 2
                radius: 1
                color: panel.accent
                Behavior on x {
                    enabled: panel.visible && filesTab.animate
                    NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                }
            }
        }

        TextField {
            id: search
            objectName: "librarySearch"
            Layout.fillWidth: true
            horizontalAlignment: TextInput.AlignLeft
            color: panel.ink
            font.pixelSize: panel.size
            leftPadding: 10
            rightPadding: 10
            placeholderText: panel.showingOutline ? qsTr("Heading") : qsTr("Quick Search")
            placeholderTextColor: Qt.alpha(panel.ink, 0.6)
            selectByMouse: true
            background: Rectangle {
                radius: 5
                color: panel.host.pageColor
                border.color: search.activeFocus ? panel.accent : Qt.alpha(panel.ink, 0.15)
            }
            onTextChanged: if (!panel.showingOutline) panel.refresh()
            Keys.onDownPressed: results.incrementCurrentIndex()
            Keys.onUpPressed: results.decrementCurrentIndex()
            Keys.onEscapePressed: panel.dismissed()
            onAccepted: if (panel.showingOutline || !panel.library.busy) panel.choose(results.currentIndex)
        }

        RowLayout {
            visible: !panel.showingOutline
            Layout.fillWidth: true
            spacing: 4
            WritingButton {
                visible: panel.folders.length > 0
                text: "‹"
                hint: qsTr("Library")
                Accessible.name: hint
                onClicked: {
                    panel.folders = panel.folders.slice(0, -1);
                    panel.refresh();
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                font.pixelSize: panel.size - 1
                color: panel.host.mutedColor
                text: panel.folder ? panel.library.label(panel.folder) : qsTr("Library")
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
            }
            WritingButton {
                objectName: "libraryAdd"
                text: "+"
                hint: qsTr("Add folder")
                Accessible.name: hint
                onClicked: folderDialog.open()
            }
            WritingButton {
                visible: panel.folders.length === 1
                text: "−"
                hint: qsTr("Remove folder")
                Accessible.name: hint
                onClicked: panel.library.removeFolder(panel.folder)
            }
        }

        ListView {
            id: results
            objectName: "libraryResults"
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            model: {
                if (panel.showingOutline) {
                    const q = search.text.toLocaleLowerCase().trim();
                    return q ? panel.sections.filter(s => s.title.toLocaleLowerCase().includes(q))
                             : panel.sections;
                }
                if (panel.onRoots)
                    return panel.library.roots.map(path => ({title: panel.library.label(path), folder: true, path: path}));
                return panel.library.results;
            }
            onModelChanged: currentIndex = count ? 0 : -1
            Keys.onEscapePressed: panel.dismissed()
            Keys.onReturnPressed: panel.choose(currentIndex)
            Keys.onEnterPressed: panel.choose(currentIndex)
            Keys.onPressed: function(event) {
                if ((event.modifiers & Qt.AltModifier) && panel.showingOutline
                        && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)) {
                    panel.moveBy(event.key === Qt.Key_Up ? -1 : 1);
                    event.accepted = true;
                }
            }

            Label {
                anchors.centerIn: parent
                width: results.width - 12
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                font.pixelSize: panel.size
                color: panel.host.mutedColor
                visible: !results.count
                text: panel.showingOutline ? qsTr("No results")
                      : panel.library.failed ? qsTr("Index unavailable")
                      : panel.library.busy ? "…"
                      : panel.onRoots ? qsTr("Add folder") + "  +" : qsTr("No results")
            }

            delegate: ItemDelegate {
                id: row
                required property int index
                required property var modelData
                width: results.width
                topPadding: 8
                bottomPadding: 8
                leftPadding: 9 + ((modelData.level || 1) - 1) * 10
                rightPadding: 9
                hoverEnabled: true
                onClicked: {
                    results.currentIndex = index;
                    panel.choose(index);
                }
                Accessible.name: modelData.title
                background: Rectangle {
                    color: panel.dropIndex === row.index ? Qt.alpha(panel.accent, 0.23)
                         : row.ListView.isCurrentItem && (results.activeFocus || search.activeFocus)
                            ? Qt.alpha(panel.accent, 0.12)
                         : row.hovered ? Qt.alpha(panel.ink, 0.06) : "transparent"
                    radius: 5
                }
                contentItem: Column {
                    spacing: 2
                    Text {
                        width: parent.width
                        text: (row.modelData.folder ? "›  " : "") + row.modelData.title
                        textFormat: Text.PlainText
                        font.pixelSize: panel.size
                        font.weight: row.modelData.level === 1 ? Font.DemiBold : Font.Normal
                        color: panel.showingOutline && panel.sections[panel.currentSection]?.start === row.modelData.start
                               ? panel.accent : panel.ink
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: !!row.modelData.path && (panel.onRoots || !!search.text)
                        width: parent.width
                        font.pixelSize: panel.size - 2
                        text: row.modelData.path || ""
                        textFormat: Text.PlainText
                        color: panel.host.mutedColor
                        elide: Text.ElideLeft
                    }
                    Text {
                        visible: !!row.modelData.detail
                        width: parent.width
                        text: row.modelData.detail || ""
                        textFormat: Text.PlainText
                        font.pixelSize: panel.size - 1
                        color: panel.host.mutedColor
                        elide: Text.ElideRight
                    }
                }

                DragHandler {
                    target: null
                    enabled: panel.showingOutline && !search.text
                    onTranslationChanged: {
                        if (active) {
                            const p = row.mapToItem(results.contentItem, centroid.position.x, centroid.position.y);
                            panel.dropIndex = results.indexAt(p.x, p.y);
                        }
                    }
                    onActiveChanged: if (!active) {
                        const to = panel.dropIndex;
                        panel.dropIndex = -1;
                        panel.reorder(row.index, to);
                    }
                }
            }
        }

        RowLayout {
            visible: panel.showingOutline && !search.text
            Layout.alignment: Qt.AlignHCenter
            WritingButton {
                text: "↑"
                hint: qsTr("Move section up") + "  Alt+↑"
                Accessible.name: hint
                enabled: panel.library.sibling(panel.sections, results.currentIndex, -1) >= 0
                onClicked: panel.moveBy(-1)
            }
            WritingButton {
                text: "↓"
                hint: qsTr("Move section down") + "  Alt+↓"
                Accessible.name: hint
                enabled: panel.library.sibling(panel.sections, results.currentIndex, 1) >= 0
                onClicked: panel.moveBy(1)
            }
        }
    }

    Popup {
        id: suggestions
        objectName: "libraryCompletions"
        parent: Overlay.overlay
        focus: true
        width: Math.min(380, panel.host.width - 20)
        height: Math.min(260, choices.contentHeight + 12)
        padding: 6
        property string prefix
        property string file
        property int begin
        property int end
        property int replaceFrom
        function valid() {
            return !panel.source.inputMethodComposing && !panel.source.readOnly
                    && panel.source.cursorPosition === end && file === String(backend.fileUrl)
                    && panel.source.getText(begin, end) === prefix;
        }
        function insertChoice(index) {
            if (index < 0 || !valid())
                return;
            let after = end;
            let replacement = choices.model[index].value;
            if (replacement.endsWith("]]")) {
                const rest = panel.source.getText(end, Math.min(panel.source.length, end + 512));
                if (rest.startsWith("|") && rest.includes("]]"))
                    replacement = replacement.slice(0, -2);
                else if (rest.startsWith("]]"))
                    after += 2;
            } else if (replacement.endsWith(")") && panel.source.getText(end, end + 1) === ")") {
                ++after;
            }
            panel.source.replaceText(replaceFrom, after, replacement);
            panel.source.cursorPosition = replaceFrom + replacement.length;
            close();
        }
        onClosed: panel.source.forceActiveFocus()
        background: Rectangle {
            color: panel.host.panelColor
            radius: 6
            border.color: Qt.alpha(panel.ink, 0.16)
        }
        contentItem: ListView {
            id: choices
            clip: true
            Keys.onReturnPressed: suggestions.insertChoice(currentIndex)
            Keys.onEnterPressed: suggestions.insertChoice(currentIndex)
            Keys.onTabPressed: suggestions.insertChoice(currentIndex)
            delegate: WritingButton {
                required property var modelData
                required property int index
                text: modelData.title
                width: choices.width
                selected: ListView.isCurrentItem
                onClicked: suggestions.insertChoice(index)
            }
        }
    }
}
