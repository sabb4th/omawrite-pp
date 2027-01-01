#include "backend.h"

#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QWheelEvent>
#include <QtTest>

class ScrollTests : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    std::unique_ptr<Backend> backend;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *window = nullptr;
    QQuickItem *editor = nullptr;
    QQuickItem *viewport = nullptr;
    QStringList warnings;

    double offset() const { return viewport->property("contentY").toDouble(); }
    double limit() const { return viewport->property("contentHeight").toDouble() - viewport->height(); }
    int cursor() const { return editor->property("cursorPosition").toInt(); }
    double caret() const {
        return editor->y() + editor->property("cursorRectangle").toRectF().center().y() - offset();
    }
    void wheel(int angle, int pixels = 0, Qt::KeyboardModifiers modifiers = {}) {
        const QPoint point = viewport->mapToScene(viewport->boundingRect().center()).toPoint();
        QWheelEvent event(point, window->mapToGlobal(point), QPoint(0, pixels), QPoint(0, angle),
                          Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
        static ulong stamp = 0;
        event.setTimestamp(++stamp);
        QCoreApplication::sendEvent(window, &event);
    }

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        QStandardPaths::setTestModeEnabled(true);
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        QCoreApplication::setOrganizationName("OmawriteTest");
        QCoreApplication::setApplicationName("ScrollTests");
        QQuickStyle::setStyle("Material");
    }

    void init() {
        backend = std::make_unique<Backend>();
        engine = std::make_unique<QQmlApplicationEngine>();
        connect(engine.get(), &QQmlEngine::warnings, this, [this](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings.append(error.toString());
        });
        engine->rootContext()->setContextProperty("backend", backend.get());
        engine->load(QUrl::fromLocalFile(QFINDTESTDATA("../src/Main.qml")));
        QVERIFY(!engine->rootObjects().isEmpty());
        window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        QVERIFY(window);
        window->resize(1080, 720);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        editor = window->findChild<QQuickItem *>("sourceEditor");
        viewport = window->findChild<QQuickItem *>("editorScroll");
        QVERIFY(editor && viewport);
        editor->setProperty("text", QStringLiteral("# Title\n\n- A list\nA short paragraph.\n").repeated(120));
        editor->setProperty("cursorPosition", 0);
        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());
        QTRY_VERIFY(limit() > 5000);
        QTest::qWait(160);
        QCOMPARE(offset(), 0.);
    }

    void cleanup() {
        engine.reset();
        backend.reset();
        QSettings().clear();
        const auto messages = warnings.join('\n');
        warnings.clear();
        QVERIFY2(messages.isEmpty(), qPrintable(messages));
    }

    void pageAndSelection_data() {
        QTest::addColumn<int>("windowHeight");
        // Vary the landing line. An empty line has a different leading
        // edge than the hanging marker on the first heading.
        QTest::newRow("regular") << 720;
        QTest::newRow("short") << 706;
        QTest::newRow("tall") << 738;
    }

    void pageAndSelection() {
        QFETCH(int, windowHeight);
        window->resize(1080, windowHeight);
        QTRY_COMPARE(viewport->height(), windowHeight - 2 * window->property("footerHeight").toInt());
        const double y = caret();
        QTest::keyClick(window, Qt::Key_PageDown, Qt::ShiftModifier);
        const double immediate = offset();
        QTest::qWait(70);
        const double middle = offset();
        QTest::qWait(400);
        qInfo() << "PageDown (px) 0/70/470ms" << immediate << middle << offset()
                << "viewport" << viewport->height();
        QVERIFY(offset() > viewport->height() * 0.8);
        QVERIFY(immediate < middle && middle < offset());
        QVERIFY(qAbs(caret() - y) <= 2.);
        QCOMPARE(editor->property("selectionStart").toInt(), 0);
        QCOMPARE(editor->property("selectionEnd").toInt(), cursor());
        QTest::keyClick(window, Qt::Key_PageUp);
        QTRY_COMPARE(offset(), 0.);
        QCOMPARE(cursor(), 0);
    }

    void outlineNavigation() {
        QString text;
        for (int i = 1; i <= 60; ++i)
            text += QString("## Porto %1\n\nTexto longo.\n\n").arg(i);
        editor->setProperty("text", text);
        editor->setProperty("cursorPosition", 0);
        QTest::keyClick(window, Qt::Key_E, Qt::ControlModifier);
        auto *tab = window->findChild<QQuickItem *>("libraryOutline");
        auto *field = window->findChild<QQuickItem *>("librarySearch");
        auto *panel = window->findChild<QQuickItem *>("libraryPanel");
        QVERIFY(tab && field && panel);
        QTRY_COMPARE(panel->opacity(), 1.0);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          tab->mapToScene(tab->boundingRect().center()).toPoint());
        const auto choose = [&](int n) {
            const auto title = QString("Porto %1").arg(n);
            field->forceActiveFocus();
            field->setProperty("text", title);
            QTest::keyClick(window, Qt::Key_Return);
            QCOMPARE(cursor(), text.indexOf("## " + title));
            QVERIFY(editor->hasActiveFocus());
        };
        choose(40);
        const double first = offset();
        QVERIFY(caret() > viewport->height());
        QTRY_VERIFY(offset() > first);
        QTRY_VERIFY(caret() > 0 && caret() < viewport->height() / 4);
        QTest::qWait(400);
        QVERIFY(offset() - first <= viewport->height() + 1);
        choose(20);
        wheel(0, -17);
        const double interrupted = offset();
        QTest::qWait(400);
        QCOMPARE(offset(), interrupted);
        window->setProperty("interfaceAnimations", false);
        choose(30);
        QVERIFY(caret() > 0 && caret() < viewport->height() / 4);
        window->setProperty("typewriter", true);
        choose(45);
        QVERIFY(qAbs(caret() - viewport->height() / 2) < 2);
        QCOMPARE(backend->documentText(), text);
    }

    void rapidWheelAndReversal() {
        for (int i = 0; i < 24; ++i) {
            wheel(-15);
            QTest::qWait(4);
        }
        const double during = offset();
        QTest::qWait(30);
        const double before = offset();
        wheel(120);
        QTest::qWait(75);
        const double after = offset();
        QTest::qWait(320);
        qInfo() << "24 wheel fractions then reverse (px)" << during << before << after << offset();
        QVERIFY(during > 10);
        QVERIFY(after < before);
        QVERIFY(offset() < after || qFuzzyIsNull(after));
        QCOMPARE(cursor(), 0);
    }

    void wheelAccumulates() {
        wheel(-120);
        QTest::qWait(60);
        const double early = offset();
        QTest::qWait(340);
        const double step = offset();
        qInfo() << "Wheel step (px) 60/400ms" << early << step;
        QVERIFY(early > 0 && early < step);
        for (int i = 0; i < 24; ++i)
            wheel(-15);
        QTRY_VERIFY(qAbs(offset() - 4 * step) < 1.);
        wheel(12000);
        QTRY_COMPARE(offset(), 0.);
        wheel(-120000);
        QTRY_VERIFY(qAbs(offset() - limit()) <= 1.);
        QTest::qWait(80);
        QVERIFY(offset() <= limit() + 0.5);
    }

    void touchpadTakesOver() {
        wheel(-120);
        QTest::qWait(55);
        const double y = offset();
        wheel(-120, -23);
        QCOMPARE(offset(), y + 23.);
        wheel(120, 7);
        QTest::qWait(300);
        QCOMPARE(offset(), y + 16.);
        // Rounding each delta at 125% would lose ten logical pixels.
        for (int i = 0; i < 50; ++i)
            wheel(-1, -1);
        QCOMPARE(offset(), y + 66.);
        const int size = window->property("editorFontPixelSize").toInt();
        wheel(120, 0, Qt::ControlModifier);
        QTRY_VERIFY(window->property("editorFontPixelSize").toInt() > size);
    }

    void keyboardTakesOver() {
        QTest::keyClick(window, Qt::Key_PageDown);
        QTest::keyClick(window, Qt::Key_PageDown);
        QTest::qWait(420);
        QVERIFY(offset() > 1.6 * viewport->height());
        QTest::keyClick(window, Qt::Key_PageUp);
        QTest::keyClick(window, Qt::Key_Home, Qt::ControlModifier);
        QTest::qWait(360);
        QCOMPARE(cursor(), 0);
        QCOMPARE(offset(), 0.);
        wheel(-480);
        QTest::qWait(80);
        QTest::keyClick(window, Qt::Key_X);
        QTest::qWait(360);
        QCOMPARE(cursor(), 1);
        QVERIFY(caret() > 0 && caret() < viewport->height());
    }

    void pageFromReadingPosition() {
        wheel(0, -2900);
        QCOMPARE(offset(), 2900.);
        QCOMPARE(cursor(), 0);
        QTest::keyClick(window, Qt::Key_PageDown);
        QTest::qWait(440);
        QVERIFY(offset() > 2900 + 0.8 * viewport->height());
        QVERIFY(caret() > 0 && caret() < viewport->height());
        QTest::keyClick(window, Qt::Key_Home, Qt::ControlModifier);
        QTRY_COMPARE(offset(), 0.);
        wheel(0, -800);
        // Home must work even when the cursor is already at position zero.
        QTest::keyClick(window, Qt::Key_Home, Qt::ControlModifier);
        QTRY_COMPARE(offset(), 0.);
    }

    void longDocument() {
        const QString text = QStringLiteral("# Heading\n\n- First\n- Next\nText.\n").repeated(1000);
        editor->setProperty("text", text);
        editor->setProperty("cursorPosition", 0);
        window->setProperty("focusMode", 2);
        QTRY_VERIFY_WITH_TIMEOUT(backend->session().latest().blocks.size() >= 5000, 8000);
        QCOMPARE(offset(), 0.);
        const auto meta = viewport->metaObject();
        const auto alignment = meta->property(meta->indexOfProperty("alignedAt"));
        QSignalSpy windows(viewport, alignment.notifySignal());
        const auto y = meta->property(meta->indexOfProperty("contentY"));
        QSignalSpy frames(viewport, y.notifySignal());
        wheel(-360);
        QTRY_VERIFY(offset() > 0.);
        QTest::qWait(400);
        qInfo() << "5001 lines, offsets and marker windows" << frames.size() << windows.size();
        QVERIFY(frames.size() > windows.size());
        QVERIFY(offset() > 300);
        QCOMPARE(cursor(), 0);
        QCOMPARE(backend->documentText(), text);
        wheel(-1200);
        QTest::qWait(45);
        editor->setProperty("text", QStringLiteral("One line"));
        QTest::qWait(400);
        QCOMPARE(offset(), 0.);
    }

    void typewriterAllowsReading() {
        window->setProperty("typewriter", true);
        QTRY_VERIFY(qAbs(caret() - viewport->height() / 2) <= 2.);
        wheel(-480);
        QTest::qWait(350);
        QVERIFY(offset() > 400);
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_VERIFY(qAbs(caret() - viewport->height() / 2) <= 2.);
        QTest::keyClick(window, Qt::Key_PageDown);
        QTest::qWait(420);
        QVERIFY(qAbs(caret() - viewport->height() / 2) <= 2.);
        window->resize(850, 580);
        QTRY_VERIFY(qAbs(caret() - viewport->height() / 2) <= 2.);
    }
};

QTEST_MAIN(ScrollTests)
#include "scroll_tests.moc"
