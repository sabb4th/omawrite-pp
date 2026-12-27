#pragma once

#include "portalfilepicker.h"

#include <QFutureWatcher>
#include <QObject>
#include <QUrl>
#include <QTemporaryDir>
#include <memory>

// Exporting works on a snapshot and never changes the editor's save target.
class DocumentExport : public QObject {
    Q_OBJECT
public:
    explicit DocumentExport(QObject *parent = nullptr);
    Q_INVOKABLE void previewPdf(const QString &source, const QUrl &origin);
    Q_INVOKABLE void request(const QString &format, const QString &source, const QUrl &origin);
    Q_INVOKABLE void copy(const QString &source, const QUrl &origin, const QString &format);
    Q_INVOKABLE void insertDocx(const QUrl &origin);

    static QString html(const QString &source, const QUrl &origin);
    static bool write(const QString &source, const QUrl &origin,
                      const QString &format, const QString &target);
    static QString readDocx(const QString &fileName);

signals:
    void pdfReady(const QUrl &source);
    void status(const QString &message);
    void insertMarkdown(const QString &text);

private:
    std::shared_ptr<QTemporaryDir> previewDir;
    QFutureWatcher<bool> previewJob;
    PortalFilePicker picker;
    QFutureWatcher<bool> job;
    QString pendingText, pendingFormat, outputName;
    QUrl pendingOrigin;
};
