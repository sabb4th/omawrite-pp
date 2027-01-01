#include "backend.h"

#include <QApplication>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QtTest>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

using Clock = DocumentAnalysis::Clock;
static double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

// Run separately from ctest so measurements never become timing assertions.
class WritingBench : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    const bool web = qEnvironmentVariableIntValue("OMAWRITE_BENCH_WEB") == 1;
private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        QStandardPaths::setTestModeEnabled(true);
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
        QCoreApplication::setOrganizationName("OmawriteBench");
        QQuickStyle::setStyle("Material");
        for (const auto &face : {"Regular", "Bold", "Italic", "BoldItalic"})
            QVERIFY(QFontDatabase::addApplicationFont(
                QStringLiteral(":/fonts/IBMPlexMono-%1.ttf").arg(face)) >= 0);
        qInfo() << "WebEngine" << web << "Qt" << qVersion();
    }

    void measure_data() {
        QTest::addColumn<int>("count");
        QTest::addColumn<bool>("mixed");
        QTest::newRow("short") << 5 << false;
        QTest::newRow("long") << 5001 << false;
        QTest::newRow("mixed") << 300 << true;
    }

    void measure() {
        QFETCH(int, count);
        QFETCH(bool, mixed);
        Backend backend;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(1080, 720);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *editor = window->findChild<QQuickItem *>("sourceEditor");
        QVERIFY(editor);
        QString note;
        int at = 0;
        for (int i = 0; i < count; ++i) {
            if (mixed)
                note += QString("## Escala %1\n\n| Dia | Maré |\n| --- | --- |\n| %1 | Alta |\n\n"
                                "```c\nint port_%1 = %1;\n```\n\n").arg(i);
            note += QString("No cais %1, o barco chegou pela manhã").arg(i);
            if (i == count / 2) at = note.size();
            note += ".\n\n";
        }
        editor->setProperty("text", note);
        editor->setProperty("cursorPosition", at);
        editor->forceActiveFocus();
        const auto &session = backend.session();
        QSignalSpy pages(backend.preview(), &PreviewModel::changed);
        const auto opened = Clock::now();
        if (web)
            QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier);
        else
            backend.enablePreview(true);
        if (pages.isEmpty()) QVERIFY(pages.wait(15000));
        auto *pane = window->findChild<QQuickItem *>("previewPane");
        QCOMPARE(bool(pane), web);
        std::unique_ptr<QSignalSpy> applied;
        if (web) {
            const auto meta = pane->metaObject();
            applied = std::make_unique<QSignalSpy>(pane, meta->property(meta->indexOfProperty("displayed")).notifySignal());
            while (!pane->property("current").toBool()) QVERIFY(applied->wait(15000));
        }
        const auto cold = Clock::now();
        const auto &initial = session.latest();
        QVERIFY(initial.rendered);
        qInfo() << "open_ms" << ms(opened, cold) << "worker_ms" << ms(initial.started, initial.finished)
                << "blocks" << backend.preview()->count();
        QTest::qWait(250);
        QSignalSpy frames(window, &QQuickWindow::frameSwapped);
        QMap<QString, QList<double>> samples;
        for (int i = 0; i < 30; ++i) {
            pages.clear();
            frames.clear();
            const auto key = Clock::now();
            QTest::keyClick(window, 'a');
            const auto handled = Clock::now();
            if (frames.isEmpty()) QVERIFY(frames.wait(2000));
            const auto frame = Clock::now();
            if (pages.isEmpty()) QVERIFY(pages.wait(15000));
            const auto published = Clock::now();
            const auto &a = session.latest();
            QCOMPARE(a.revision, session.revision());
            QCOMPARE(editor->property("cursorPosition").toInt(), at + i + 1);
            auto record = [&](const QString &label, auto start, auto end) {
                samples[label].append(ms(start, end));
            };
            record("key", key, handled);
            record("frame", key, frame);
            record("start", key, a.started);
            record("count", a.started, a.counted);
            record("blocks", a.counted, a.classified);
            record("expand", a.classified, a.expanded);
            record("render", a.expanded, a.finished);
            record("worker", a.started, a.finished);
            record("publish", key, published);
            if (web) {
                while (!pane->property("current").toBool()) QVERIFY(applied->wait(15000));
                record("ack", key, Clock::now());
                samples["browser_apply"].append(pane->property("lastApplyMs").toDouble());
                window->update();
                QVERIFY(frames.wait(2000));
                record("after_ack_frame", key, Clock::now());
            } else {
                const auto packet = backend.preview()->packet(backend.preview()->revision() - 1);
                record("packet", published, Clock::now());
                QVERIFY(!packet.isEmpty());
            }
            if (qEnvironmentVariableIsSet("OMAWRITE_BENCH_TRACE")) {
                QStringList row;
                for (auto it = samples.cbegin(); it != samples.cend(); ++it)
                    row << it.key() + "=" + QString::number(it.value().last(), 'f', 3);
                qInfo().noquote() << "revision" << a.revision << row.join(" ");
            }
        }
        for (auto it = samples.begin(); it != samples.end(); ++it) {
            auto &values = it.value();
            std::sort(values.begin(), values.end());
            qInfo().noquote() << it.key() << "p50_ms" << (values[14] + values[15]) / 2
                              << "p95_ms" << values[28];
        }
        pages.clear();
        const auto before = session.revision();
        for (int i = 0; i < 30; ++i) {
            QTest::keyClick(window, 'b');
            QTest::qWait(40);
        }
        const int during = pages.size();
        while (session.latest().revision != session.revision()) QVERIFY(pages.wait(15000));
        if (web)
            while (!pane->property("current").toBool()) QVERIFY(applied->wait(15000));
        QCOMPARE(session.revision() - before, 30);
        qInfo() << "burst published_during" << during << "replaced" << 30 - pages.size();
        backend.discardRecovery();
    }
};

int main(int argc, char **argv) {
    if (qEnvironmentVariableIntValue("OMAWRITE_BENCH_WEB") == 1)
        QtWebEngineQuick::initialize();
    QApplication app(argc, argv);
    WritingBench bench;
    return QTest::qExec(&bench, argc, argv);
}

#include "writing_bench.moc"
