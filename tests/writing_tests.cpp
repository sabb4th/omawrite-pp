#include <QClipboard>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include "backend.h"
#include "focustracker.h"
#include "typographylayout.h"

#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextDocument>
#include <QtTest>

class WritingTests : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    std::unique_ptr<Backend> backend;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *window = nullptr;
    QQuickItem *editor = nullptr;
    QStringList warnings;

    QRectF box(int position) const {
        QRectF result;
        QMetaObject::invokeMethod(editor, "positionToRectangle", Q_RETURN_ARG(QRectF, result),
                                  Q_ARG(int, position));
        return result;
    }

    QQuickItem *item(const char *name) const {
        return window->findChild<QQuickItem *>(QString::fromLatin1(name));
    }

    void openWindow() {
        backend = std::make_unique<Backend>();
        engine = std::make_unique<QQmlApplicationEngine>();
        connect(engine.get(), &QQmlEngine::warnings, this, [this](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings.append(error.toString());
        });
        engine->rootContext()->setContextProperty("backend", backend.get());
        engine->load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine->rootObjects().isEmpty());
        window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        QVERIFY(window);
        window->resize(1080, 720);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        editor = item("sourceEditor");
        QVERIFY(editor);
        QTRY_VERIFY(editor->hasActiveFocus());
    }

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        QStandardPaths::setTestModeEnabled(true);
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        QCoreApplication::setOrganizationName("OmawriteTest");
        QCoreApplication::setApplicationName("WritingTests");
        QQuickStyle::setStyle("Material");
        for (const auto &face : {"Regular", "Bold", "Italic", "BoldItalic"})
            QVERIFY(QFontDatabase::addApplicationFont(
                QStringLiteral(":/fonts/IBMPlexMono-%1.ttf").arg(face)) >= 0);
    }

    void cleanup() {
        engine.reset();
        backend.reset();
        QSettings().clear();
        const auto messages = warnings.join('\n');
        warnings.clear();
        QVERIFY2(messages.isEmpty(), qPrintable(messages));
    }

    void headingStaysStillWhileTyping() {
        openWindow();
        auto *header = item("headerBar");
        auto *footer = item("statusBar");
        auto *caret = item("writingCaret");
        QVERIFY(header && footer && caret);
        QTest::mouseMove(window, QPoint(300, 120));
        QTest::qWait(80);
        const qreal origin = box(0).x();
        const qreal top = box(0).y();
        QTest::keyClick(window, '#');
        QTest::keyClick(window, ' ');
        QTRY_COMPARE(header->opacity(), 0.0);
        QTRY_COMPARE(footer->opacity(), 0.0);
        // Subpixel touchpad jitter and synthetic hover updates should not
        // bring the chrome back between keystrokes.
        QTest::mouseMove(window, QPoint(301, 120));
        QSignalSpy headerChanges(header, &QQuickItem::opacityChanged);
        QSignalSpy footerChanges(footer, &QQuickItem::opacityChanged);
        int shifted = 0;
        for (char c : QByteArray("This is a heading")) {
            QKeyEvent press(QEvent::KeyPress, QChar(c).toUpper().unicode(), Qt::NoModifier, QString(QChar(c)));
            QCoreApplication::sendEvent(window, &press);
            const int at = editor->property("cursorPosition").toInt();
            // Check the first layout, before queued repairs can hide a bad frame.
            if (qAbs(box(2).x() - origin) > 1 || qAbs(box(2).y() - top) > 1
                    || qAbs(caret->mapToItem(editor, QPointF()).x() - box(at).x()) > 1)
                ++shifted;
            QTest::qWait(19);
            QVERIFY(qAbs(box(2).x() - origin) < 1);
        }
        QCOMPARE(backend->documentText(), QString("# This is a heading"));
        QCOMPARE(headerChanges.count(), 0);
        QCOMPARE(footerChanges.count(), 0);
        QCOMPARE(shifted, 0);
    }

    void panelsAnimateWithoutReflowingTheEditor() {
        openWindow();
        auto *library = item("libraryPanel");
        auto *search = item("searchBar");
        auto *field = item("searchField");
        auto *viewport = item("editorScroll");
        QVERIFY(library && search && field && viewport);
        QVERIFY(window->property("interfaceAnimations").toBool());
        const qreal fullWidth = viewport->width();
        QSignalSpy fades(library, &QQuickItem::opacityChanged);
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier);
        const qreal splitWidth = viewport->width();
        QVERIFY(splitWidth < fullWidth);
        QSignalSpy reflows(viewport, &QQuickItem::widthChanged);
        QTRY_COMPARE(library->opacity(), 1.0);
        QVERIFY(fades.size() > 1);
        QCOMPARE(reflows.size(), 0);
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier);
        QVERIFY(!library->isEnabled());
        QCOMPARE(viewport->width(), fullWidth);
        QTRY_VERIFY(!library->isVisible());
        QCOMPARE(reflows.size(), 1);

        // A shortcut can dismiss and reopen a panel before its first frame.
        QTest::keyClick(window, Qt::Key_H, Qt::ControlModifier);
        QVERIFY(field->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(editor->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTest::keyClick(window, 'a');
        QCOMPARE(field->property("text").toString(), "a");
        QTRY_COMPARE(search->opacity(), 1.0);
        QVERIFY(!window->property("replaceOpen").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::keyClick(window, 'b');
        QCOMPARE(backend->documentText(), "b");
        QTRY_VERIFY(!search->isVisible());
    }

    void animationPreferencePersists() {
        openWindow();
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
        auto *modes = window->findChild<QObject *>("writingModes");
        auto *toggle = item("animationsButton");
        QVERIFY(modes && toggle);
        QTRY_VERIFY(modes->property("opened").toBool());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          toggle->mapToScene(toggle->boundingRect().center()).toPoint());
        QVERIFY(!window->property("interfaceAnimations").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(editor->hasActiveFocus());
        engine.reset();
        backend.reset();
        openWindow();
        QVERIFY(!window->property("interfaceAnimations").toBool());
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier);
        QCOMPARE(item("libraryPanel")->opacity(), 1.0);
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier);
        QVERIFY(!item("libraryPanel")->isVisible());
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QCOMPARE(item("searchBar")->opacity(), 1.0);
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!item("searchBar")->isVisible());
    }

    void workerTracksEditorEdits() {
        openWindow();
        const auto &session = backend->session();
        auto verify = [&] {
            QTRY_COMPARE(session.latest().revision, session.revision());
            QStringList lines;
            for (const auto &block : session.latest().blocks)
                lines.append(block.source);
            QCOMPARE(lines.join('\n'), backend->documentText());
        };
        editor->setProperty("text", QStringLiteral("A🙂\u00a0café\u2028B\nFim"));
        editor->setProperty("cursorPosition", 3);
        QTest::keyClick(window, 'x');
        verify();
        QMetaObject::invokeMethod(editor, "select", Q_ARG(int, 1), Q_ARG(int, 4));
        QGuiApplication::clipboard()->setText(QStringLiteral("maré\n👩‍💻\u00a0"));
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QVERIFY(backend->documentText().contains("maré\n"));
        verify();
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        verify();
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        verify();
        QMetaObject::invokeMethod(editor, "select", Q_ARG(int, 1), Q_ARG(int, 5));
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        verify();
    }

    void undoRestoresUtf16Selection() {
        openWindow();
        const QString original = QStringLiteral("🙂 café ☕ ");
        editor->setProperty("text", original);
        QMetaObject::invokeMethod(editor, "select", Q_ARG(int, int(original.size())), Q_ARG(int, 2));
        QCOMPARE(editor->property("selectionStart").toInt(), 2);
        QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier);
        QCOMPARE(backend->edits()->undoSelection(), QPoint(int(original.size()), 2));
        QCOMPARE(backend->documentText(), QStringLiteral("🙂 **café ☕** "));
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend->documentText(), original);
        QCOMPARE(editor->property("selectionStart").toInt(), 2);
        QCOMPARE(editor->property("selectionEnd").toInt(), int(original.size()));
        QCOMPARE(editor->property("cursorPosition").toInt(), 2);
    }

    void automaticAndManualPairs() {
        openWindow();
        QTest::keyClick(window, '(');
        QCOMPARE(backend->documentText(), "()");
        QTest::keyClick(window, Qt::Key_Backspace);
        QCOMPARE(backend->documentText(), "");
        QGuiApplication::clipboard()->setText("()");
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Left);
        QTest::keyClick(window, Qt::Key_Backspace);
        QCOMPARE(backend->documentText(), ")");
        editor->setProperty("text", "test");
        editor->setProperty("cursorPosition", 4);
        QTest::keyClick(window, '\'');
        QCOMPARE(backend->documentText(), "test'");
        editor->setProperty("text", "");
        QTest::keyClick(window, '*');
        QTest::keyClick(window, ' ');
        QCOMPARE(backend->documentText(), "* ");
    }

    void tasksAndFields() {
        openWindow();
        editor->setProperty("text", "- [x] A");
        editor->setProperty("cursorPosition", 7);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend->documentText(), "- [x] A\n- [ ] ");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend->documentText(), "- [x] A\n\n");
        QTest::qWait(100);
        const auto check = box(3).topLeft() + QPointF(3, 8);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, editor->mapToScene(check).toPoint());
        QTRY_COMPARE(backend->documentText(), "- [ ] A\n\n");
        editor->setProperty("text", ";link");
        editor->setProperty("cursorPosition", 5);
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(editor->property("selectedText").toString(), "Texto");
        QTest::keyClick(window, 'a');
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(editor->property("selectedText").toString(), "https://");
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(editor->property("cursorPosition").toInt(), int(backend->documentText().size()));
    }

    void typingAndCompositionInTables() {
        openWindow();
        const QString table = "| A | B |\n| --- | --- |\n| a | b |";
        editor->setProperty("text", table);
        editor->setProperty("cursorPosition", int(table.lastIndexOf('a') + 1));
        QInputMethodEvent preedit("~", {});
        QCoreApplication::sendEvent(window, &preedit);
        QVERIFY(editor->property("inputMethodComposing").toBool());
        QTest::qWait(420);
        QCOMPARE(backend->documentText(), table);
        QInputMethodEvent finish;
        finish.setCommitString(QStringLiteral("ã"));
        QCoreApplication::sendEvent(window, &finish);
        QTRY_VERIFY(!editor->property("inputMethodComposing").toBool());
        QVERIFY(backend->documentText().contains(QStringLiteral("aã")));
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(editor->property("selectedText").toString(), "b");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend->documentText().count('\n'), 3);
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend->documentText().count('\n'), 2);
    }


    void menuControlsAndTableInsertion() {
        openWindow();
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
        auto *modes = window->findChild<QObject *>("writingModes");
        QVERIFY(modes);
        QTRY_VERIFY(modes->property("opened").toBool());
        auto *toggle = item("focusButton");
        QVERIFY(toggle);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          toggle->mapToScene(QPointF(15, 15)).toPoint());
        QTRY_COMPARE(window->property("focusMode").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(editor->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
        auto *menu = window->findChild<QObject *>("editMenu");
        QVERIFY(menu);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(backend->documentText().startsWith("| A "));
        QCOMPARE(editor->property("selectedText").toString(), "A");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend->documentText(), "");
    }

    void automaticTableLayoutSharesUndo() {
        openWindow();
        const QString text = "| A | B |\n| --- | --- |\n| abc | 1 |";
        editor->setProperty("text", text);
        editor->setProperty("cursorPosition", int(text.indexOf("abc") + 3));
        QTest::keyClick(window, 'd');
        QTRY_VERIFY(backend->documentText().startsWith("| A    | B   |"));
        QCOMPARE(editor->property("cursorPosition").toInt(), int(backend->documentText().indexOf("abcd") + 4));
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend->documentText(), text);
        QTest::qWait(400);
        QCOMPARE(backend->documentText(), text);
        QTest::keyClick(window, Qt::Key_Y, Qt::ControlModifier);
        QVERIFY(backend->documentText().startsWith("| A    | B   |"));
        QVERIFY(backend->documentText().contains("abcd"));
    }

    void inlineImageChangesRefreshOnlyThePreview() {
        openWindow();
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString owner = dir.filePath("note.md");
        const QString path = dir.filePath("parts/maps/cais azul.png");
        QVERIFY(QDir().mkpath(dir.filePath("parts")));
        QFile part(dir.filePath("parts/note.md"));
        QVERIFY(part.open(QIODevice::WriteOnly));
        part.write("![Cais](maps/cais%20azul.png)");
        part.close();
        QString note;
        for (int i = 1; i <= 100; ++i) {
            note += QString("## Porto %1\n\n").arg(i);
            note += QString("Linha %1. ").arg(i).repeated(i % 8 + 1);
            note += "\n\n| A | B |\n|---|---|\n| 1 | 2 |\n\n```\ntexto\n```\n\n";
            if (i == 50)
                note += "/parts/note.md\n\n";
        }
        editor->setProperty("text", note);
        const int at = note.indexOf("Porto 51");
        editor->setProperty("cursorPosition", at);
        backend->saveAs(QUrl::fromLocalFile(owner));
        QSignalSpy conflicts(backend.get(), &Backend::externalChangeDetected);
        backend->enablePreview(true);
        const auto &session = backend->session();
        QTRY_VERIFY(session.latest().rendered);
        const int marker = note.indexOf("/parts/note.md");
        const int index = backend->preview()->indexAt(marker);
        const auto html = [&]() { return session.latest().page.value(index).html; };
        QVERIFY(html().contains("missing"));
        QVERIFY(session.latest().dependencies.contains(path));
        QCOMPARE(backend->preview()->position(index), marker);
        const auto writeImage = [&](int height) {
            QImage image(48, height, QImage::Format_RGB32);
            image.fill(Qt::blue);
            QSaveFile file(path);
            return file.open(QIODevice::WriteOnly) && image.save(&file, "PNG") && file.commit();
        };
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QVERIFY(writeImage(32));
        QTRY_VERIFY(html().contains("data:image/png"));
        const auto small = html();
        const int previous = backend->preview()->revision();
        QVERIFY(writeImage(240));
        QTRY_VERIFY(html() != small && html().contains("data:image/png"));
        const auto delta = QJsonDocument::fromJson(backend->preview()->packet(previous).toUtf8()).object();
        QCOMPARE(delta["start"].toInt(), index);
        QCOMPARE(delta["removed"].toInt(), 1);
        QCOMPARE(delta["html"].toArray().size(), 1);
        QVERIFY(QFile::remove(path));
        QTRY_VERIFY(html().contains("missing"));
        QVERIFY(writeImage(32));
        QTRY_COMPARE(html(), small);
        QCOMPARE(backend->preview()->position(index), marker);
        QCOMPARE(backend->documentText(), note);
        QCOMPARE(editor->property("cursorPosition").toInt(), at);
        QVERIFY(!backend->modified());
        QVERIFY(conflicts.isEmpty());
    }

    void cursorAndIncludedFileAreIndependent() {
        openWindow();
        const auto owner = QUrl::fromLocalFile(home.filePath("owner.md"));
        QFile note(home.filePath("part.md"));
        QVERIFY(note.open(QIODevice::WriteOnly));
        note.write("part");
        note.close();
        editor->setProperty("text", QStringLiteral("🙂 café\n/part.md"));
        editor->setProperty("cursorPosition", 4);
        backend->saveAs(owner);
        QTRY_COMPARE(backend->session().latest().inclusions, QStringList{"part.md"});
        QSignalSpy changed(backend.get(), &Backend::inclusionChanged);
        QSignalSpy conflict(backend.get(), &Backend::externalChangeDetected);
        QVERIFY(note.open(QIODevice::Append));
        note.write(" II");
        note.close();
        QTRY_VERIFY(!changed.isEmpty());
        QVERIFY(conflict.isEmpty());
        backend->open(QUrl::fromLocalFile(note.fileName()));
        backend->open(owner);
        QCOMPARE(editor->property("cursorPosition").toInt(), 4);
    }

    void composingDefersSaveInTable() {
        openWindow();
        const auto path = QUrl::fromLocalFile(home.filePath("composing.md"));
        const QString text = "|A|B|\n|---|---|\n|a|b|";
        editor->setProperty("text", text);
        backend->saveAs(path);
        QSignalSpy saved(backend.get(), &Backend::saveSucceeded);
        editor->setProperty("cursorPosition", int(text.indexOf("|a|") + 2));
        QTest::keyClick(window, 'b');
        QInputMethodEvent preedit("~", {});
        QCoreApplication::sendEvent(window, &preedit);
        QVERIFY(editor->property("inputMethodComposing").toBool());
        QTest::qWait(5300);
        QVERIFY(saved.isEmpty());
        QFile file(path.toLocalFile());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), text.toUtf8());
        file.close();
        QInputMethodEvent finish;
        finish.setCommitString(QStringLiteral("ã"));
        QCoreApplication::sendEvent(window, &finish);
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 2500);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(file.readAll()).contains(QStringLiteral("abã")));
    }


    void detectsTilingDesktops() {
        QVERIFY(TypographyLayout::tiledDesktop("Hyprland"));
        QVERIFY(TypographyLayout::tiledDesktop("XFCE:i3"));
        QVERIFY(!TypographyLayout::tiledDesktop("GNOME"));
        QVERIFY(!TypographyLayout::tiledDesktop("i3-other"));
    }

    void distinguishesMarkdownFromOrdinaryText() {
        for (const auto &prefix : QStringList{"# ", "###### ", "* ", "- ", "+ ", "> ",
                                             "1. ", "19) ", "- [x] ", "- [ ] ", "+ [X] "})
            QCOMPARE(TypographyLayout::prefixLength(prefix + "Text"), prefix.size());
        for (const auto &text : {"#tag", "####### x", "  - nested", "* * *", "- - -", "3.14"})
            QCOMPARE(TypographyLayout::prefixLength(text), 0);
    }

    void unicodeBoundaries() {
        const QString first = QStringLiteral("Olá, São Luís! ");
        const QString second = QStringLiteral("Tudo bem? 😀");
        const QString text = first + second;
        QTextDocument doc(text + "\n\nFim.");
        const int split = int(first.size());
        const int length = int(text.size());
        QCOMPARE(FocusTracker::range(&doc, 2, true), QPoint(0, split));
        QCOMPARE(FocusTracker::range(&doc, split, true).x(), split);
        QCOMPARE(FocusTracker::range(&doc, length, true).y(), length);
        QCOMPARE(FocusTracker::range(&doc, split, false), QPoint(0, length));
        QCOMPARE(FocusTracker::range(&doc, length + 1, true), QPoint(length + 1, length + 1));
        QCOMPARE(FocusTracker::range(&doc, length + 3, true), QPoint(length + 2, length + 6));
    }

    void alignsRealLinesWithoutEditing() {
        openWindow();
        const QString text = "# Title\nBody\n- [x] Task\n> Quote\n1. First\n~~~\n# Code\n~~~";
        editor->setProperty("text", text);
        editor->setProperty("cursorPosition", 0);
        const auto aligned = [&] {
            const QString current = backend->documentText();
            const auto x = box(current.indexOf("Body")).x();
            for (const auto &word : {"Title", "Task", "Quote", "First"}) {
                if (qAbs(box(current.indexOf(word)).x() - x) > 1)
                    return false;
            }
            return box(0).x() < x && box(current.indexOf("Code")).x() > x;
        };
        QTRY_VERIFY(aligned());
        auto *caret = item("writingCaret");
        QVERIFY(caret);
        const auto cursorAligned = [&] {
            const int position = editor->property("cursorPosition").toInt();
            return qAbs(caret->mapToItem(editor, QPointF()).x() - box(position).x()) <= 1;
        };
        QTRY_VERIFY(cursorAligned());
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(window->findChild<QObject *>("typePanel")->property("opened").toBool());
        QTest::qWait(80);
        QVERIFY(aligned());
        window->resize(840, 570);
        QTest::qWait(180);
        QVERIFY(aligned());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(editor->hasActiveFocus());
        for (int profile : {1, 2, 0}) {
            backend->setProfile(profile);
            QCOMPARE(backend->profile(), profile);
            QTest::qWait(100);
            QVERIFY(aligned());
            QCOMPARE(backend->documentText(), text);
            QVERIFY(!editor->property("canUndo").toBool());
        }
        backend->increaseTextSize();
        QTRY_VERIFY(aligned());
        const QPointF target = box(0).topLeft() + QPointF(2, 9);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, editor->mapToScene(target).toPoint());
        QCOMPARE(editor->property("cursorPosition").toInt(), 0);
        const QPointF body = box(2).topLeft() + QPointF(1, 9);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, editor->mapToScene(body).toPoint());
        QCOMPARE(editor->property("cursorPosition").toInt(), 2);
        QTRY_VERIFY(cursorAligned());
        QTest::keyClick(window, Qt::Key_End);
        QTest::keyClick(window, 'x');
        QTRY_VERIFY(aligned());
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend->documentText(), text);
        QTRY_VERIFY(aligned());
    }

    void cyclesFocusAndRevealsChrome() {
        openWindow();
        editor->setProperty("text", "One. Two.\nThree.");
        editor->setProperty("cursorPosition", 6);
        const auto cycle = [&] { QTest::keyClick(window, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier); };
        auto *mask = item("focusMask");
        QVERIFY(mask);
        cycle();
        QTRY_VERIFY(mask->opacity() > 0.6);
        QCOMPARE(mask->property("start").toRectF(), box(5));
        cycle();
        QTRY_COMPARE(mask->property("start").toRectF(), box(0));
        cycle();
        QTRY_COMPARE(mask->opacity(), 0.0);
        auto *header = item("headerBar");
        auto *footer = item("statusBar");
        QVERIFY(header && footer);
        QTest::keyClick(window, 'a');
        QTRY_COMPARE(header->opacity(), 0.0);
        QTRY_COMPARE(footer->opacity(), 0.0);
        QTest::keyClick(window, Qt::Key_F10);
        QTRY_COMPARE(header->opacity(), 1.0);
        QTest::keyClick(window, 'b');
        QTRY_COMPARE(header->opacity(), 0.0);
        QTest::mouseMove(window, QPoint(80, 112));
        QTRY_COMPARE(footer->opacity(), 1.0);
        QTest::keyClick(window, 'c');
        QTRY_COMPARE(footer->opacity(), 0.0);
        QTest::keyClick(window, Qt::Key_Alt);
        QTRY_COMPARE(header->opacity(), 1.0);
    }

    void profilesHaveDistinctAdvances() {
        openWindow();
        editor->setProperty("text", "illM");
        const auto narrow = [&] { return box(1).x() - box(0).x(); };
        const auto full = [&] { return box(4).x() - box(3).x(); };
        QTRY_VERIFY(qAbs(narrow() - full()) < 0.5);
        backend->setProfile(1);
        QTRY_VERIFY_WITH_TIMEOUT(narrow() < full() - 1, 500);
        backend->setProfile(2);
        QVERIFY(backend->editorFont() != Backend::defaultEditorFont());
        backend->setProfile(0);
        QTRY_VERIFY(qAbs(narrow() - full()) < 0.5);
    }

    void spacingPreservesEditsAndRedo() {
        openWindow();
        const auto path = QUrl::fromLocalFile(home.filePath("spacing.md"));
        const QString text = QStringLiteral("A\nB\nC");
        editor->setProperty("text", text);
        backend->saveAs(path);
        backend->open(path);
        const qreal before = box(2).y() - box(0).y();
        backend->setLineSpacing(170);
        QTRY_VERIFY(box(2).y() - box(0).y() > before);
        QVERIFY(!backend->spacingPending());
        QVERIFY(!backend->modified());
        QVERIFY(!editor->property("canUndo").toBool());
        QTest::keyClick(window, 'x');
        const QString edited = backend->documentText();
        QVERIFY(edited != text);
        backend->setLineSpacing(120);
        QVERIFY(backend->spacingPending());
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend->documentText(), text);
        backend->setLineSpacing(130);
        QVERIFY(backend->spacingPending());
        QTest::keyClick(window, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(backend->documentText(), edited);
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        backend->open(path);
        QVERIFY(!backend->spacingPending());
        QTRY_VERIFY(box(2).y() - box(0).y() < before);
        QCOMPARE(backend->documentText(), text);
    }

    void countsVisibleCharactersAndPreservesRawText() {
        openWindow();
        const QString raw = QStringLiteral("cafe\u0301 № 🙂");
        editor->setProperty("text", raw);
        QTRY_COMPARE(backend->characterCount(), 8);
        QCOMPARE(backend->documentText(), raw);
    }

    void savingDoesNotRevealBarsWhileTyping() {
        openWindow();
        backend->saveAs(QUrl::fromLocalFile(home.filePath("working.md")));
        QTest::keyClick(window, 'x');
        QTRY_VERIFY_WITH_TIMEOUT(!backend->modified(), 7000);
        QTRY_COMPARE(item("statusBar")->opacity(), 0.0);
    }

    void keepsTypewriterCentered() {
        openWindow();
        auto *scroll = item("editorScroll");
        QVERIFY(scroll);
        const auto centered = [&] {
            const auto caret = editor->property("cursorRectangle").toRectF();
            return qAbs(editor->mapToItem(scroll, caret.center()).y() - scroll->height() / 2) <= 1;
        };
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(centered());
        const QString text = QStringLiteral("A long walk\n").repeated(120);
        editor->setProperty("text", text);
        for (int position : {0, 260, int(text.size())}) {
            editor->setProperty("cursorPosition", position);
            QTRY_VERIFY(centered());
        }
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(centered());
        window->resize(800, 600);
        QTest::qWait(80);
        QVERIFY(centered());
        QTest::keyClick(window, Qt::Key_F11);
        QTest::keyClick(window, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
        QTest::keyClick(window, 'A');
        QTRY_VERIFY(centered());
        QTRY_COMPARE_WITH_TIMEOUT(item("headerBar")->opacity(), 0.0, 700);
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!window->property("typewriter").toBool());
    }
};

QTEST_MAIN(WritingTests)
#include "writing_tests.moc"
