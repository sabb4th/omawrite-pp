#include "backend.h"
#include "librarycontroller.h"
#include "libraryindex.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class LibraryTests : public QObject {
    Q_OBJECT
    QTemporaryDir home;

    static bool save(const QString &name, const QString &body) {
        QFile file(name);
        const auto data = body.toUtf8();
        return QDir().mkpath(QFileInfo(name).absolutePath()) && file.open(QIODevice::WriteOnly)
            && file.write(data) == data.size();
    }

    static QStringList values(const QVariantList &rows, const QString &field) {
        QStringList result;
        for (const auto &row : rows) result << row.toMap().value(field).toString();
        return result;
    }

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        QStandardPaths::setTestModeEnabled(true);
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        QCoreApplication::setOrganizationName("OmawriteTest");
        QCoreApplication::setApplicationName("LibraryTests");
        QQuickStyle::setStyle("Material");
    }

    void cleanup() { QSettings().clear(); }

    void headingsInMemory() {
        const QString source = QStringLiteral("🌊\n# A ###\n~~~md\n# Code\n~~~\n## B\n# C");
        LibraryController controller;
        auto sections = controller.outline(source);
        QCOMPARE(values(sections, "title"), QStringList({"A", "B", "C"}));
        QCOMPARE(sections.first().toMap().value("start").toInt(), int(source.indexOf('#')));
        QCOMPARE(controller.sibling(sections, 0, 1), 2);
        QCOMPARE(controller.sibling(sections, 2, -1), 0);
        QCOMPARE(controller.sibling(sections, 1, -1), -1);
        QVERIFY(controller.moveSection(source, 0, 1).isEmpty());
        QVERIFY(controller.moveSection(source, -1, 2).isEmpty());
    }

    void movingAWholeSectionPreservesUndoAndBounds() {
        const QString source = "# Main\n## Middle\n### Leaf\n# Peer\n##### Deep";
        const auto edit = LibraryIndex::move(source, 0, 4);
        QTextDocument document(source);
        EditPlan plan;
        plan.replace(edit.value("start").toInt(), edit.value("end").toInt(),
                     edit.value("replacement").toString());
        plan.caret(edit.value("cursor").toInt());
        QVERIFY(plan.apply(&document, {0, 0}).x() >= 0);
        QCOMPARE(document.toPlainText(), QString("# Peer\n##### Deep\n#### Main\n##### Middle\n###### Leaf"));
        document.undo();
        QCOMPARE(document.toPlainText(), source);
        QCOMPARE(LibraryIndex::move("# A\n# B", 1, 0).value("replacement").toString(), QString("# B\n# A"));
    }

    void findTwoNamesAndSearchWithinScope() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto root = tmp.filePath("notes");
        const auto left = tmp.filePath("notes/a/Resumo.md");
        const auto right = tmp.filePath("notes/b/Resumo.md");
        const auto db = tmp.filePath("index.db");
        QVERIFY(save(left, QStringLiteral("# Primeiro\nOlá verão #praia [[Mar]]")));
        QVERIFY(save(right, "# Segundo\nInverno frio"));
        QVERIFY(save(root + "/Nota 2.md", "lua"));
        QVERIFY(save(root + "/Nota 10.md", "sol"));
        QVERIFY(save(tmp.filePath("external.md"), "private"));
        QVERIFY(QFile::link(tmp.filePath("external.md"), root + "/outside.md"));
        const auto scan = LibraryIndex::refresh(db, {root});
        QVERIFY(scan.ok);
        QVERIFY(scan.watched.contains(left));
        auto find = [&](const QString &term, const QString &scope = QString()) {
            return values(LibraryIndex::search({db, {root}, scope, term, {}, 0}).rows, "path");
        };
        QCOMPARE(find("name:Resumo"), QStringList({left, right}));
        QCOMPARE(find("name:Rsm", root + "/b"), QStringList{right});
        QCOMPARE(find("text:verao"), QStringList{left});
        QCOMPARE(find("text:\"inverno frio\""), QStringList{right});
        QCOMPARE(find("text:NEAR(inverno frio, 2)"), QStringList{right});
        QCOMPARE(find("text:inverno NOT verao"), QStringList{right});
        QCOMPARE(find("text:verao OR inverno").size(), 2);
        QCOMPARE(find("text:private").size(), 0);
        QCOMPARE(find("name:Nota"), QStringList({root + "/Nota 2.md", root + "/Nota 10.md"}));
        QVERIFY(find("text:\"").isEmpty());
        QCOMPARE(find("text:inverno"), QStringList{right});
        auto complete = [&](const QString &term, int kind) {
            return values(LibraryIndex::search({db, {root}, {}, term, root + "/index.md", kind}).rows, "value");
        };
        QCOMPARE(complete("Resumo|R", 1), QStringList({"a/Resumo.md|R]]", "b/Resumo.md|R]]"}));
        QCOMPARE(complete("pra", 2), QStringList{"praia"});
        QCOMPARE(complete("Nota 2", 3), QStringList{"Nota%202.md)"});
        QVERIFY(QDir(root).rename("a", "renamed"));
        QVERIFY(LibraryIndex::refresh(db, {root}).ok);
        QCOMPARE(find("text:verao"), QStringList{root + "/renamed/Resumo.md"});
        QCOMPARE(find("name:Resumo").size(), 2);
        QVERIFY(LibraryIndex::refresh(db, {}).ok);
        QVERIFY(find("name:Resumo").isEmpty());
    }

    void latestSearchAndLiveChanges() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto root = tmp.path();
        QVERIFY(save(root + "/a/note.md", "before"));
        QVERIFY(save(root + "/ignored.md", "second"));
        LibraryController library;
        QVERIFY(library.addFolder(QUrl::fromLocalFile(root)));
        QVERIFY(!library.addFolder(QUrl::fromLocalFile(root + "/a")));
        QVERIFY(!library.addFolder(QUrl("https://invalid.example")));
        library.find("text:second", {});
        library.find("text:before", {});
        QTRY_VERIFY(!library.busy());
        QVERIFY(!library.failed());
        QCOMPARE(values(library.results(), "path"), QStringList{root + "/a/note.md"});
        QVERIFY(QDir(root).rename("a", "b"));
        QTRY_COMPARE(values(library.results(), "path"), QStringList{root + "/b/note.md"});
        QVERIFY(save(root + "/b/note.md", "another text"));
        QTRY_VERIFY(library.results().isEmpty());
        QSignalSpy completed(&library, &LibraryController::suggestions);
        library.complete("abc [[not", {});
        QTRY_COMPARE(completed.count(), 1);
        QCOMPARE(completed.first().at(1).toInt(), 6);
        QCOMPARE(values(completed.first().first().toList(), "value"), QStringList{"note.md]]"});
        library.removeFolder(root);
        QTRY_VERIFY(!library.busy());
        QVERIFY(library.roots().isEmpty());
        QVERIFY(library.results().isEmpty());
    }

    void panelOpensAndFindsAnUnsavedHeading() {
        Backend backend;
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        const QFileInfo panel(QFINDTESTDATA("../src/LibraryPanel.qml"));
        QQmlComponent component(&engine);
#ifndef Q_MOC_RUN
        component.setData(R"QML(
            import QtQuick
            import QtQuick.Controls
            ApplicationWindow {
                id: win
                width: 900; height: 650; visible: true
                property color pageColor: "#ffffff"
                property color panelColor: "#eeeeee"
                property color textColor: "#111111"
                property color mutedColor: "#444444"
                property real textScale: 1
                TextEdit {
                    id: editor
                    objectName: "testEditor"
                    x: 320; width: 500; height: 600
                    text: "# A\n\n## B"
                    Component.onCompleted: backend.attachDocument(textDocument)
                }
                LibraryPanel {
                    id: panel
                    host: win
                    source: editor
                    onHeadingRequested: position => editor.cursorPosition = position
                    width: 300; height: win.height
                }
            }
        )QML", QUrl::fromLocalFile(panel.dir().filePath("LibraryFixture.qml")));
#endif
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        QScopedPointer<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        auto *tab = window->findChild<QQuickItem *>("libraryOutline");
        auto *field = window->findChild<QQuickItem *>("librarySearch");
        auto *results = window->findChild<QQuickItem *>("libraryResults");
        auto *editor = window->findChild<QQuickItem *>("testEditor");
        QVERIFY(tab && field && results && editor);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          tab->mapToScene(tab->boundingRect().center()).toPoint());
        QTRY_COMPARE(results->property("count").toInt(), 2);
        field->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_B);
        QTRY_COMPARE(results->property("count").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(editor->property("cursorPosition").toInt(), 5);
    }
};

QTEST_MAIN(LibraryTests)
#include "library_tests.moc"
