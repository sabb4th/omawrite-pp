#include "backend.h"
#include <QApplication>
#include <QFontDatabase>
#include <QInputMethodEvent>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QtTest>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

class PreviewTests : public QObject {
    Q_OBJECT
    QTemporaryDir home;

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        QStandardPaths::setTestModeEnabled(true);
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        QCoreApplication::setOrganizationName("OmawriteTest");
        QQuickStyle::setStyle("Material");
        for (const auto &face : {"Regular", "Bold"}) {
            const auto font = QString("../fonts/IBMPlexMono-%1.ttf").arg(face);
            QVERIFY(QFontDatabase::addApplicationFont(QFINDTESTDATA(qPrintable(font))) >= 0);
        }
    }

    void cleanup() {
        QSettings().clear();
    }

    void safeBlocks() {
        const auto text = QString::fromUtf8("🙂 café\n\n# Título\n\n**Bold**\n\n<script>alert(1)</script>\n\n"
            "![remote](https://example.org/missing.png)\n\n$x^2$\n\n```c\nint x = 42;\n```");
        const auto pieces = PreviewBuilder::render(text, {});
        QCOMPARE(pieces.size(), 7);
        QCOMPARE(pieces[1].start, text.indexOf('#'));
        QCOMPARE(pieces[2].html, QString("<p><strong>Bold</strong></p>"));
        QVERIFY(!pieces[3].html.contains("<script>"));
        QVERIFY(!pieces[4].html.contains("<img"));
        QVERIFY(pieces[5].html.contains("class=\"math\""));
        QVERIFY(pieces[6].html.contains("42"));
        if (QFile::exists("/usr/lib/libtree-sitter-c.so"))
            QVERIFY(pieces[6].html.contains("tok-literal"));
    }

    void revisions() {
        PreviewModel model;
        model.publish({{0,"A"},{2,"B"},{4,"C"}});
        model.publish({{0,"A"},{2,"Hi"},{5,"C"}});
        const auto delta = QJsonDocument::fromJson(model.packet(1).toUtf8()).object();
        QCOMPARE(delta["start"].toInt(), 1);
        QCOMPARE(delta["removed"].toInt(), 1);
        QCOMPARE(delta["html"].toArray().size(), 1);
        QCOMPARE(model.indexAt(5), 2);
        model.publish({{0,"D"},{2,"Hi"},{5,"C"}});
        const auto reset = QJsonDocument::fromJson(model.packet(1).toUtf8()).object();
        QCOMPARE(reset["base"].toInt(), -1);
        QCOMPARE(reset["html"].toArray().size(), 3);
    }

    void pageGeometry() {
        QJSEngine js;
        auto evaluate = [&](const QString &code) {
            auto result = js.evaluate(code);
            if (result.isError())
                QTest::qFail(qPrintable(result.toString() + " " + result.property("stack").toString()),
                             __FILE__, __LINE__);
            return result;
        };
        for (const auto &path : {QFINDTESTDATA("preview_dom.js"), QString(":/preview/page.js")}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            evaluate(QString::fromUtf8(file.readAll()));
            if (QTest::currentTestFailed()) return;
        }
        // An image above section 40 grows after the first layout.
        evaluate("paperView.apply({base:-1, start:0, revision:1, html:Array(100).fill('line')});"
                 "scrollTo(0, 32 + 40 * 50 + 7); paper.children[10].height += 208;"
                 "events.load({target:{tagName:'IMG'}}); frame()");
        QCOMPARE(evaluate("scrollY").toInt(), 32 + 40 * 50 + 7 + 208);
        // A late editor reply must not override a new gesture in the preview.
        evaluate("var sample = paperView.sample(40, 1); events.wheel(); scrollTo(0, 700);"
                 "paperView.seek(2000, 1, sample.gesture)");
        QCOMPARE(evaluate("scrollY").toInt(), 700);
        evaluate("paperView.seek(2000, 1, paperView.sample(40,1).gesture)");
        QCOMPARE(evaluate("scrollY").toInt(), 2000);
        QVERIFY(evaluate("paperView.sample(-1, 1) === null").toBool());
        evaluate("paperView.seek(0, 0, paperView.sample(40,1).gesture)");
        QCOMPARE(evaluate("scrollY").toInt(), 2000);

        // A large image outside the virtual window must not distort the
        // estimated range. Reaching the end remeasures the last window.
        evaluate(R"JS(
            paperView.apply({base:-1, start:0, revision:2, html:[]});
            scrollTo(0, 0);
            var blocks = Array(5001).fill("line");
            blocks[3000] = '<img src="data:image/png;base64,' + 'A'.repeat(2000000) + '">';
            paperView.apply({base:-1, start:0, revision:3, html:blocks});
            var end = paperView.sample(5000, 3);
        )JS");
        QVERIFY(evaluate("end.max > 150000 && end.max < 260000").toBool());
        evaluate("paperView.seek(end.max, 3, end.gesture)");
        QVERIFY(evaluate("paperView.info().end === 5001 && paperView.info().displayed < 250").toBool());
        QVERIFY(evaluate("Math.abs(scrollY - paperView.sample(5000, 3).max) <= 1").toBool());
        evaluate("paperView.seek(0, 3, end.gesture)");
        QCOMPARE(evaluate("scrollY").toInt(), 0);
        evaluate("scrollTo(0, 1200); reads = 0; var held = paper.children[2];"
                 "held.height += 27;"
                 "paperView.apply({base:3, revision:4, start:2, removed:1, html:['new']})");
        QCOMPARE(evaluate("reads").toInt(), 1);
        QCOMPARE(evaluate("scrollY").toInt(), 1227);
        QVERIFY(evaluate("held === paper.children[2] && held.childNodes[0].data === 'new'").toBool());
        QCOMPARE(evaluate("paperView.sample(3,4).points[3][1]").toInt(), 32 + 3 * 50 + 27);
        // A different node structure requires replacement at the same index.
        evaluate("held.childNodes = []; var following = held.nextSibling;"
                 "paperView.apply({base:4, revision:5, start:2, removed:1, html:['other']})");
        QVERIFY(evaluate("!held.isConnected && following === paper.children[3]").toBool());
        QCOMPARE(evaluate("scrollY").toInt(), 1200);
        evaluate("applyPage({base:5, revision:6, start:5001, removed:0, html:[]})");
        QVERIFY(evaluate("ack.revision === 6 && ack.elapsed === 1").toBool());
        evaluate("applyPage({base:5, revision:7, start:2, removed:1, html:['stale']})");
        QVERIFY(evaluate("ack.revision === -1 && paperView.info().revision === 6").toBool());
        QCOMPARE(evaluate("reads").toInt(), 2);
    }

    void inlineImageDependencies() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir().mkpath(dir.filePath("notes")));
        const auto owner = dir.filePath("notes/root.md");
        QVERIFY(QFile(owner).open(QIODevice::WriteOnly));
        QVERIFY(QFile::link(dir.path(), dir.filePath("notes/escape")));
        const QString source = "![](https://example.org/a.png) ![](/tmp/a.png) ![](../b.png) "
                               "![](escape/outside.png) `![](ignored.png)`\n\n"
                               "![Map][a] ![](chart.png)\n\n[a]: chart.png";
        QStringList files;
        PreviewBuilder::render(source, owner, &files);
        QCOMPARE(files, QStringList{dir.filePath("notes/chart.png")});
    }

    void viewChangesKeepEditorState_data() {
        QTest::addColumn<bool>("customFont");
        QTest::newRow("mono") << false;
        QTest::newRow("custom") << true;
    }

    void viewChangesKeepEditorState() {
        QFETCH(bool, customFont);
        Backend backend;
        backend.setProfile(0);
        if (customFont) {
            const auto fonts = backend.availableFonts();
            QVERIFY(!fonts.isEmpty());
            backend.setEditorFont(fonts.last());
        }
        const auto family = backend.editorFont();
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        auto *editor = window->findChild<QQuickItem *>("sourceEditor");
        auto *divider = window->findChild<QQuickItem *>("previewDivider");
        QVERIFY(editor && divider);
        editor->forceActiveFocus();
        const QString original = "Porto";
        editor->setProperty("text", original);
        editor->setProperty("cursorPosition", int(original.size()));
        window->setProperty("previewFace", "Quattro");
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier);
        auto *pane = window->findChild<QQuickItem *>("previewPane");
        QVERIFY(pane);
        QTRY_VERIFY_WITH_TIMEOUT(pane->property("current").toBool() && backend.preview()->count(), 12000);
        const int revision = backend.preview()->revision();
        QTest::keyClick(window, 's');
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(editor->property("selectedText").toString(), "Portos");
        const auto center = divider->mapToScene(divider->boundingRect().center()).toPoint();
        const auto width = pane->width();
        QTest::mousePress(window, Qt::LeftButton, {}, center);
        QTest::mouseMove(window, center - QPoint(64, 0));
        QTest::mouseRelease(window, Qt::LeftButton, {}, center - QPoint(64, 0));
        QVERIFY(pane->width() > width);
        window->setProperty("previewFace", "Serif");
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(window->property("previewMode").toInt(), 2);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview()->revision() > revision && pane->property("current").toBool(), 12000);
        QCOMPARE(pane->property("face").toString(), "Serif");
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(window->property("previewMode").toInt(), 1);
        QCOMPARE(pane->width(), width + 64);
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier);
        QTRY_VERIFY(editor->hasActiveFocus());
        QCOMPARE(editor->property("font").value<QFont>().family(), family);
        QCOMPARE(editor->property("selectedText").toString(), "Portos");
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(backend.documentText(), original);
    }

    void headingInContext_data() {
        QTest::addColumn<bool>("longNote");
        QTest::addColumn<double>("fraction");
        QTest::addColumn<bool>("focus");
        QTest::addColumn<bool>("typewriter");
        QTest::newRow("short") << false << 0.0 << false << false;
        QTest::newRow("short-split") << false << 0.5 << false << false;
        QTest::newRow("long") << true << 0.0 << false << false;
        QTest::newRow("long-split") << true << 0.5 << false << false;
        QTest::newRow("narrow-split") << true << 0.4 << false << false;
        QTest::newRow("focus") << true << 0.5 << true << false;
        QTest::newRow("typewriter") << true << 0.5 << false << true;
        QTest::newRow("both") << true << 0.5 << true << true;
    }

    void headingInContext() {
        QFETCH(bool, longNote);
        QFETCH(double, fraction);
        QFETCH(bool, focus);
        QFETCH(bool, typewriter);
        const bool split = fraction > 0;
        if (split)
            QSettings().setValue("writing/split", fraction);
        Backend backend;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(1080, 720);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *editor = window->findChild<QQuickItem *>("sourceEditor");
        auto *viewport = window->findChild<QQuickItem *>("editorScroll");
        auto *caret = window->findChild<QQuickItem *>("writingCaret");
        auto *header = window->findChild<QQuickItem *>("headerBar");
        auto *footer = window->findChild<QQuickItem *>("statusBar");
        QVERIFY(editor && viewport && caret && header && footer);
        window->setProperty("focusMode", focus ? 1 : 0);
        window->setProperty("typewriter", typewriter);
        editor->forceActiveFocus();
        QString note;
        const int middle = longNote ? 2500 : 1;
        int start = 0;
        for (int i = 1; i <= 2 * middle + 1; ++i) {
            note += QStringLiteral("Parágrafo %1.\n\n").arg(i);
            if (i == middle) {
                start = note.size();
                note += "\n\n";
            }
        }
        editor->setProperty("text", note);
        editor->setProperty("cursorPosition", start);
        if (split)
            QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier);
        auto *pane = window->findChild<QQuickItem *>("previewPane");
        QCOMPARE(bool(pane), split);
        if (split)
            QCOMPARE(pane->width(), qRound(window->width() * (1 - fraction)));
        const auto current = [&] {
            return backend.session().latest().revision == backend.session().revision()
                && (!split || (pane->property("current").toBool() && backend.preview()->count() > 0));
        };
        QTRY_VERIFY_WITH_TIMEOUT(current(), 12000);
        auto *loader = window->findChild<QQuickItem *>("previewLoader");
        QVERIFY(loader);
        QTRY_COMPARE(loader->opacity(), split ? 1.0 : 0.0);
        QSignalSpy reveals(loader, &QQuickItem::opacityChanged);
        const auto point = [&](int pos) {
            QRectF rect;
            QMetaObject::invokeMethod(editor, "positionToRectangle", Q_RETURN_ARG(QRectF, rect), Q_ARG(int, pos));
            return editor->mapToScene(rect.topLeft());
        };
        const auto scroll = [&] { return viewport->property("contentY").toReal(); };
        const auto origin = point(start);
        const auto initialScroll = scroll();
        QVERIFY(viewport->contains(viewport->mapFromScene(origin)));
        const QString title = QStringLiteral("Uma manhã no cais");
        QSignalSpy frames(window, &QQuickWindow::frameSwapped);
        const auto stable = [&](int prefix) {
            const auto body = point(start + prefix) - origin;
            const auto delta = caret->mapToScene({}) - point(editor->property("cursorPosition").toInt());
            QVERIFY(qAbs(body.x()) <= 1 && qAbs(body.y()) <= 1);
            QVERIFY(qAbs(delta.x()) <= 1 && qAbs(delta.y()) <= 1);
            QVERIFY(qAbs(scroll() - initialScroll) <= 1);
            QCOMPARE(header->opacity(), 0.0);
            QCOMPARE(footer->opacity(), 0.0);
        };
        for (int level = 1; level <= 3; ++level) {
            const QString marker = QString(level, '#') + ' ';
            for (QChar ch : marker)
                QTest::keyClick(window, ch.toLatin1());
            QTRY_COMPARE(header->opacity(), 0.0);
            QTRY_COMPARE(footer->opacity(), 0.0);
            for (QChar ch : title) {
                if (ch == u'ã') {
                    QInputMethodEvent preedit("~", {});
                    QCoreApplication::sendEvent(window, &preedit);
                    QInputMethodEvent commit;
                    commit.setCommitString(QString(ch));
                    QCoreApplication::sendEvent(window, &commit);
                } else {
                    QKeyEvent press(QEvent::KeyPress, ch.toUpper().unicode(), Qt::NoModifier, QString(ch));
                    QCoreApplication::sendEvent(window, &press);
                }
                stable(marker.size());
                window->update();
                QVERIFY(frames.wait(1000));
                stable(marker.size());
            }
            QCOMPARE(backend.documentText(), QString(note).insert(start, marker + title));
            QTRY_VERIFY_WITH_TIMEOUT(current(), 12000);
            stable(marker.size());
            QTest::keyClick(window, Qt::Key_Home);
            for (int i = 0; i < marker.size(); ++i)
                QTest::keyClick(window, Qt::Key_Right, Qt::ShiftModifier);
            QTest::keyClick(window, Qt::Key_Delete);
            QCOMPARE(backend.documentText(), QString(note).insert(start, title));
            stable(0);
            for (QChar ch : marker)
                QTest::keyClick(window, ch.toLatin1());
            stable(marker.size());
            QTest::keyClick(window, Qt::Key_Home);
            QTest::keyClick(window, Qt::Key_End, Qt::ShiftModifier);
            QTest::keyClick(window, Qt::Key_Delete);
            QCOMPARE(backend.documentText(), note);
        }
        QCOMPARE(reveals.size(), 0);
    }

    void liveWindow() {
        Backend backend;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        auto *source = window->findChild<QQuickItem *>("sourceEditor");
        auto *viewport = window->findChild<QQuickItem *>("editorScroll");
        QVERIFY(source && viewport);
        source->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
        auto *family = window->findChild<QQuickItem *>("familyButton");
        QVERIFY(family);
        QTRY_VERIFY(family->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          family->mapToScene(family->boundingRect().center()).toPoint());
        auto *filter = window->findChild<QQuickItem *>("fontFilter");
        QVERIFY(filter);
        QTRY_VERIFY(filter->hasActiveFocus());
        const auto name = backend.availableFonts().last();
        filter->setProperty("text", name);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.editorFont(), name);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(source->hasActiveFocus());

        source->setProperty("text", "# One\n\n$x^2$\n\nHello");
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier);
        QTRY_COMPARE(window->property("previewMode").toInt(), 1);
        QTRY_VERIFY(window->findChild<QObject *>("previewWeb"));
        auto *web = window->findChild<QObject *>("previewWeb");
        auto *pane = window->findChild<QObject *>("previewPane");
        QVERIFY(pane);
        QTRY_VERIFY_WITH_TIMEOUT(pane->property("current").toBool() && backend.preview()->count() == 3, 12000);

        auto check = [&](const QString &script, const QString &expected) {
            backend.setStatus("waiting");
            QQmlExpression expression(qmlContext(web), web,
                "runJavaScript(" + QString::fromUtf8(QJsonDocument(QJsonArray{script}).toJson(QJsonDocument::Compact))
                + "[0], function(v) { backend.setStatus(String(v)); })");
            expression.evaluate();
            QVERIFY2(!expression.hasError(), qPrintable(expression.error().toString()));
            QTRY_COMPARE(backend.status(), expected);
        };
        check("!!document.querySelector('.katex')", "true");
        check("!!(window.savedHeading=document.querySelector('h1'))", "true");
        int rev = backend.preview()->revision();
        source->setProperty("text", "# Two\n\n$x^2$\n\nHello");
        QTRY_VERIFY(backend.preview()->revision() > rev && pane->property("current").toBool());
        check("savedHeading === document.querySelector('h1') && savedHeading.textContent === 'Two'", "true");
        rev = backend.preview()->revision();
        source->setProperty("text", QString("A short paragraph.\n\n").repeated(5001));
        source->setProperty("cursorPosition", 0);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview()->revision() > rev && pane->property("current").toBool(), 12000);
        check("paperView.info().windowed && paperView.info().displayed < 250", "true");
        viewport->setProperty("contentY", viewport->property("contentHeight").toDouble()/2);
        QTRY_VERIFY_WITH_TIMEOUT(web->property("scrollPosition").toPointF().y() > 10000, 4000);
        QTest::qWait(200);
        check("dispatchEvent(new Event('wheel')); scrollTo(0,0); scrollY", "0");
        QTRY_VERIFY(viewport->property("contentY").toReal() < 2);
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(window->property("previewMode").toInt(), 2);
        QVERIFY(!viewport->isVisible());
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier);
        QTRY_COMPARE(window->property("previewMode").toInt(), 0);
        QTRY_VERIFY(source->hasActiveFocus());
        source->setProperty("text", "# Print\n\nFirst page.");
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier | Qt::AltModifier);
        auto *proof = window->findChild<QQuickItem *>("pdfPreviewButton");
        QVERIFY(proof);
        QTRY_VERIFY(proof->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          proof->mapToScene(proof->boundingRect().center()).toPoint());
        QTRY_VERIFY(window->findChild<QObject *>("pdfProof"));
        auto *dialog = window->findChild<QObject *>("pdfProof");
        QTRY_VERIFY(dialog->property("opened").toBool());
        QTRY_COMPARE(dialog->property("pageCount").toInt(), 1);
        auto *view = window->findChild<QObject *>("proofView");
        QVERIFY(view);
        QTRY_COMPARE(view->property("currentPage").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->findChild<QObject *>("pdfProof"));
    }
};

int main(int argc, char *argv[]) {
    QtWebEngineQuick::initialize();
    QApplication app(argc, argv);
    PreviewTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "preview_tests.moc"
