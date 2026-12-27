#include "backend.h"
#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickWindow>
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
