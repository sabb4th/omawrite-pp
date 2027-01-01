import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: commands
    required property var host
    // The editor also exposes editing commands defined in Main.qml.
    required property var source
    signal command(string key)
    readonly property alias opened: sheet.visible
    readonly property var review: backend.review
    property var spelling: ({})
    readonly property int size: Math.round(14 * Math.min(1.4, backend.textScale))

    function open() {
        if (source.inputMethodComposing)
            return;
        spelling = review.suggestionsAt(source.cursorPosition);
        query.text = "";
        results.currentIndex = 0;
        sheet.open();
        query.forceActiveFocus();
    }

    function close() { sheet.close(); }

    // Keep the searchable command registry and the live shortcuts in one
    // place. Aliases never rebind a standard editor or document shortcut.
    readonly property var entries: {
        const items = [];
        function add(key, label, shortcut, active) {
            items.push({key: key, label: label, hint: review.shortcuts[key] || shortcut || "",
                        tick: active === true});
        }
        if (spelling.original && review.spelling) {
            for (let i = 0; i < spelling.words.length; ++i)
                add("suggest-" + i, qsTr("Suggestions") + "  ·  " + spelling.words[i]);
            add("ignore", qsTr("Ignore word") + "  ·  " + spelling.original);
        }
        const authors = [qsTr("Human"), qsTr("AI"), qsTr("Reference")];
        if (source.selectionStart !== source.selectionEnd) {
            authors.forEach((name, i) => add("mark-" + (i + 1), qsTr("Mark as") + "  ·  " + name));
            add("mark-0", qsTr("Clear authorship"));
        }
        add("preview", qsTr("Preview"), "Ctrl+R");
        add("library", qsTr("Library"), "Ctrl+E");
        add("export", qsTr("Export"), "Ctrl+Alt+E");
        add("typography", qsTr("Typography"), "Ctrl+Shift+F");
        add("modes", qsTr("Writing modes"), "Ctrl+Shift+L");
        add("focus", qsTr("Cycle focus"), "Ctrl+Shift+D", host.focusMode !== 0);
        add("typewriter", qsTr("Typewriter"), "Ctrl+Shift+T", host.typewriter);
        add("animations", qsTr("Interface animations"), "", host.interfaceAnimations);
        add("syntax", qsTr("Syntax highlighting"), "", review.syntax);
        add("style", qsTr("Style check"), "", review.style);
        add("authors", qsTr("Show authors"), "Ctrl+Shift+A", review.authors);
        authors.forEach((name, i) => add("paste-" + (i + 1), qsTr("Paste as") + "  ·  " + name));
        if (review.languages.length > 0) {
            add("spelling", qsTr("Spelling") + "  ·  " + review.language, "", review.spelling);
            for (const lang of review.languages)
                if (lang !== review.language)
                    add("language-" + lang, qsTr("Spelling") + "  ·  " + lang);
        } else {
            add("unavailable", qsTr("Spelling") + "  ·  " + qsTr("No dictionaries installed"));
        }
        add("format", qsTr("Format"), "Ctrl+Shift+M");
        add("bold", qsTr("Bold"), "Ctrl+B");
        add("italic", qsTr("Italic"), "Ctrl+I");
        add("link", qsTr("Link"), "Ctrl+K");
        add("find", qsTr("Find"), "Ctrl+F");
        add("replace", qsTr("Find & Replace"), "Ctrl+H");
        add("open", qsTr("Open File"), "Ctrl+O");
        add("new", qsTr("New Window"), "Ctrl+N");
        add("save", qsTr("Save"), "Ctrl+S");
        add("saveAs", qsTr("Save As"), "Ctrl+Shift+S");
        add("print", qsTr("Print"), "Ctrl+P");
        add("copyHtml", qsTr("Copy as HTML"), "Ctrl+Shift+C");
        add("fullscreen", qsTr("Fullscreen"), "F11");
        add("shortcuts", qsTr("Keyboard shortcuts"), "F1");
        return items;
    }

    function activate(key) {
        if (key === "unavailable" || !key || source.inputMethodComposing) return;
        if (sheet.visible) sheet.close();
        source.forceActiveFocus();
        const start = source.selectionStart;
        const end = source.selectionEnd;
        if (key.startsWith("mark-")) {
            if (!source.readOnly) review.mark(start, end, Number(key.slice(5)));
        } else if (key.startsWith("paste-")) {
            if (source.readOnly) return;
            const at = review.pasteAs(start, end, Number(key.slice(6)));
            if (at >= 0) source.cursorPosition = at;
        } else if (key.startsWith("language-")) {
            review.language = key.slice(9);
        } else if (key.startsWith("suggest-")) {
            if (source.readOnly || !spelling.original
                    || source.getText(spelling.start, spelling.end) !== spelling.original)
                return;
            const word = spelling.words[Number(key.slice(8))];
            if (word) {
                source.replaceText(spelling.start, spelling.end, word);
                source.cursorPosition = spelling.start + word.length;
            }
        } else {
            switch (key) {
            case "spelling": review.spelling = !review.spelling; break;
            case "animations": host.interfaceAnimations = !host.interfaceAnimations; break;
            case "syntax": review.syntax = !review.syntax; break;
            case "style": review.style = !review.style; break;
            case "authors": review.authors = !review.authors; break;
            case "ignore": if (spelling.original) review.ignoreWord(spelling.original); break;
            case "focus": host.cycleFocus(); break;
            case "typewriter": host.typewriter = !host.typewriter; break;
            case "format": source.showEditMenu(); break;
            case "bold": if (!source.readOnly) source.wrapSelection("**"); break;
            case "italic": if (!source.readOnly) source.wrapSelection("*"); break;
            case "link": if (!source.readOnly) source.insertLink(); break;
            case "find": host.openSearch(false); break;
            case "replace": host.openSearch(true); break;
            case "open": backend.openDialog(); break;
            case "new": backend.newWindow(); break;
            case "save": backend.save(); break;
            case "saveAs": backend.saveAsDialog(); break;
            case "print": backend.printDocument(); break;
            case "copyHtml": backend.copyAsHtml(); break;
            case "fullscreen": host.toggleFullScreen(); break;
            default: commands.command(key);
            }
        }
    }

    Instantiator {
        model: Object.keys(commands.review.shortcuts).filter(key =>
            !key.startsWith("suggest-") && key !== "ignore"
                && commands.entries.some(entry => entry.key === key))
        delegate: Shortcut {
            required property string modelData
            sequence: commands.review.shortcuts[modelData] || ""
            enabled: commands.source.activeFocus && !commands.source.inputMethodComposing
            onActivated: commands.activate(modelData)
        }
    }

    function fold(text) {
        return text.toLocaleLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "");
    }

    function matches(input) {
        const term = fold(input.trim());
        if (!term) return entries;
        const hits = [];
        for (const entry of entries) {
            const title = fold(entry.label);
            const exact = title.indexOf(term);
            if (exact >= 0) {
                hits.push({score: exact, entry: entry});
                continue;
            }
            let at = 0;
            for (const ch of term) {
                at = title.indexOf(ch, at) + 1;
                if (!at) break;
            }
            if (at > 0) hits.push({score: 1000 + at, entry: entry});
        }
        return hits.sort((a, b) => a.score - b.score).map(hit => hit.entry);
    }

    Popup {
        id: sheet
        objectName: "commandPalette"
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(commands.host.width - 32, 560 * Math.min(1.3, backend.textScale))
        height: Math.min(commands.host.height - 56, commands.size * 27)
        focus: true
        modal: true
        padding: 9
        enter: Transition {
            enabled: commands.host.interfaceAnimations
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: 175; easing.type: Easing.OutCubic }
        }
        // Release the modal overlay immediately when a command opens another panel.
        exit: Transition {}
        background: Rectangle {
            radius: 9
            color: backend.themePanelBackground
            border.color: Qt.alpha(backend.themeForeground, 0.19)
        }
        contentItem: ColumnLayout {
            spacing: 6
            TextField {
                padding: 9
                selectionColor: backend.themeSelection
                selectedTextColor: backend.themeSelectionForeground
                id: query
                objectName: "commandSearch"
                Layout.fillWidth: true
                placeholderText: qsTr("Command palette")
                color: backend.themeForeground
                placeholderTextColor: Qt.alpha(backend.themeForeground, 0.66)
                font.pixelSize: commands.size + 1
                selectByMouse: true
                background: Rectangle {
                    color: backend.themeBackground
                    radius: 5
                    border.color: Qt.alpha(backend.themeForeground, 0.13)
                }
                onTextChanged: results.currentIndex = 0
                Keys.onDownPressed: results.incrementCurrentIndex()
                Keys.onUpPressed: results.decrementCurrentIndex()
                onAccepted: if (results.currentItem) commands.activate(results.model[results.currentIndex].key)
            }
            ListView {
                id: results
                objectName: "commandList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: commands.matches(query.text)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                highlightMoveDuration: 0
                keyNavigationWraps: true
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                Label {
                    anchors.centerIn: parent
                    visible: results.count === 0
                    text: qsTr("No results")
                    color: commands.host.mutedColor
                }
                delegate: ItemDelegate {
                    id: row
                    required property var modelData
                    width: results.width
                    height: commands.size * 2.55
                    enabled: modelData.key !== "unavailable"
                    focusPolicy: Qt.NoFocus
                    Accessible.name: modelData.label
                    onClicked: commands.activate(modelData.key)
                    background: Rectangle {
                        color: row.ListView.isCurrentItem ? Qt.alpha(backend.themeAccent, 0.17)
                             : row.hovered ? Qt.alpha(backend.themeForeground, 0.07) : "transparent"
                        radius: 5
                        Behavior on color {
                            enabled: commands.host.interfaceAnimations
                            ColorAnimation { duration: 90 }
                        }
                    }
                    contentItem: RowLayout {
                        Label {
                            text: (row.modelData.tick ? "✓  " : "") + row.modelData.label
                            font.pixelSize: commands.size
                            color: backend.themeForeground
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            text: row.modelData.hint
                            font.pixelSize: commands.size - 2
                            color: commands.host.mutedColor
                        }
                    }
                }
            }
        }
    }
}
