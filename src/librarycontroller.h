#pragma once
#include "libraryindex.h"
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

// Disk access is lazy, including creation of the index. Opening an editor
// without ever opening the library does not scan the user's files.
class LibraryController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList roots READ roots NOTIFY rootsChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY resultsChanged)
public:
    explicit LibraryController(QObject *parent = nullptr);
    QStringList roots() const { return locations; }
    QVariantList results() const { return rows; }
    bool busy() const { return scanning || searching || queryDelay.isActive(); }
    bool failed() const { return error; }

    Q_INVOKABLE bool addFolder(const QUrl &url);
    Q_INVOKABLE void removeFolder(const QString &path);
    Q_INVOKABLE QString label(const QString &path) const;
    Q_INVOKABLE void activate();
    Q_INVOKABLE void find(const QString &query, const QString &folder);
    Q_INVOKABLE void complete(const QString &line, const QUrl &owner);
    Q_INVOKABLE QVariantList outline(const QString &text) const;
    Q_INVOKABLE QVariantMap moveSection(const QString &text, int from, int to) const;
    Q_INVOKABLE int sibling(const QVariantList &sections, int current, int direction) const;

signals:
    void busyChanged();
    void rootsChanged();
    void resultsChanged();
    void suggestions(const QVariantList &rows, int start);

private:
    void changedRoots();
    void refresh();
    void search();

    QThreadPool pool;
    QFileSystemWatcher files;
    QTimer filesDelay, queryDelay;
    QFutureWatcher<LibraryIndex::Scan> scanWatcher;
    QFutureWatcher<LibraryIndex::Results> searchWatcher;
    QString database;
    QStringList locations;
    QVariantList rows;
    QString needle, directory;
    bool started = false, scanning = false, searching = false;
    bool pendingScan = false, pendingSearch = false, error = false;
    quint64 revision = 0, sent = 0, completionSerial = 0;
};
