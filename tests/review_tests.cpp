#include "backend.h"
#include "markdownhighlighter.h"
#include "reviewcontroller.h"

#include <QClipboard>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QtTest>

namespace {
using Review = ReviewController;
bool write(const QString &path, const QByteArray &data) {
    QSaveFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QFile::WriteOnly)
        && file.write(data) == data.size() && file.commit();
}

QStringList words(Review &review, const QTextDocument &doc, Review::Kind tag) {
    QStringList list;
    for (auto block = doc.begin(); block.isValid(); block = block.next()) {
        for (const auto &match : review.marks(block, block.text()))
            if (match.kind == tag) list << block.text().mid(match.start, match.length);
    }
    return list;
}
}

class ReviewTests : public QObject {
    Q_OBJECT
    QTemporaryDir home;

    QString path(const QString &name) const {
        return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/" + name;
    }

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        QStandardPaths::setTestModeEnabled(true);
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        qputenv("XDG_DATA_HOME", home.path().toUtf8());
        QCoreApplication::setOrganizationName("OmawriteTest");
        QCoreApplication::setApplicationName("ReviewTests");
        QQuickStyle::setStyle("Material");
        const QString prefix = home.filePath(".local/share/hunspell/zz_TEST");
        QVERIFY(write(prefix + ".aff", "SET UTF-8\nTRY abcdefghijklmnopqrstuvwxyz\n"));
        QVERIFY(write(prefix + ".dic", "3\ncasa\ncafé\ntexto\n"));
    }

    void languageLayers() {
        const QString text = QString::fromUtf8(
            "🙂 A casa bonita e o gato correm rapidamente. Basicamente, foi escrito.\n"
            "Na verdade, [livro](https://casa/livro) e `casa basicamente`.");
        QTextDocument doc(text);
        Review review;
        review.attach(&doc);
        QVERIFY(!review.active());
        review.setSyntax(true);
        review.setStyle(true);
        QCOMPARE(words(review, doc, Review::Noun), (QStringList{"casa", "gato", "verdade", "livro"}));
        QVERIFY(words(review, doc, Review::Verb).contains("correm"));
        QCOMPARE(words(review, doc, Review::Adverb), (QStringList{"rapidamente", "Basicamente"}));
        QCOMPARE(words(review, doc, Review::Adjective), QStringList{"bonita"});
        QCOMPARE(words(review, doc, Review::Conjunction), (QStringList{"e", "e"}));
        QCOMPARE(words(review, doc, Review::Style),
                 (QStringList{"Basicamente", "foi escrito", "Na verdade"}));
        QVERIFY(words(review, doc, Review::AI).isEmpty());
        QCOMPARE(doc.toPlainText(), text);
    }

    void reviewPreservesMarkdownAndSkipsFences() {
        const QString text = "**casa**\n```\ncasa\n```";
        QTextDocument doc(text);
        Review review;
        review.attach(&doc);
        doc.clearUndoRedoStacks();
        MarkdownHighlighter highlighter(&doc);
        highlighter.setReview(&review);
        review.setSyntax(true);
        const auto ranges = doc.begin().layout()->formats();
        bool boldAndBlue = false;
        for (const auto &r : ranges) {
            if (r.start <= 2 && r.start + r.length > 2)
                boldAndBlue = r.format.fontWeight() == QFont::Bold
                    && r.format.foreground().color() == QColor("#93c5fd");
        }
        QVERIFY(boldAndBlue);
        for (const auto &r : doc.findBlockByNumber(2).layout()->formats())
            QVERIFY(r.format.foreground().color() != QColor("#93c5fd"));
        QCOMPARE(doc.toPlainText(), text);
        QVERIFY(!doc.isUndoAvailable());
    }

    void customRulesAndShortcutReload() {
        Review review;
        QTextDocument doc("O bonde segue por aí.");
        review.attach(&doc);
        review.setSyntax(true);
        review.setStyle(true);
        QVERIFY(write(path("review.json"), R"({"classes":{"bonde":"noun"},"style":["por aí"]})"));
        QVERIFY(write(path("shortcuts.json"), R"({"syntax":"Ctrl+Alt+Y","style":"Ctrl+S","focus":"Ctrl+Alt+E"})"));
        QTRY_COMPARE(words(review, doc, Review::Style), QStringList{"por aí"});
        QCOMPARE(words(review, doc, Review::Noun), QStringList{"bonde"});
        QTRY_COMPARE(review.shortcuts().value("syntax").toString(), QString("Ctrl+Alt+Y"));
        QCOMPARE(review.shortcuts().size(), 1);
        QVERIFY(write(path("review.json"), "{}"));
        QTRY_VERIFY(words(review, doc, Review::Noun).isEmpty());
        QVERIFY(words(review, doc, Review::Style).isEmpty());
    }

    void localDictionary() {
        Review review;
        QTextDocument doc("casa cassa café");
        review.attach(&doc);
        QVERIFY(review.languages().contains("zz_TEST"));
        review.setLanguage("zz_TEST");
        QVERIFY(review.spelling());
        QCOMPARE(words(review, doc, Review::Typo), QStringList{"cassa"});
        const auto result = review.suggestionsAt(6);
        QCOMPARE(result.value("start").toInt(), 5);
        QCOMPARE(result.value("end").toInt(), 10);
        QVERIFY(result.value("words").toStringList().contains("casa"));
        review.ignoreWord("Cassa");
        QVERIFY(words(review, doc, Review::Typo).isEmpty());
        QVERIFY(review.suggestionsAt(6).isEmpty());
    }

    void authorshipMovesAndUndoes() {
        QTextDocument doc("🙂 café texto");
        Review review;
        review.attach(&doc);
        QVERIFY(!review.mark(1, 4, Review::AI));
        QVERIFY(review.mark(3, 7, Review::AI));
        QCOMPARE(words(review, doc, Review::AI), QStringList{"café"});
        QVERIFY(!review.authorshipStats().isEmpty());
        QTextCursor(&doc).insertText("nota ");
        QCOMPARE(words(review, doc, Review::AI), QStringList{"café"});
        doc.undo();
        doc.undo();
        QVERIFY(words(review, doc, Review::AI).isEmpty());
        doc.redo();
        QCOMPARE(words(review, doc, Review::AI), QStringList{"café"});
        QVERIFY(review.mark(3, 7, Review::Unknown));
        QVERIFY(words(review, doc, Review::AI).isEmpty());
    }

    void metadataRequiresMatchingText() {
        const auto file = QUrl::fromLocalFile(home.filePath("note.md"));
        const QString text("Hello world");
        QTextDocument doc(text);
        Review review;
        review.attach(&doc);
        review.restore(file);
        QVERIFY(review.mark(0, 5, Review::Human));
        QVERIFY(review.mark(6, 11, Review::Reference));
        review.save(file);
        QTextDocument same(text), changed("Other words");
        review.attach(&same);
        same.setUndoRedoEnabled(false);
        review.restore(file);
        same.setUndoRedoEnabled(true);
        QCOMPARE(words(review, same, Review::Reference), QStringList{"world"});
        QCOMPARE(words(review, same, Review::Human), QStringList{"Hello"});
        QVERIFY(!same.isUndoAvailable());
        review.attach(&changed);
        review.restore(file);
        QVERIFY(words(review, changed, Review::Human).isEmpty());
        QVERIFY(review.authorshipStats().isEmpty());
    }

    void explicitPaste() {
        QTextDocument doc("Before");
        Review review;
        review.attach(&doc);
        QGuiApplication::clipboard()->setText("After");
        QCOMPARE(review.pasteAs(0, 6, Review::Reference), 5);
        QCOMPARE(words(review, doc, Review::Reference), QStringList{"After"});
        doc.undo();
        QCOMPARE(doc.toPlainText(), QString("Before"));
        QVERIFY(words(review, doc, Review::Reference).isEmpty());
    }

    void commandKeyboard() {
        Backend backend;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        auto *editor = window->findChild<QQuickItem *>("sourceEditor");
        auto *search = window->findChild<QQuickItem *>("commandSearch");
        QVERIFY(editor && search);
        editor->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        // The command field must accept input even during its entrance.
        QTest::keyClick(window, 's');
        QCOMPARE(search->property("text").toString(), "s");
        search->setProperty("text", "syntax");
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(backend.review()->syntax());
        QTRY_VERIFY(editor->hasActiveFocus());
        QVERIFY(write(path("shortcuts.json"), R"({"style":"Ctrl+Alt+Y"})"));
        QTRY_COMPARE(backend.review()->shortcuts().value("style").toString(), QString("Ctrl+Alt+Y"));
        QTest::keyClick(window, Qt::Key_Y, Qt::ControlModifier | Qt::AltModifier);
        QTRY_VERIFY(backend.review()->style());
    }
};

QTEST_MAIN(ReviewTests)
#include "review_tests.moc"
