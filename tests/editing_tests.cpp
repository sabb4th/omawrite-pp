#include "autosavecontroller.h"
#include "documentsession.h"
#include "editplan.h"
#include "markdowneditengine.h"
#include "tableengine.h"

#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QtTest>

namespace {
QString applyTable(const QString &text, const QString &action, int where) {
    QTextDocument doc(text);
    EditPlan plan;
    if (!TableEngine::edit(&doc, where, action, plan))
        return {};
    plan.apply(&doc, {where, where});
    return doc.toPlainText();
}
}

class EditingTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("OmawriteTest");
    }

    void bufferPreservesSurrogates() {
        DocumentBuffer buffer;
        buffer.update(QStringLiteral("A🙂Z"));
        const auto edit = buffer.update(QStringLiteral("A🙃Z"));
        QCOMPARE(edit.start, 1);
        QCOMPARE(edit.removed, 2);
        QCOMPARE(edit.inserted, QStringLiteral("🙃"));
        QCOMPARE(buffer.text, QStringLiteral("A🙃Z"));
        const auto middle = buffer.update(QStringLiteral("A🙃textoZ"));
        QCOMPARE(middle.start, 3);
        QCOMPARE(middle.removed, 0);
        QCOMPARE(middle.inserted, "texto");
        buffer.update({});
        QVERIFY(buffer.text.isEmpty());
    }

    void tokensAndFences() {
        DocumentWorker worker;
        auto r = worker.analyze(1, "# Title\n**word**\n/note.md\n~~~\n/a.md\n~~~");
        QCOMPARE(r.blocks.size(), 6);
        QCOMPARE(r.blocks.first().kind, PreviewBlock::Heading);
        QCOMPARE(r.blocks.at(1).tokens.size(), 1);
        QCOMPARE(r.inclusions, QStringList{"note.md"});
        r = worker.analyze(2, "~~~\n**word**\n/note.md\n~~~\n/a.md\n~~~");
        QCOMPARE(r.blocks.at(1).kind, PreviewBlock::Code);
        QVERIFY(r.blocks.at(1).tokens.isEmpty());
        QCOMPARE(r.inclusions, QStringList{"a.md"});
    }

    void incrementalMatchesFullAnalysis() {
        DocumentWorker worker;
        quint64 revision = 0;
        auto check = [&](const QString &text, int partial = -1) {
            const auto r = worker.analyze(++revision, text, true);
            const auto full = DocumentWorker().analyze(revision, text, true);
            if (partial >= 0)
                QCOMPARE(r.incremental, bool(partial));
            QCOMPARE(r.words, full.words);
            QCOMPARE(r.characters, full.characters);
            QCOMPARE(r.dependencies, full.dependencies);
            QCOMPARE(r.inclusions, full.inclusions);
            QCOMPARE(r.blocks.size(), full.blocks.size());
            for (int i = 0; i < full.blocks.size(); ++i) {
                QCOMPARE(r.blocks[i].kind, full.blocks[i].kind);
                QCOMPARE(r.blocks[i].source, full.blocks[i].source);
                QCOMPARE(r.blocks[i].start, full.blocks[i].start);
                QCOMPARE(r.blocks[i].tokens.size(), full.blocks[i].tokens.size());
            }
            QCOMPARE(r.page.size(), full.page.size());
            for (int i = 0; i < full.page.size(); ++i) {
                QCOMPARE(r.page[i].start, full.page[i].start);
                QCOMPARE(r.page[i].html, full.page[i].html);
            }
        };
        check("# Título\n\nCafé\n\nFim", 0);
        check("# Título\n\nCafé **🇧🇷** 👩‍💻 水\n\nFim", 1);
        check("# Títulos\n\nCafé **🇧🇷** 👩‍💻 水\n\nFim", 1);
        check("# Títulos\n\nCafé **🇧🇷** 👩‍💻 水\n\nFim!\n", 0);
        check("A\nB\r\nC\n");
        check("A\nB\nC\n", 0);
        check("A\nBC\n", 0);
        check("A\n\nB\n", 0);
        check("A\n\nB", 0);
        check("~~~\n\nTexto\n\n~~~");
        check("~~~\n\nTextos\n\n~~~", 0);
        check("- Item\n- Outro\n\n[link][id]\n\n[id]: /um");
        check("- Item\n- Outro\n\n[link][id]\n\n[id]: /dois", 0);
        check("- Itens\n- Outro\n\n[link][id]\n\n[id]: /dois", 0);
        check("| A | B |\n|---|---|\n| c | d |");
        check("| A | B |\n|---|---|\n| cc | d |", 0);
        check("");
        QRandomGenerator random(741);
        const QStringList parts{"abc", "\n", "\r\n", "é", "́", "👨‍👦", "水", "\n\n", "**", "- ", "~~~", "/a.md"};
        QStringList chunks;
        for (int i = 0; i < 300 && !QTest::currentTestFailed(); ++i) {
            if (!chunks.isEmpty() && random.bounded(3) == 0)
                chunks.removeAt(random.bounded(int(chunks.size())));
            else
                chunks.insert(random.bounded(int(chunks.size()) + 1), parts.at(random.bounded(int(parts.size()))));
            check(chunks.join(""));
        }
    }

    void dependenciesInvalidateProseCache() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile child(dir.filePath("child.md"));
        QVERIFY(child.open(QIODevice::WriteOnly));
        child.write("Antigo");
        child.close();
        DocumentWorker worker;
        const auto file = dir.filePath("main.md");
        QFile owner(file);
        QVERIFY(owner.open(QIODevice::WriteOnly));
        owner.close();
        const auto first = worker.analyze(1, "A\n\n/child.md", true, file);
        QVERIFY(!first.dependencies.isEmpty());
        QVERIFY(child.open(QIODevice::WriteOnly | QIODevice::Truncate));
        child.write("Novo texto");
        child.close();
        const auto next = worker.analyze(2, "Ab\n\n/child.md", true, file);
        QVERIFY(!next.incremental);
        QVERIFY(!next.page.isEmpty() && next.page.last().html.contains("Novo texto"));
        worker.analyze(3, "Ab", false, file);
        QVERIFY(!worker.analyze(4, "Abc", true, file).incremental);
        QVERIFY(!worker.analyze(5, "Abcd", true, dir.filePath("other.md")).incremental);
    }

    void previewDuringContinuousTyping() {
        DocumentSession session;
        session.configurePreview(true, {});
        QTRY_COMPARE(session.latest().revision, session.revision());
        QSignalSpy published(&session, &DocumentSession::ready);
        QString text;
        for (int i = 0; i < 25; ++i) {
            text += 'a';
            session.submit(text);
            QTest::qWait(20);
        }
        QVERIFY(!published.isEmpty());
        QTRY_COMPARE(session.latest().revision, session.revision());
        QCOMPARE(session.latest().blocks.first().source, text);
        QVERIFY(session.latest().rendered);
    }

    void newestWins() {
        DocumentSession session;
        QSignalSpy published(&session, &DocumentSession::ready);
        session.submit("A", true);
        session.submit("B", true);
        session.submit("C D", true);
        QTRY_COMPARE(published.count(), 1);
        QCOMPARE(published.first().first().toULongLong(), quint64(3));
        QCOMPARE(session.latest().words, 2);
        QCOMPARE(session.latest().characters, 3);
        QCOMPARE(session.latest().blocks.first().source, "C D");
    }

    void plansAreAtomic() {
        QTextDocument doc(QStringLiteral("🙂abc"));
        EditPlan plan;
        plan.replace(5, 5, "**");
        plan.replace(2, 2, "**");
        QCOMPARE(plan.map(3), 5);
        QCOMPARE(plan.apply(&doc, {2, 3}), QPoint(4, 5));
        QCOMPARE(doc.toPlainText(), QStringLiteral("🙂**abc**"));
        doc.undo();
        QCOMPARE(doc.toPlainText(), QStringLiteral("🙂abc"));
        EditPlan overlap;
        overlap.replace(2, 4, "X");
        overlap.replace(3, 5, "Y");
        QCOMPARE(overlap.apply(&doc, {}), QPoint(-1, -1));
        EditPlan invalid;
        invalid.replace(1, 2, "X");
        QCOMPARE(invalid.apply(&doc, {}), QPoint(-1, -1));
        QCOMPARE(doc.toPlainText(), QStringLiteral("🙂abc"));
    }

    void timersRespectCompositionAndCeiling() {
        AutoSaveController timers(60, 140, 25);
        QSignalSpy due(&timers, &AutoSaveController::due);
        timers.setComposing(true);
        timers.schedule();
        QTest::qWait(100);
        QVERIFY(timers.isActive());
        QVERIFY(due.isEmpty());
        timers.setComposing(false);
        QTRY_COMPARE_WITH_TIMEOUT(due.size(), 1, 300);
        QVERIFY(!timers.isActive());
        QElapsedTimer elapsed;
        elapsed.start();
        while (elapsed.elapsed() < 250 && due.size() < 2) {
            timers.schedule();
            QTest::qWait(12);
        }
        QCOMPARE(due.size(), 2);
        QVERIFY(elapsed.elapsed() >= 140);
        timers.schedule();
        timers.stop();
        QTest::qWait(80);
        QCOMPARE(due.size(), 2);
    }

    void cursorPersistence() {
        QTemporaryDir dir;
        const QString path = dir.filePath("um café.md");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("abcdefghij");
        f.close();
        CursorStore::write(path, 8);
        QCOMPARE(CursorStore::read(path, 10), 8);
        QCOMPARE(CursorStore::read(path, 3), 3);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), "abcdefghij");
    }

    void tablesRetainEscapes() {
        const QString table = "|Name|Value|\n|---|:---:|\n|Z|A\\|B|\n|A|`a|b`|";
        const auto padded = applyTable(table, "padded", 2);
        QVERIFY(padded.contains("A\\|B"));
        QVERIFY(padded.contains("`a|b`"));
        QCOMPARE(applyTable(padded, "compact", 2), table);
        const auto asc = applyTable(table, "ascending", 2);
        QVERIFY(asc.contains("|A|`a|b`|\n|Z|A\\|B|"));
        QCOMPARE(applyTable(asc, "descending", 2), table);
        const auto right = applyTable(table, "right", 2);
        QVERIFY(right.contains("|---:|:---:|"));
        QCOMPARE(applyTable(applyTable(table, "after", 2), "deleteColumn", 6), table);
        QCOMPARE(applyTable(applyTable(table, "moveRight", 2), "moveLeft", 8), table);
        QCOMPARE(applyTable(applyTable(table, "below", 2), "deleteRow", table.indexOf("|Z|") + 1), table);
        const auto joined = applyTable(table, "merge", table.indexOf('Z'));
        QVERIFY(joined.contains("Z<br>A\\|B"));
        QCOMPARE(applyTable(joined, "split", joined.indexOf('Z')), table);
        const auto transpose = applyTable(table, "transpose", 2);
        QVERIFY(transpose.contains("|Name|Z|A|"));
        QVERIFY(transpose.contains("|Value|A\\|B|`a|b`|"));
        QVERIFY(applyTable("not | a table\nhello", "compact", 0).isEmpty());
    }

    void multilineCommandsAndSnippets() {
        QTextDocument doc("alpha\nbeta");
        MarkdownEditEngine engine;
        engine.attach(&doc);
        engine.edit("heading", "2", 0, 10);
        QCOMPARE(doc.toPlainText(), "## alpha\n## beta");
        doc.undo();
        QCOMPARE(doc.toPlainText(), "alpha\nbeta");
        const auto sel = engine.edit("alert", "TIP", 0, 10);
        QCOMPARE(doc.toPlainText(), "> [!TIP]\n> alpha\n> beta");
        engine.edit("alert", "TIP", sel.x(), sel.y());
        QCOMPARE(doc.toPlainText(), "alpha\nbeta");
        doc.setPlainText(" test ");
        engine.edit("wrap", "[[", 0, 6);
        QCOMPARE(doc.toPlainText(), " [[test]] ");
        doc.setPlainText(";data");
        engine.edit("space", "", 5, 5);
        QCOMPARE(doc.toPlainText(), QDate::currentDate().toString(Qt::ISODate));
        doc.setPlainText("**word**");
        engine.edit("paste", " abc ", 2, 6);
        QCOMPARE(doc.toPlainText(), "**abc**");
    }
};

QTEST_MAIN(EditingTests)
#include "editing_tests.moc"
