import QtQuick
import QtCore
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import "EditorMutations.js" as EditorMutations

ApplicationWindow {
    id: win
    width: 1280
    height: 820
    minimumWidth: 720
    minimumHeight: 520
    flags: backend.tiledDesktop ? Qt.Window | Qt.FramelessWindowHint : Qt.Window
    visible: true
    title: (backend.modified ? "* " : "") + backend.fileName + " - " + qsTr("Write") + " · Omawrite++"

    readonly property bool darkMode: backend.darkMode
    readonly property color pageColor: backend.themeBackground
    readonly property color textColor: backend.themeForeground
    readonly property color mutedColor: Qt.tint(pageColor, Qt.alpha(textColor, 0.68))
    readonly property color selectionFill: backend.themeSelection
    readonly property color selectionTextColor: backend.themeSelectionForeground
    // The theme's shade for panels, which the search bar, font picker and
    // tooltips sit on.
    readonly property color panelColor: backend.themePanelBackground
    // The desktop's text size knob (GNOME's text-scaling-factor, which
    // `omarchy display text size` drives) anchored so its 12px default leaves
    // the app at the sizes it was designed around, times the user's own
    // text size set with Ctrl+= / Ctrl+- / Ctrl+wheel.
    readonly property real textScale: backend.textScale
    readonly property int editorFontPixelSize: scaledSize(20)
    readonly property int footerHeight: Math.max(42, scaledSize(42))
    // Reserve space for the first three heading levels before typing.
    // Measuring the current line instead would shift the column on each edit.
    readonly property int gutter: {
        const limit = Math.floor(editorFlick.width * 0.20);
        const preferred = Math.ceil(writerFontMetrics.averageCharacterWidth * 7.5);
        if (previewMode !== 1)
            return Math.min(limit, preferred);
        const compact = Math.min(preferred, Math.floor(editorFlick.width * 0.10));
        return Math.min(limit, Math.max(compact, Math.ceil(writerFontMetrics.advanceWidth("### "))));
    }
    readonly property int editorWidth: Math.max(0, Math.min(
        Math.round(writerFontMetrics.averageCharacterWidth * preferences.columns),
        editorFlick.width - 2 * gutter - 12))
    property int focusMode: 0
    property alias typewriter: preferences.typewriter
    property alias interfaceAnimations: preferences.interfaceAnimations
    property bool typing: false
    readonly property bool barsVisible: !typing || searchOpen || !editor.activeFocus
                                        || typePanel.visible || previewMode === 2

    Settings {
        id: preferences
        category: "writing"
        property int columns: 68
        property bool typewriter: false
        property bool interfaceAnimations: true
        property string previewFace: "Quattro"
        property real split: 0.5
    }

    property alias previewFace: preferences.previewFace
    property int previewMode: 0
    property bool libraryOpen: false
    readonly property bool canNavigate: !editor.inputMethodComposing && !unsavedChangesDialog.visible
        && !externalChangeDialog.visible && !shortcutsDialog.visible && !commandPalette.opened
        && !exportPanel.visible && !typePanel.visible && !proof.active

    function returnToEditor() {
        if (previewMode === 2) previewMode = 1;
        editor.forceActiveFocus();
    }
    function toggleLibrary() {
        typing = false;
        libraryOpen = !libraryOpen;
        returnToEditor();
    }
    function togglePreview() {
        previewMode = previewMode === 0 ? 1 : 0;
        editor.forceActiveFocus();
    }
    function toggleFullPreview() {
        previewMode = previewMode === 2 ? 1 : 2;
        if (previewMode === 1) editor.forceActiveFocus();
    }
    onPreviewModeChanged: {
        typing = false;
        if (searchOpen) closeSearch();
        if (previewMode === 2) libraryOpen = false;
        // Disconnect the page before clearing the model. Closing a preview
        // must not dispatch one last empty revision to a disappearing view.
        if (!previewMode)
            previewLoader.active = false;
        backend.enablePreview(previewMode !== 0);
        if (previewMode && !previewLoader.active) {
            previewLoader.setSource("PreviewPane.qml", {
                host: win, viewport: editorFlick, source: editor,
                face: Qt.binding(function() { return win.previewFace; })
            });
            previewLoader.active = true;
        }
        if (previewMode === 2) previewLoader.forceActiveFocus();
    }
    Shortcut { sequence: "Ctrl+R"; enabled: win.canNavigate; onActivated: win.togglePreview() }
    Shortcut { sequence: "Ctrl+Shift+R"; enabled: win.canNavigate; onActivated: win.toggleFullPreview() }
    Shortcut { sequence: "Escape"; enabled: win.canNavigate && win.previewMode === 2; onActivated: win.toggleFullPreview() }
    Shortcut { sequence: "Ctrl+E"; enabled: win.canNavigate; onActivated: win.toggleLibrary() }
    Shortcut {
        sequence: "Ctrl+Shift+O"
        enabled: win.canNavigate
        onActivated: {
            if (!win.libraryOpen) win.toggleLibrary();
            libraryPanel.openSearch();
        }
    }
    Shortcut { sequence: "Ctrl+Space"; enabled: editor.activeFocus; onActivated: libraryPanel.complete() }
    Shortcut { sequence: "Ctrl+Shift+A"; enabled: editor.activeFocus; onActivated: backend.review.authors = !backend.review.authors }
    Shortcut { sequence: "Ctrl+Shift+P"; enabled: win.canNavigate; onActivated: commandPalette.open() }
    Shortcut { sequence: "Ctrl+Alt+E"; enabled: win.canNavigate; onActivated: exportPanel.open() }


    function cycleFocus() {
        focusMode = (focusMode + 1) % 3;
        typing = false;
    }

    onTypewriterChanged: {
        typing = false;
        Qt.callLater(editorFlick.followCaret);
    }

    property bool closeConfirmed: false
    property bool searchOpen: false
    property bool searchUpdating: false
    property bool searchReplacing: false
    property var searchMatches: []
    property int searchMatchIndex: -1
    property url pendingOpenUrl
    property string pendingAction: ""
    property bool replaceOpen: false
    property bool awaitingPendingSave: false
    property int lastWindowVisibility: Window.Windowed

    onVisibilityChanged: function(visibility) {
        if (visibility !== Window.Hidden && visibility !== Window.Minimized)
            lastWindowVisibility = visibility;
    }

    Material.theme: darkMode ? Material.Dark : Material.Light
    Material.accent: backend.themeAccent
    Material.background: pageColor
    Material.foreground: textColor
    color: pageColor

    onClosing: function(close) {
        if (closeConfirmed || !backend.modified) {
            backend.rememberPosition();
            return;
        }

        close.accepted = false;
        pendingAction = "close";
        if (!unsavedChangesDialog.opened)
            unsavedChangesDialog.open();
    }

    function requestOpen(url) {
        if (!backend.modified) {
            backend.open(url);
            return;
        }
        pendingOpenUrl = url;
        pendingAction = "open";
        unsavedChangesDialog.open();
    }

    function completePendingAction() {
        var action = pendingAction;
        pendingAction = "";
        if (action === "close") {
            closeConfirmed = true;
            close();
        } else if (action === "open") {
            backend.open(pendingOpenUrl);
        }
    }

    FontMetrics {
        id: writerFontMetrics
        font.family: backend.editorFont
        font.pixelSize: win.editorFontPixelSize
    }

    // Every hardcoded size in the interface is expressed at text scale 1.
    function scaledSize(pixels) {
        return Math.max(1, Math.round(pixels * win.textScale));
    }

    function toggleFullScreen() {
        win.visibility = win.visibility === Window.FullScreen
            ? Window.Windowed
            : Window.FullScreen;
    }

    // Only the search field and the next and previous controls select a
    // match. When the document changes underneath, the matches follow along
    // without taking the writer's caret.
    function updateSearch(selectMatch) {
        searchDelay.stop();
        var previous = searchMatchIndex >= 0 ? searchMatches[searchMatchIndex] : 0;
        searchMatches = backend.searchMatches(searchField.text);
        searchMatchIndex = selectMatch ? (searchMatches.length > 0 ? 0 : -1)
                                       : matchAtOrAfter(previous);
        showSearchMatch(selectMatch);
    }

    function matchAtOrAfter(position) {
        for (let i = 0; i < searchMatches.length; ++i) {
            if (searchMatches[i] >= position)
                return i;
        }
        return searchMatches.length > 0 ? 0 : -1;
    }

    function showSearchMatch(selectMatch) {
        var start = searchMatchIndex >= 0 ? searchMatches[searchMatchIndex] : -1;
        searchUpdating = true;
        backend.setSearchHighlight(searchField.text, start);
        if (selectMatch && start >= 0) {
            editor.select(start, start + searchField.text.length);
            editorFlick.followCaret();
        }
        searchUpdating = false;
    }

    // Typing in the search field waits for a pause before searching, so
    // anything that acts on the matches catches up with the field first.
    function flushSearch() {
        if (searchDelay.running)
            updateSearch(true);
    }

    function moveSearch(direction) {
        // A pending search lands on its first match, which is where the
        // writer meant to go, rather than one past it.
        if (searchDelay.running) {
            updateSearch(true);
            return;
        }
        if (searchMatches.length === 0)
            return;
        searchMatchIndex = (searchMatchIndex + direction + searchMatches.length)
                           % searchMatches.length;
        showSearchMatch(true);
    }

    // The matches stop following the field and the text while the bar is
    // closed, and a search still waiting for a pause is dropped on closing,
    // so opening the bar searches again for what the field holds.
    function openSearch(withReplace) {
        if (previewMode === 2) previewMode = 1;
        typing = false;
        replaceOpen = withReplace || (searchOpen && replaceOpen);
        searchOpen = true;
        searchField.forceActiveFocus();
        searchField.selectAll();
        // A search still waiting in an open bar lands on its first match.
        updateSearch(searchDelay.running);
    }

    function closeSearch() {
        searchDelay.stop();
        // Hand focus to the editor before hiding the bar. Hiding the field
        // that holds focus leaves the input method with nothing focused for
        // a moment, and fcitx5 can then miss the next Ctrl+F.
        Qt.inputMethod.reset(); // qmllint disable missing-property
        editor.forceActiveFocus();
        searchOpen = false;
        searchUpdating = true;
        backend.setSearchHighlight("", -1);
        editor.deselect();
        searchUpdating = false;
    }

    // Restyling a large document for each letter typed makes typing a word
    // stall, so the search waits until the typing pauses.
    Timer {
        id: searchDelay
        interval: 150
        onTriggered: win.updateSearch(true)
    }

    Shortcut {
        sequence: "Ctrl+Shift+D"
        enabled: editor.activeFocus
        onActivated: win.cycleFocus()
    }
    Shortcut {
        sequence: "Ctrl+Shift+T"
        enabled: editor.activeFocus
        onActivated: win.typewriter = !win.typewriter
    }
    Shortcut {
        sequence: "Ctrl+Shift+F"
        enabled: win.canNavigate
        onActivated: typePanel.open()
    }
    Shortcut {
        sequence: "F10"
        enabled: editor.activeFocus
        onActivated: win.typing = false
    }
    Shortcut {
        sequences: ["Ctrl+Q", "Ctrl+W"]
        onActivated: win.close()
    }
    Shortcut {
        sequence: "Ctrl+S"
        onActivated: { win.typing = false; backend.save(); }
    }

    Shortcut {
        sequence: "Ctrl+H"
        onActivated: win.openSearch(true)
    }

    Shortcut {
        sequence: "Ctrl+B"
        context: Qt.WindowShortcut
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.wrapSelection("**")
    }

    Shortcut {
        sequence: "Ctrl+I"
        context: Qt.WindowShortcut
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.wrapSelection("*")
    }

    Shortcut {
        sequence: "Ctrl+Shift+X"
        context: Qt.WindowShortcut
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.wrapSelection("~~")
    }

    Shortcut {
        sequence: "Ctrl+K"
        context: Qt.WindowShortcut
        enabled: (editor.activeFocus || win.searchOpen) && !editor.inputMethodComposing
                 && !searchField.inputMethodComposing && !replaceField.inputMethodComposing
        onActivated: editor.insertLink()
    }

    Shortcut {
        sequences: ["Ctrl+?", "Ctrl+/", "F1"]
        onActivated: shortcutsDialog.open()
    }

    Shortcut {
        // Ctrl++ is a different shortcut to Qt, not a shifted Ctrl+=, and it is
        // the only one a layout that puts + on its own key can reach.
        sequences: ["Ctrl+=", "Ctrl++"]
        onActivated: backend.increaseTextSize()
    }

    Shortcut {
        sequence: "Ctrl+-"
        onActivated: backend.decreaseTextSize()
    }

    Shortcut {
        sequence: "Ctrl+0"
        onActivated: backend.resetTextSize()
    }

    Shortcut {
        sequence: "Ctrl+O"
        onActivated: { win.typing = false; backend.openDialog(); }
    }

    Shortcut {
        sequence: "Ctrl+N"
        onActivated: backend.newWindow()
    }

    Shortcut {
        sequence: "Ctrl+Shift+S"
        onActivated: backend.saveAsDialog()
    }

    Shortcut {
        sequence: "Ctrl+P"
        onActivated: backend.printDocument()
    }

    Shortcut {
        sequence: "Ctrl+Shift+C"
        onActivated: backend.copyAsHtml()
    }

    Shortcut {
        sequences: ["Meta+F", "F11"]
        onActivated: toggleFullScreen()
    }

    Shortcut {
        sequence: "Ctrl+Z"
        context: Qt.WindowShortcut
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.undoEdit()
    }

    Shortcut {
        sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]
        context: Qt.WindowShortcut
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.redoEdit()
    }

    Shortcut {
        sequence: "Ctrl+F"
        onActivated: win.openSearch(false)
    }

    Shortcut {
        sequence: "Ctrl+G"
        enabled: win.searchOpen
        onActivated: win.moveSearch(1)
    }

    Shortcut {
        sequence: "Ctrl+Shift+L"
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: { win.typing = false; writingStatus.showModes(); }
    }
    Shortcut {
        sequence: "Ctrl+Shift+M"
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.showEditMenu()
    }
    Shortcut {
        sequence: "Ctrl+Shift+E"
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.runEdit("wrap", "`")
    }
    Shortcut {
        sequence: "Ctrl+Shift+H"
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.runEdit("wrap", "==")
    }
    Shortcut {
        sequence: "Ctrl+Shift+K"
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.runEdit("wrap", "[[")
    }
    Shortcut {
        sequence: "Ctrl+Shift+4"
        enabled: editor.activeFocus && !editor.inputMethodComposing
        onActivated: editor.runEdit("wrap", "$")
    }

    // Format only when the user edited the same cell and has not moved
    // elsewhere. Do not treat navigation, undo or an IME preedit as input.
    Timer {
        id: tableDelay
        interval: 350
        property int position: -1
        onTriggered: {
            if (editor.activeFocus && !editor.inputMethodComposing
                    && editor.cursorPosition === position)
                editor.runEdit("table", "auto");
        }
    }

    TableContextMenu {
        id: editMenu
        objectName: "editMenu"
        onAction: (name, value) => {
            editor.forceActiveFocus();
            if (name === "wrap" && ["**", "*", "~~"].includes(value))
                editor.wrapSelection(value);
            else
                editor.runEdit(name, value);
        }
        onClosed: editor.forceActiveFocus()
    }

    Connections {
        target: backend

        function onOpenDialogRequested() {
            if (typeof filePicker !== "undefined" && filePicker)
                filePicker.openFile(backend.suggestedOpenDirectory());
        }

        function onSaveDialogRequested(suggestedUrl) {
            if (typeof filePicker !== "undefined" && filePicker)
                filePicker.saveFile(suggestedUrl);
        }

        function onSaveSucceeded() {
            // Only a save the writer chose in the prompt carries out the
            // pending close or open, never an auto-save that lands meanwhile.
            const confirmed = win.awaitingPendingSave;
            win.awaitingPendingSave = false;
            if (confirmed && win.pendingAction !== "")
                win.completePendingAction();
        }

        // Restore the previous UTF-16 position after a file load.
        function onLayoutChanged() { Qt.callLater(editorFlick.refreshLayout); }
        function onFileOpened() {
            win.typing = false;
            editor.cursorPosition = backend.savedPosition();
            editorFlick.jump(0);
            Qt.callLater(editorFlick.followCaret);
            if (win.searchOpen) {
                win.searchMatchIndex = -1;
                win.updateSearch(false);
            }
        }

        function onSaveFailed() {
            win.typing = false;
            // A failed save leaves the document as it was, so the close or
            // open it was for is off; a later save must not carry it out.
            win.awaitingPendingSave = false;
            win.pendingAction = "";
        }

        function onExternalChangeDetected(deleted, locallyModified) {
            externalChangeDialog.deleted = deleted;
            externalChangeDialog.locallyModified = locallyModified;
            externalChangeDialog.open();
        }
    }

    Connections {
        target: typeof filePicker !== "undefined" ? filePicker : null

        function onOpenSelected(url) {
            win.requestOpen(url);
        }

        function onSaveSelected(url) {
            backend.saveAs(url);
        }

        function onCancelled(forSave) {
            if (forSave) {
                win.awaitingPendingSave = false;
                win.pendingAction = "";
            }
        }

        function onFailed(message, forSave) {
            win.typing = false;
            if (forSave) {
                win.awaitingPendingSave = false;
                win.pendingAction = "";
            }
            backend.setStatus(message);
        }
    }

    UnsavedChangesDialog {
        id: unsavedChangesDialog
        objectName: "unsavedChangesDialog"
        fileName: backend.fileName
        darkMode: win.darkMode
        pageColor: win.pageColor
        textScale: win.textScale
        textColor: win.textColor
        strongTextColor: win.textColor
        activeButtonColor: backend.themeAccent
        activeButtonLabelColor: backend.themeAccentForeground
        containerWidth: win.width
        containerHeight: win.height

        // Discard must still mean discard, so nothing is auto-saved while
        // the writer decides.
        onAboutToShow: backend.holdAutoSave(true)
        onClosed: backend.holdAutoSave(false)

        onDiscardRequested: {
            backend.discardRecovery();
            win.completePendingAction();
        }

        onSaveRequested: {
            win.awaitingPendingSave = true;
            backend.save();
        }
        onCancelRequested: win.pendingAction = ""
    }

    ExternalChangeDialog {
        id: externalChangeDialog
        darkMode: win.darkMode
        pageColor: win.pageColor
        textScale: win.textScale
        textColor: win.textColor
        strongTextColor: win.textColor
        activeButtonColor: backend.themeAccent
        activeButtonLabelColor: backend.themeAccentForeground
        containerWidth: win.width
        containerHeight: win.height

        onKeepRequested: backend.keepExternalVersion()
        onReloadRequested: backend.reloadFromDisk()
    }

    ShortcutsDialog {
        id: shortcutsDialog
        darkMode: win.darkMode
        pageColor: win.pageColor
        textScale: win.textScale
        textColor: win.textColor
        activeButtonColor: backend.themeAccent
        activeButtonLabelColor: backend.themeAccentForeground
        containerWidth: win.width
        containerHeight: win.height
    }

    // Animate only the painted surface. The editor and WebEngine each get
    // their final width once, even when a shortcut reverses a transition.
    component PanelFade: Behavior {
        id: fade
        enabled: win.interfaceAnimations
        NumberAnimation {
            duration: fade.targetValue === 0 ? 115 : 185
            easing.type: Easing.OutCubic
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        HoverHandler {
            blocking: false
            property point lastPosition: Qt.point(-1, -1)
            onPointChanged: {
                // Hover events may be synthesized after an item changes under
                // a stationary pointer. Only actual motion reveals the bars.
                if (!hovered)
                    return;
                const dx = point.position.x - lastPosition.x;
                const dy = point.position.y - lastPosition.y;
                if (dx * dx + dy * dy >= 16) {
                    lastPosition = point.position;
                    win.typing = false;
                }
            }
        }

        id: workspace
        readonly property real side: win.libraryOpen ? libraryPanel.width : 0
        readonly property real available: width - side
        readonly property real fraction: Math.max(0.32, Math.min(0.68, preferences.split))
        readonly property real previewWidth: win.previewMode === 2 ? available
            : win.previewMode === 1 ? Math.round(available * (1 - fraction)) : 0

        LibraryPanel {
            id: libraryPanel
            objectName: "libraryPanel"
            host: win
            source: editor
            z: 3
            enabled: win.libraryOpen
            visible: win.libraryOpen || opacity > 0
            opacity: win.libraryOpen ? 1 : 0
            PanelFade on opacity {}
            transform: Translate {
                x: (Qt.application.layoutDirection === Qt.RightToLeft ? 24 : -24) * (1 - libraryPanel.opacity)
            }
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: win.footerHeight
            anchors.bottomMargin: win.footerHeight
            width: Math.min(320, Math.max(208, Math.round(parent.width * 0.22)))
            onFileRequested: file => win.requestOpen(file)
            onHeadingRequested: position => editorFlick.revealHeading(position)
            onDismissed: win.toggleLibrary()
        }
        Loader {
            id: previewLoader
            objectName: "previewLoader"
            active: false
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: win.footerHeight
            anchors.bottomMargin: win.footerHeight
            width: workspace.previewWidth
            // Reveal once per opening, never on subsequent Markdown revisions.
            opacity: item && item.displayed >= 0 ? 1 : 0
            PanelFade on opacity {}
            transform: Translate {
                x: (Qt.application.layoutDirection === Qt.RightToLeft ? -16 : 16) * (1 - previewLoader.opacity)
            }
            clip: true
        }
        MouseArea {
            id: divider
            objectName: "previewDivider"
            z: 2
            visible: win.previewMode === 1
            width: 11
            anchors.horizontalCenter: previewLoader.left
            anchors.top: previewLoader.top
            anchors.bottom: previewLoader.bottom
            hoverEnabled: true
            cursorShape: Qt.SplitHCursor
            onPositionChanged: function(mouse) {
                if (!pressed) return;
                const x = mapToItem(workspace, mouse.x, 0).x;
                const pos = Qt.application.layoutDirection === Qt.RightToLeft ? workspace.width - x : x;
                preferences.split = Math.max(0.32, Math.min(0.68, (pos - workspace.side) / workspace.available));
            }
            onDoubleClicked: preferences.split = 0.5
            Rectangle {
                anchors.centerIn: parent
                height: parent.height
                width: parent.containsMouse ? 2 : 1
                color: parent.containsMouse ? backend.themeAccent : Qt.alpha(win.textColor, 0.15)
                Behavior on color {
                    enabled: win.interfaceAnimations
                    ColorAnimation { duration: 110 }
                }
            }
        }

        Flickable {
            id: editorFlick
            objectName: "editorScroll"
            anchors.fill: parent
            visible: win.previewMode !== 2
            anchors.leftMargin: workspace.side + 24
            anchors.rightMargin: 24 + (win.previewMode === 1 ? workspace.previewWidth : 0)
            // Inset the scrolling area by the footer strip at both ends, so
            // scrolled text never runs under the footer buttons, status, or
            // word count, and stops just as far short of the top edge.
            anchors.topMargin: win.footerHeight
            anchors.bottomMargin: win.footerHeight
            clip: true
            contentWidth: width
            contentHeight: Math.max(height, editor.y + editor.implicitHeight
                                   + (win.typewriter ? height / 2 : 220))

            property bool reading: false
            property bool turningPage: false
            property bool aligning: false
            property real alignedAt: 0
            readonly property real overscan: Math.max(64, height / 4)

            function alignWindow() {
                alignedAt = contentY;
                backend.alignMarkers(alignedAt - editor.y - overscan, height + 2 * overscan, win.gutter);
            }

            function refreshLayout() {
                if (aligning || !editor || !focusMask || editor.inputMethodComposing)
                    return;
                aligning = true;
                try {
                    alignWindow();
                    editor.updateCaret();
                    focusMask.refresh();
                } finally {
                    aligning = false;
                }
            }
            onHeightChanged: Qt.callLater(ensureCursorVisible)
            onContentHeightChanged: {
                if (win.typewriter)
                    Qt.callLater(ensureCursorVisible);
            }
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                onPressedChanged: if (pressed) editorFlick.startReading()
                active: hovered || pressed || editorFlick.moving || motion.running || scrollLinger.running
            }

            // Also lingers after paging through the document from the
            // keyboard, so the bar shows where the jump landed. Writing past
            // the bottom edge scrolls too, but leaves the bar hidden.
            Timer {
                id: scrollLinger
                objectName: "scrollLinger"
                interval: 600
            }

            ScrollMotion {
                id: motion
                viewport: editorFlick
                pixelRatio: win.Screen.devicePixelRatio
            }

            function startReading() {
                reading = true;
                motion.stop();
            }

            function jump(y) {
                cancelFlick();
                motion.jump(y);
            }

            function revealHeading(position) {
                if (editor.inputMethodComposing || position < 0 || position > editor.length)
                    return;
                cancelFlick();
                motion.stop();
                reading = false;
                turningPage = true;
                try {
                    editor.cursorPosition = position;
                } finally {
                    turningPage = false;
                }
                const rect = editor.positionToRectangle(position);
                const target = motion.bound(win.typewriter
                    ? editor.y + rect.y + (rect.height - height) / 2 : rect.y);
                if (!win.interfaceAnimations) {
                    jump(target);
                    return;
                }
                // Limit travel on long jumps so the reader sees the destination
                // arrive without scrolling through every intervening chapter.
                const distance = target - contentY;
                if (Math.abs(distance) > height)
                    jump(target - Math.sign(distance) * height);
                scrollLinger.restart();
                motion.move(target, true);
            }

            function followCaret() {
                if (turningPage)
                    return;
                reading = false;
                motion.stop();
                cancelFlick();
                ensureCursorVisible();
            }

            WheelHandler {
                // Wayland compositors route every pointer's scroll through
                // one seat device that Qt classifies as a touchpad, so the
                // device type cannot tell a mouse wheel from two-finger
                // scrolling. Distinguish by event shape instead: discrete
                // wheel notches arrive with only angleDelta set, while
                // finger scrolling carries pixel-precise pixelDelta.
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(wheel) {
                    if (wheel.modifiers & Qt.ControlModifier) {
                        motion.stop();
                        editorFlick.zoomByWheel(wheel);
                        wheel.accepted = true;
                        return;
                    }

                    if (!wheel.pixelDelta.y && !wheel.angleDelta.y)
                        return;
                    editorFlick.reading = true;
                    editorFlick.cancelFlick();
                    scrollLinger.restart();
                    // Pixel input can already include momentum. Preserve
                    // each delta exactly, including at fractional scales.
                    if (wheel.pixelDelta.y !== 0) {
                        motion.stop();
                        editorFlick.contentY = motion.bound(editorFlick.contentY - wheel.pixelDelta.y);
                    } else {
                        motion.wheel(-wheel.angleDelta.y / 120 * win.editorFontPixelSize * 7);
                    }
                    wheel.accepted = true;
                }
            }

            onMovementStarted: startReading()
            onContentYChanged: {
                editor.hoveredLinkUrl = "";
                // The caret and focus mask move with the text. Only prepare
                // new markers as the viewport approaches the prepared edge.
                if (Math.abs(contentY - alignedAt) >= overscan * 0.75 && !aligning
                        && !editor.inputMethodComposing)
                    alignWindow();
            }

            // Ctrl+wheel changes the text size, as it does in a browser. A
            // wheel notch is a whole step, but a touchpad trickles in pixels,
            // so bank the fractions and step once a whole one is scrolled.
            property real zoomNotches: 0

            function zoomByWheel(wheel) {
                // Finger scrolling synthesizes an angleDelta too, so pixelDelta
                // is the one to test first, as in onWheel.
                var notches = wheel.pixelDelta.y !== 0
                    ? wheel.pixelDelta.y / 50
                    : wheel.angleDelta.y / 120;
                if (zoomNotches * notches < 0)
                    zoomNotches = 0;

                zoomNotches += notches;
                while (zoomNotches >= 1) {
                    backend.increaseTextSize();
                    zoomNotches -= 1;
                }
                while (zoomNotches <= -1) {
                    backend.decreaseTextSize();
                    zoomNotches += 1;
                }
            }

            // Keep the editing caret within the viewport so writing past the
            // bottom edge scrolls the page along with the text.
            function ensureCursorVisible() {
                if (reading || turningPage || (motion.running && motion.paging))
                    return;
                if (!win.typewriter && editor.cursorPosition === 0) {
                    jump(0);
                    return;
                }
                var margin = win.editorFontPixelSize * 2;
                var cursorTop = editor.y + editor.cursorRectangle.y;
                var cursorBottom = cursorTop + editor.cursorRectangle.height;
                var maxContentY = Math.max(0, contentHeight - height);

                if (win.typewriter) {
                    jump((cursorTop + cursorBottom - height) / 2);
                    return;
                }
                if (cursorBottom + margin > contentY + height)
                    jump(Math.min(maxContentY, cursorBottom + margin - height));
                else if (cursorTop - margin < contentY)
                    jump(Math.max(0, cursorTop - margin));
            }

            TextEdit {
                id: editor
                objectName: "sourceEditor"
                x: Math.round((editorFlick.width - width) / 2)
                y: win.typewriter ? editorFlick.height / 2
                                  : Math.round(Math.min(76, editorFlick.height * 0.08))
                width: win.editorWidth + win.gutter * 2
                rightPadding: win.gutter
                height: Math.max(editorFlick.height - y - 96, implicitHeight + 20)
                text: ""
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                persistentSelection: true
                activeFocusOnPress: true
                color: win.textColor
                selectedTextColor: win.selectionTextColor
                selectionColor: win.selectionFill
                font.family: backend.editorFont
                font.pixelSize: win.editorFontPixelSize
                font.weight: Font.Normal
                // Native rendering hints glyphs to the pixel grid, which is
                // crispest at whole scale factors but misplaces and unevenly
                // rasterizes glyphs at fractional ones (and goes stale when
                // the compositor delivers the fractional scale after the
                // first frame). Fall back to Qt's scalable renderer there.
                renderType: Screen.devicePixelRatio % 1 === 0 ? TextEdit.NativeRendering : TextEdit.QtRendering
                // Qt positions the delegate before the first visual line has
                // moved into the margin. Use the same coordinates as hit testing.
                property real caretX: 0
                function updateCaret() {
                    // Replacing a selection can temporarily detach the cursor.
                    // Keep its last position until Qt finishes the edit.
                    if (cursorPosition >= 0 && cursorPosition <= length)
                        caretX = positionToRectangle(cursorPosition).x;
                }
                cursorDelegate: Item {
                    id: caret
                    width: 1
                    Rectangle {
                        objectName: "writingCaret"
                        x: editor.inputMethodComposing ? 0 : Math.round(editor.caretX) - caret.x
                        width: 1
                        height: parent.height
                        color: backend.themeAccent
                    }
                }
                onCursorRectangleChanged: {
                    // Qt resets the first visual line on each edit. Reposition
                    // it before painting either the text or its cursor.
                    editorFlick.refreshLayout();
                    editorFlick.ensureCursorVisible();
                }
                onActiveFocusChanged: Qt.callLater(editorFlick.refreshLayout)
                onInputMethodComposingChanged: {
                    backend.setComposing(inputMethodComposing);
                    if (inputMethodComposing)
                        tableDelay.stop();
                    Qt.callLater(editorFlick.refreshLayout);
                }
                onWidthChanged: Qt.callLater(editorFlick.refreshLayout)
                onCursorPositionChanged: {
                    backend.setCaretPosition(cursorPosition);
                    editorFlick.refreshLayout();
                    if (editorFlick.reading || motion.running)
                        editorFlick.followCaret();
                }
                onFontChanged: backend.documentFontChanged()

                // The document's own characters, where `text` turns non-breaking
                // spaces into spaces; read this for text that is written back.
                function rawText() {
                    return backend.documentText();
                }

                // One edit command, so a single undo takes the change back.
                function replaceText(start, end, replacement) {
                    if (!inputMethodComposing && !readOnly)
                        backend.edits.replaceRange(start, end, replacement, selectionAnchor(), cursorPosition);
                }

                function undoEdit() {
                    const previous = backend.edits.undoSelection();
                    tableDelay.stop();
                    undo();
                    if (backend.edits.betweenTableEdits())
                        undo();
                    tableDelay.stop();
                    if (previous.x >= 0)
                        select(previous.x, previous.y);
                }

                function redoEdit() {
                    tableDelay.stop();
                    redo();
                    if (backend.edits.betweenTableEdits())
                        redo();
                    tableDelay.stop();
                }

                function selectionAnchor() {
                    return cursorPosition === selectionStart ? selectionEnd : selectionStart;
                }

                function runEdit(command, value) {
                    if (inputMethodComposing || readOnly)
                        return false;
                    const result = backend.edits.edit(command, value || "", selectionAnchor(), cursorPosition);
                    if (result.x < 0)
                        return false;
                    if (result.x === result.y)
                        cursorPosition = result.y;
                    else
                        select(result.x, result.y);
                    return true;
                }

                function showEditMenu() {
                    tableDelay.stop();
                    editMenu.showAt(mapToItem(win.contentItem, cursorRectangle.x,
                                             cursorRectangle.y + cursorRectangle.height),
                                    backend.edits.inTable(cursorPosition));
                }

                function replaceSelectionWith(replacement) {
                    EditorMutations.replaceRange(editor, selectionStart, selectionEnd, replacement);
                }

                function wrapSelection(marker) {
                    forceActiveFocus();
                    EditorMutations.toggleWrap(editor, marker,
                                               backend.emphasisSpanAt(cursorPosition, marker));
                }

                function insertLink() {
                    forceActiveFocus();
                    var start = selectionStart;
                    var end = selectionEnd;
                    var selected = rawText().slice(start, end);
                    var url = backend.clipboardUrl();
                    var label = selected.length > 0 ? selected : qsTr("link text");
                    var markdown = markdownLink(label, url.length > 0 ? url : "https://");
                    var labelLength = escapeMarkdownLinkText(label).length;
                    if (selected.length === 0) {
                        EditorMutations.replaceRange(editor, start, end, markdown,
                                                     1, 1 + labelLength);
                    } else if (url.length === 0) {
                        EditorMutations.replaceRange(editor, start, end, markdown,
                                                     labelLength + 3,
                                                     markdown.length - 1);
                    } else {
                        EditorMutations.replaceRange(editor, start, end, markdown);
                    }
                }

                function smartReturn(softBreak) {
                    if (softBreak) {
                        replaceSelectionWith("\n");
                        return;
                    }
                    var start = selectionStart;
                    var end = selectionEnd;
                    var docText = text;
                    var lineStart = start > 0 ? docText.lastIndexOf("\n", start - 1) + 1 : 0;
                    if (backend.insideFence(start)) {
                        replaceSelectionWith("\n");
                        return;
                    }
                    // Raw, as its indentation is copied onto the next line.
                    var line = rawText().slice(lineStart, start);
                    var match = line.match(/^(\s*)([-+*]|\d+[.)]|>+)\s+(.*)$/);
                    if (match) {
                        const task = match[3].match(/^\[[ xX]\](?:[ \t]+(.*)|$)/);
                        const body = task ? task[1] || "" : match[3];
                        if (body.trim().length === 0) {
                            EditorMutations.replaceRange(editor, lineStart, end, "\n");
                        } else {
                            let marker = match[2];
                            if (/^\d/.test(marker))
                                marker = (parseInt(marker) + 1) + marker.slice(-1);
                            replaceSelectionWith("\n" + match[1] + marker + (task ? " [ ] " : " "));
                        }
                        return;
                    }
                    // A new paragraph stands apart from the one above it by a
                    // blank line, which is the second break here. A line that
                    // is already blank has nothing to stand apart from, so
                    // that break would only be a gap nobody asked for.
                    // The break lands on what the selection leaves behind, which
                    // is not the caret's line when it was dragged right to left.
                    var head = docText.slice(lineStart, start);
                    var lineEnd = docText.indexOf("\n", end);
                    var rest = lineEnd < 0 ? docText.slice(end)
                                           : docText.slice(end, lineEnd);
                    if (/^\s*$/.test(head) && /^\s*$/.test(rest)) {
                        replaceSelectionWith("\n");
                        return;
                    }
                    replaceSelectionWith("\n\n");
                }

                // Tab nests the list items the caret or selection touches four
                // spaces deeper, and Shift+Tab lifts them back out by the same
                // step. Lines that are neither items, their indented
                // continuations, nor blank, and code fences, leave Tab alone.
                function indentListItems(outdent) {
                    // "* * *" and "- - -" are rules, not items.
                    var listItem = function(line) {
                        return /^[ \t]*(?:[-+*]|\d+[.)])[ \t]/.test(line)
                            && !/^ {0,3}([-*])([ \t]*\1){2,}[ \t]*$/.test(line);
                    };
                    // A tab runs to the next four-column stop.
                    var columns = function(line) {
                        return line.match(/^[ \t]*/)[0].split("").reduce(function(column, c) {
                            return c === "\t" ? column + 4 - column % 4 : column + 1;
                        }, 0);
                    };

                    // A selection that ends at the start of a line leaves it be.
                    // lastIndexOf would read -1 as 0, a newline right there.
                    var docText = text;
                    var start = selectionStart > 0 ? docText.lastIndexOf("\n", selectionStart - 1) + 1 : 0;
                    var end = docText.indexOf("\n", Math.max(start, selectionEnd - 1));
                    if (end < 0)
                        end = docText.length;
                    // A line separator breaks a line on screen as a newline does,
                    // and each line keeps the one it had.
                    var parts = rawText().slice(start, end).split(/(\n|\u2028)/);
                    var lines = parts.filter(function(part, i) { return i % 2 === 0; });
                    // The selection starts at an item and holds only lines that
                    // belong to one: other items, blanks, and indented lines.
                    // A fence indented under an item moves along with it whole;
                    // a selection that starts or ends inside code would split it.
                    var filled = lines.filter(function(line) { return /\S/.test(line); });
                    if (!listItem(filled[0] || "")
                        || filled.some(function(line) { return /^\S/.test(line) && !listItem(line); })
                        || backend.insideFence(start)
                        || backend.insideFence(end))
                        return false;

                    // Every line moves by the same step, so the nesting within
                    // the selection is kept. Four spaces nest under any marker
                    // up to "99.", and Shift+Tab lifts no further than the
                    // shallowest line can go.
                    var step = outdent ? -Math.min.apply(null, [4].concat(filled.map(columns))) : 4;
                    if (step === 0)
                        return true;
                    var moved = lines.map(function(line) {
                        var lead = line.match(/^[ \t]*/)[0];
                        return /\S/.test(line)
                            ? " ".repeat(columns(line) + step) + line.slice(lead.length)
                            : line;
                    });
                    var nested = moved.map(function(line, i) {
                        return i > 0 ? parts[2 * i - 1] + line : line;
                    }).join("");
                    var from = Math.max(start, selectionStart + moved[0].length - lines[0].length);
                    // Neither end of the selection leaves its line, even when
                    // the indent it sat in is gone.
                    var lastStart = start + nested.length - moved[moved.length - 1].length;
                    var to = Math.max(from, lastStart, selectionEnd + nested.length - (end - start));
                    var forward = cursorPosition === selectionEnd;
                    replaceText(start, end, nested);
                    select(forward ? from : to, forward ? to : from);
                    return true;
                }

                function escapeMarkdownLinkText(linkText) {
                    return linkText.replace(/\\/g, "\\\\")
                                   .replace(/\[/g, "\\[")
                                   .replace(/\]/g, "\\]");
                }

                function escapeMarkdownLinkDestination(linkUrl) {
                    return linkUrl.replace(/\\/g, "\\\\")
                                  .replace(/\(/g, "\\(")
                                  .replace(/\)/g, "\\)");
                }

                function markdownLink(label, url) {
                    return "[" + escapeMarkdownLinkText(label) + "]("
                        + escapeMarkdownLinkDestination(url) + ")";
                }

                function pasteClipboardUrlAsMarkdownLink() {
                    var start = selectionStart;
                    var end = selectionEnd;
                    if (start === end)
                        return false;

                    var url = backend.clipboardUrl();
                    if (url === "")
                        return false;

                    var selected = rawText().slice(start, end);
                    var leading = selected.match(/^\s*/)[0];
                    var trailing = selected.match(/\s*$/)[0];
                    var linkText = selected.slice(leading.length,
                                                  selected.length - trailing.length);
                    if (linkText === "")
                        return false;

                    replaceSelectionWith(leading + markdownLink(linkText, url) + trailing);
                    return true;
                }

                function pasteClipboardAsPlainText() {
                    var pastedText = backend.clipboardText();
                    if (pastedText.length > 0 && !runEdit("paste", pastedText))
                        replaceSelectionWith(pastedText);
                }

                function moveCursorVisibly(direction) {
                    if (selectionStart !== selectionEnd) {
                        cursorPosition = direction > 0 ? selectionEnd : selectionStart;
                        return;
                    }

                    var pos = backend.cursorPositionStep(cursorPosition, direction);
                    cursorPosition = Math.max(0, Math.min(length, pos));
                }

                function movePage(direction, extendSelection) {
                    const height = editorFlick.height;
                    const step = Math.max(win.editorFontPixelSize, height - 2 * win.editorFontPixelSize);
                    // Key repeat starts at the pending page. After manual
                    // scrolling, page from the visible text, even if the caret
                    // was left several screens away.
                    const base = motion.running && motion.paging ? motion.target : editorFlick.contentY;
                    const rect = cursorRectangle;
                    const screenY = editor.y + rect.y + rect.height / 2 - base;
                    const anchor = !win.typewriter && screenY >= 0 && screenY <= height
                        ? screenY : height / 2;
                    const y = base + direction * step + anchor - editor.y;
                    // PageDown snaps to a line. On the way back, its rounding
                    // and the hanging heading's different x can land after "# ".
                    // Compare the projected caret top with the first line.
                    const atStart = direction < 0 && y - rect.height / 2 < positionToRectangle(0).height;
                    const target = atStart || y < 0 ? 0 : y >= implicitHeight ? length : positionAt(rect.x, y);

                    editorFlick.cancelFlick();
                    editorFlick.reading = false;
                    editorFlick.turningPage = true;
                    try {
                        if (extendSelection)
                            moveCursorSelection(target, TextEdit.SelectCharacters);
                        else
                            cursorPosition = target;
                    } finally {
                        editorFlick.turningPage = false;
                    }
                    const center = editor.y + cursorRectangle.y + cursorRectangle.height / 2;
                    motion.move(!win.typewriter && target === 0 ? 0 : center - anchor, true);
                }

                function deleteLineBreak() {
                    if (selectionStart !== selectionEnd || inputMethodComposing)
                        return false;
                    // Backspace normally removes a block indent before it
                    // removes a newline. Our indent belongs to the margin.
                    if (cursorPosition === 0)
                        return true;
                    if (getText(cursorPosition - 1, cursorPosition) !== "\n")
                        return false;
                    if (!deleteParagraphBreakBehindCursor())
                        remove(cursorPosition - 1, cursorPosition);
                    return true;
                }

                function deleteParagraphBreakBehindCursor() {
                    if (selectionStart !== selectionEnd || cursorPosition < 2)
                        return false;

                    // getText reads just the two characters, where text would
                    // copy the whole document on every Backspace.
                    if (getText(cursorPosition - 2, cursorPosition) !== "\n\n")
                        return false;

                    var start = cursorPosition - 2;
                    var docText = text;
                    var lineEnd = docText.indexOf("\n", cursorPosition);
                    var line = lineEnd < 0 ? docText.slice(cursorPosition)
                                           : docText.slice(cursorPosition, lineEnd);
                    // Something on the caret's line and the pair above it is a
                    // paragraph break and nothing else, either the one Return
                    // wrote to end a paragraph or the one the writer is now
                    // closing to join what it separates. Both breaks go.
                    if (/^\s*$/.test(line)) {
                        // On a blank line Return writes a single break, so up
                        // here the pair may be that break and one that was
                        // already in the document. Above a blank line Return
                        // writes a single break too, and so wrote neither of
                        // these.
                        let aboveStart = start > 0 ? docText.lastIndexOf("\n", start - 1) + 1 : 0;
                        let above = docText.slice(aboveStart, start);
                        if (/^\s*$/.test(above))
                            return false;
                        // Past that the two Returns leave the same text and the
                        // same caret, and no reading of either says which was
                        // pressed. What decides instead is that the gap is left
                        // standing: both breaks go only while a blank line of
                        // it survives them. The end of the document below the
                        // caret leaves it none...
                        if (lineEnd < 0)
                            return false;
                        // ...and so does the next paragraph, which the pair
                        // would otherwise be pulled up against.
                        let belowEnd = docText.indexOf("\n", lineEnd + 1);
                        let below = belowEnd < 0 ? docText.slice(lineEnd + 1)
                                                 : docText.slice(lineEnd + 1, belowEnd);
                        if (!/^\s*$/.test(below))
                            return false;
                    }

                    remove(start, cursorPosition);
                    cursorPosition = start;
                    return true;
                }

                Keys.priority: Keys.BeforeItem
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Alt)
                        win.typing = false;
                    if (inputMethodComposing || readOnly)
                        return;
                    if (event.matches(StandardKey.Undo)) {
                        undoEdit();
                        event.accepted = true;
                        return;
                    }
                    if (event.matches(StandardKey.Redo) ||
                            ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Y)) {
                        redoEdit();
                        event.accepted = true;
                        return;
                    }
                    const modifiedKey = event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier);
                    const shift = event.modifiers & Qt.ShiftModifier;
                    const tab = event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab;
                    const enter = event.key === Qt.Key_Return || event.key === Qt.Key_Enter;
                    if (event.modifiers === Qt.ControlModifier && event.key >= Qt.Key_1 && event.key <= Qt.Key_6) {
                        event.accepted = runEdit("heading", String(event.key - Qt.Key_0));
                        return;
                    }
                    if (!modifiedKey) {
                        const key = event.key;
                        if ((tab && runEdit("tab", shift || key === Qt.Key_Backtab ? "back" : ""))
                                || (key === Qt.Key_Escape && runEdit("cancel"))
                                || (key === Qt.Key_Backspace && runEdit("backspace"))
                                || (enter && !shift && runEdit("enter"))
                                || (key === Qt.Key_Space && runEdit("space"))
                                || (event.text.length === 1 && "([]){}\"'*_`$".includes(event.text)
                                    && runEdit("pair", event.text))) {
                            event.accepted = true;
                            return;
                        }
                    }
                    var pasteKey = (event.key === Qt.Key_V)
                        && (event.modifiers & Qt.ControlModifier)
                        && !(event.modifiers & (Qt.AltModifier | Qt.MetaModifier | Qt.ShiftModifier));
                    var shiftInsert = (event.key === Qt.Key_Insert)
                        && (event.modifiers & Qt.ShiftModifier)
                        && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier));
                    if (pasteKey || shiftInsert) {
                        if (!pasteClipboardUrlAsMarkdownLink())
                            pasteClipboardAsPlainText();
                        event.accepted = true;
                        return;
                    }

                    var pageKey = event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp;
                    var documentEdgeKey = (event.key === Qt.Key_Home || event.key === Qt.Key_End)
                        && (event.modifiers & Qt.ControlModifier);
                    if (pageKey || documentEdgeKey)
                        scrollLinger.restart();
                    if (documentEdgeKey)
                        Qt.callLater(editorFlick.followCaret);

                    var returnKey = event.key === Qt.Key_Return || event.key === Qt.Key_Enter;
                    var commandModifier = event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier);
                    if (returnKey && !commandModifier) {
                        smartReturn(event.modifiers & Qt.ShiftModifier);
                        event.accepted = true;
                    } else if (!commandModifier && event.key === Qt.Key_Backspace
                               && deleteLineBreak()) {
                        event.accepted = true;
                    } else if (event.matches(StandardKey.MoveToNextChar)) {
                        moveCursorVisibly(1);
                        event.accepted = true;
                    } else if (event.matches(StandardKey.MoveToPreviousChar)) {
                        moveCursorVisibly(-1);
                        event.accepted = true;
                    } else if (!commandModifier
                               && (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab)
                               && indentListItems(event.key === Qt.Key_Backtab
                                                  || (event.modifiers & Qt.ShiftModifier))) {
                        event.accepted = true;
                    } else if (!commandModifier
                               && (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp)) {
                        movePage(event.key === Qt.Key_PageDown ? 1 : -1,
                                 event.modifiers & Qt.ShiftModifier);
                        event.accepted = true;
                    }
                }

                onTextChanged: {
                    hoveredLinkUrl = "";
                    if (win.searchUpdating)
                        return;
                    var contentChanged = backend.editorTextChanged();
                    if (contentChanged) {
                        editorFlick.refreshLayout();
                        if (editorFlick.reading || motion.running)
                            editorFlick.followCaret();
                    }
                    if (contentChanged && activeFocus && !win.searchOpen) {
                        win.typing = true;
                        if (!inputMethodComposing && getText(Math.max(0, cursorPosition - 256),
                                Math.min(length, cursorPosition + 256)).includes("|")) {
                            tableDelay.position = cursorPosition;
                            tableDelay.restart();
                        }
                    }
                    if (win.searchOpen && contentChanged && !win.searchReplacing)
                        win.updateSearch(false);
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: win.gutter
                    anchors.top: parent.top
                    text: "# " + qsTr("Start writing")
                    visible: editor.length === 0 && !editor.activeFocus
                    color: win.mutedColor
                    font.family: editor.font.family
                    font.pixelSize: editor.font.pixelSize
                    font.weight: editor.font.weight
                }

                TapHandler {
                    acceptedButtons: Qt.LeftButton
                    gesturePolicy: TapHandler.DragThreshold
                    onTapped: (point) => {
                        const x = point.position.x, y = point.position.y;
                        const caret = editor.positionAt(x, y);
                        for (let p = Math.max(0, caret - 1); p <= caret && p < editor.length; ++p) {
                            if (backend.edits.taskAt(p) < 0)
                                continue;
                            const left = editor.positionToRectangle(p);
                            const right = editor.positionToRectangle(p + 1);
                            if (x >= Math.min(left.x, right.x) && x <= Math.max(left.x, right.x)
                                    && y >= left.y && y < left.y + left.height) {
                                editor.runEdit("task", String(p));
                                break;
                            }
                        }
                    }
                }

                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: (point) => {
                        if (editor.inputMethodComposing || editor.readOnly)
                            return;
                        const at = editor.positionAt(point.position.x, point.position.y);
                        if (at < editor.selectionStart || at > editor.selectionEnd)
                            editor.cursorPosition = at;
                        editor.showEditMenu();
                    }
                }

                property string hoveredLinkUrl: ""
                property real linkHoverX: 0
                property real linkHoverY: 0

                // positionAt() snaps to the nearest caret, even past the end of a
                // line, so only count a character the pointer is inside: the one
                // on either side of that caret, whichever way the text runs.
                function linkUrlUnder(x, y) {
                    var caret = positionAt(x, y);
                    for (let position = Math.max(0, caret - 1);
                         position <= caret && position < length; ++position) {
                        let box = positionToRectangle(position);
                        let next = positionToRectangle(position + 1);
                        // A hidden marker has no width; only a line's last
                        // character needs an estimate.
                        let edge = next.y === box.y
                            ? next.x : box.x + writerFontMetrics.averageCharacterWidth;
                        if (y >= box.y && y < box.y + box.height
                                && x >= Math.min(box.x, edge) && x < Math.max(box.x, edge))
                            return backend.linkUrlAt(position);
                    }
                    return "";
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.NoButton
                    hoverEnabled: true
                    cursorShape: Qt.IBeamCursor
                    onPositionChanged: (mouse) => {
                        editor.linkHoverX = mouse.x;
                        editor.linkHoverY = mouse.y;
                        editor.hoveredLinkUrl = editor.linkUrlUnder(mouse.x, mouse.y);
                    }
                    onExited: editor.hoveredLinkUrl = ""
                }

                ToolTip {
                    visible: editor.hoveredLinkUrl.length > 0
                    x: editor.linkHoverX + 12
                    y: editor.linkHoverY + 20
                    contentItem: Label {
                        objectName: "linkTooltipText"
                        // A destination is document text; AutoText would render
                        // one that looks like HTML instead of showing it.
                        textFormat: Text.PlainText
                        text: editor.hoveredLinkUrl
                        font.family: backend.editorFont
                        font.pixelSize: win.scaledSize(12)
                        elide: Text.ElideMiddle
                    }
                    width: Math.min(implicitWidth, win.width - 32)
                }

                Component.onCompleted: {
                    backend.attachDocument(textDocument);
                    forceActiveFocus();
                }
            }
        }

        FocusMask {
            id: focusMask
            objectName: "focusMask"
            anchors.fill: editorFlick
            visible: editorFlick.visible
            source: editor
            viewport: editorFlick
            mode: win.searchOpen ? 0 : win.focusMode
            paper: win.pageColor
        }

        TitleHeaderBar {
            id: headerBar
            host: win
            typePanelOpen: typePanel.visible
            onToggleTypePanel: typePanel.visible ? typePanel.close() : typePanel.open()
        }

        TypePanel {
            id: typePanel
            objectName: "typePanel"
            host: win
            parent: headerBar.typeAnchor
            x: Qt.application.layoutDirection === Qt.RightToLeft ? 0 : parent.width - width
            y: parent.height + 8
            width: Math.min(win.width - 20, Math.max(336, Math.min(495, win.scaledSize(336))))
            columns: preferences.columns
            pixelSize: win.editorFontPixelSize
            onSetColumns: value => preferences.columns = value
            onOpened: Qt.callLater(editorFlick.refreshLayout)
            onResetDefaults: {
                backend.profile = 0;
                backend.lineSpacing = 140;
                backend.resetTextSize();
                preferences.columns = 68;
                win.previewFace = "Quattro";
            }
            onClosed: editor.forceActiveFocus()
        }

        CommandPalette {
            id: commandPalette
            objectName: "commandPalette"
            host: win
            source: editor
            onCommand: function(key) {
                if (key === "library") win.toggleLibrary();
                if (key === "preview") win.togglePreview();
                if (key === "export") exportPanel.open();
                if (key === "typography") typePanel.open();
                if (key === "modes") writingStatus.showModes();
                if (key === "shortcuts") shortcutsDialog.open();
            }
        }
        Loader {
            id: proof
            focus: active
            active: false
            onLoaded: (item as Popup).open()
            Connections {
                target: proof.item
                function onClosed() { proof.active = false; }
            }
        }
        ExportPanel {
            id: exportPanel
            objectName: "exportPanel"
            anchors.centerIn: Overlay.overlay
            onPdfReady: function(file) {
                proof.setSource("PdfProof.qml", {file: file});
                proof.active = true;
            }
            onInsertMarkdown: function(text) {
                win.returnToEditor();
                editor.replaceText(editor.selectionStart, editor.selectionEnd, text);
            }
        }

        StatusBar {
            id: writingStatus
            host: win
            onFormatRequested: editor.showEditMenu()
            onCommandsRequested: commandPalette.open()
            onExportRequested: exportPanel.open()
        }

        Pane {
            id: searchBar
            objectName: "searchBar"
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 12
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            height: win.scaledSize(win.replaceOpen ? 104 : 56)
            enabled: win.searchOpen
            visible: win.searchOpen || opacity > 0
            // Keep the second row in place until the closing fade finishes.
            onVisibleChanged: if (!visible) win.replaceOpen = false
            opacity: win.searchOpen ? 1 : 0
            PanelFade on opacity {}
            transform: Translate { y: -12 * (1 - searchBar.opacity) }
            z: 10
            leftPadding: 16
            rightPadding: 8
            topPadding: 0
            bottomPadding: 0
            Material.elevation: 8
            // Reaches here from either field or the buttons beside them.
            Keys.onEscapePressed: function(event) {
                win.closeSearch();
                event.accepted = true;
            }

            background: Rectangle {
                radius: 9
                color: win.panelColor
            }

            RowLayout {
                anchors.fill: parent
                spacing: 8

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    TextInput {
                        id: searchField
                        objectName: "searchField"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: win.replaceOpen ? parent.height / 2 : parent.height
                        verticalAlignment: TextInput.AlignVCenter
                        selectByMouse: true
                        activeFocusOnTab: true
                        color: win.textColor
                        selectionColor: win.selectionFill
                        selectedTextColor: win.selectionTextColor
                        font.pixelSize: win.scaledSize(17)
                        clip: true
                        onTextChanged: searchDelay.restart()
                        Keys.onReturnPressed: function(event) {
                            win.moveSearch((event.modifiers & Qt.ShiftModifier) ? -1 : 1);
                            event.accepted = true;
                        }
                    }

                    TextInput {
                        id: replaceField
                        objectName: "replaceField"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: parent.height / 2
                        visible: win.replaceOpen
                        verticalAlignment: TextInput.AlignVCenter
                        selectByMouse: true
                        activeFocusOnTab: true
                        clip: true
                        color: win.textColor
                        selectionColor: win.selectionFill
                        selectedTextColor: win.selectionTextColor
                        font.pixelSize: win.scaledSize(17)
                        Keys.onReturnPressed: replaceCurrentButton.clicked()
                    }

                    Label {
                        anchors.verticalCenter: replaceField.verticalCenter
                        text: qsTr("Replace with")
                        visible: win.replaceOpen && replaceField.text.length === 0
                        color: win.mutedColor
                        font.pixelSize: win.scaledSize(17)
                    }

                    Label {
                        anchors.verticalCenter: searchField.verticalCenter
                        text: qsTr("Find")
                        visible: searchField.text.length === 0
                        color: win.mutedColor
                        font.pixelSize: win.scaledSize(17)
                    }
                }

                Label {
                    Layout.preferredWidth: win.scaledSize(58)
                    Layout.fillHeight: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: win.searchMatches.length === 0
                        ? "0/0"
                        : (win.searchMatchIndex + 1) + "/" + win.searchMatches.length
                    color: win.darkMode ? win.textColor : "#62635f"
                    font.pixelSize: win.scaledSize(16)
                }

                Button {
                    id: replaceCurrentButton
                    objectName: "replaceButton"
                    visible: win.replaceOpen
                    text: qsTr("Replace")
                    onClicked: {
                        win.flushSearch();
                        if (win.searchMatchIndex < 0) return;
                        var start = win.searchMatches[win.searchMatchIndex];
                        var inserted;
                        win.searchReplacing = true;
                        try {
                            inserted = EditorMutations.replaceRange(editor, start,
                                                                    start + searchField.text.length,
                                                                    replaceField.text);
                        } finally {
                            win.searchReplacing = false;
                        }
                        // Carry on past what was just written, so a replacement
                        // the query also matches is not found again.
                        win.searchMatches = backend.searchMatches(searchField.text);
                        win.searchMatchIndex = win.matchAtOrAfter(start + inserted.length);
                        win.showSearchMatch(true);
                    }
                }

                Button {
                    objectName: "replaceAllButton"
                    visible: win.replaceOpen
                    text: qsTr("All")
                    onClicked: {
                        win.flushSearch();
                        var query = searchField.text;
                        if (query.length === 0 || win.searchMatches.length === 0) return;
                        backend.replaceAll(query, replaceField.text);
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 34
                    color: win.darkMode ? "#6f6f62" : "#d5d56e"
                }

                SearchIconButton {
                    iconName: "up"
                    iconColor: win.darkMode ? win.textColor : "#62635f"
                    onClicked: win.moveSearch(-1)
                }

                SearchIconButton {
                    iconName: "down"
                    iconColor: win.darkMode ? win.textColor : "#62635f"
                    onClicked: win.moveSearch(1)
                }

                SearchIconButton {
                    iconName: "close"
                    iconColor: win.darkMode ? win.textColor : "#62635f"
                    onClicked: win.closeSearch()
                }
            }
        }
    }

    Component.onCompleted: {
        var geometry = backend.windowGeometry();
        if (geometry.x >= 0) x = geometry.x;
        if (geometry.y >= 0) y = geometry.y;
        width = geometry.width;
        height = geometry.height;
        if (geometry.maximized) showMaximized();
    }

    Component.onDestruction: {
        if (lastWindowVisibility !== Window.FullScreen)
            backend.saveWindowGeometry(x, y, width, height, lastWindowVisibility === Window.Maximized);
    }

}
