#include "librarycontroller.h"
#include "markdownhighlighter.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

QVariantList LibraryIndex::headings(const QString &text) {
    static const QRegularExpression atx(QStringLiteral(
        R"(^ {0,3}(#{1,6})(?:[ \t]+(.*)|$))"));
    static const QRegularExpression closing(QStringLiteral(R"([ \t]+#+[ \t]*$)"));
    QVariantList result;
    int fence = 0;
    QChar mark;
    // Positions are UTF-16 throughout, including the offset after an emoji.
    for (int start = 0; start < text.size();) {
        int end = text.indexOf('\n', start);
        if (end < 0)
            end = text.size();
        const auto line = text.mid(start, end - start);
        if (fence) {
            if (MarkdownHighlighter::closesFence(line, fence, mark))
                fence = 0;
        } else if ((fence = MarkdownHighlighter::openingFenceLength(line))) {
            mark = line.trimmed().front();
        } else if (auto m = atx.match(line); m.hasMatch()) {
            auto title = m.captured(2).remove(closing).trimmed();
            result << QVariantMap{{"start", start}, {"level", int(m.capturedLength(1))},
                                  {"indent", int(m.capturedStart(1))},
                                  {"title", title.isEmpty() ? m.captured(1) : title}};
        }
        start = end + 1;
    }
    return result;
}

QVariantMap LibraryIndex::move(const QString &text, int from, int to) {
    const auto list = headings(text);
    if (from < 0 || from >= list.size() || to < 0 || to >= list.size() || from == to)
        return {};
    auto depth = [&](int i) { return list[i].toMap().value("level").toInt(); };
    auto start = [&](int i) { return i < list.size() ? list[i].toMap().value("start").toInt() : int(text.size()); };
    auto after = [&](int i) {
        int j = i + 1;
        while (j < list.size() && depth(j) > depth(i))
            ++j;
        return j;
    };
    const int next = after(from);
    if (to > from && to < next)
        return {};
    int deepest = depth(from);
    for (int i = from + 1; i < next; ++i)
        deepest = qMax(deepest, depth(i));
    const int shift = qMin(6 - deepest, depth(to) - depth(from));
    QString moved = text.mid(start(from), start(next) - start(from));
    if (shift) {
        for (int i = next - 1; i >= from; --i) {
            const int at = start(i) - start(from) + list[i].toMap().value("indent").toInt();
            moved.replace(at, depth(i), QString(depth(i) + shift, '#'));
        }
    }
    const bool down = from < to;
    int first = start(down ? from : to);
    int last = start(down ? after(to) : next);
    QString other = down ? text.mid(start(next), last - start(next))
                         : text.mid(first, start(from) - first);
    QString &left = down ? other : moved;
    QString &right = down ? moved : other;
    // Transfer the separator if the former last section had no final newline.
    if (!left.endsWith('\n')) {
        left += '\n';
        if (right.endsWith('\n'))
            right.chop(1);
    }
    return {{"start", first}, {"end", last}, {"replacement", left + right},
            {"cursor", first + (down ? int(left.size()) : 0)}};
}

LibraryController::LibraryController(QObject *parent) : QObject(parent) {
    pool.setMaxThreadCount(1);
    pool.setThreadPriority(QThread::LowPriority);
    locations = QSettings().value("library/roots").toStringList();
    database = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/index.db";
    filesDelay.setSingleShot(true);
    filesDelay.setInterval(100);
    queryDelay.setSingleShot(true);
    queryDelay.setInterval(150);
    connect(&filesDelay, &QTimer::timeout, this, &LibraryController::refresh);
    connect(&queryDelay, &QTimer::timeout, this, &LibraryController::search);
    auto changed = [this] { filesDelay.start(); };
    connect(&files, &QFileSystemWatcher::fileChanged, this, changed);
    connect(&files, &QFileSystemWatcher::directoryChanged, this, changed);
    connect(&scanWatcher, &QFutureWatcher<LibraryIndex::Scan>::finished, this, [this] {
        scanning = false;
        if (pendingScan) {
            refresh();
            return;
        }
        const auto result = scanWatcher.result();
        if (result.ok) {
            const auto watched = files.directories() + files.files();
            QSet<QString> old(watched.cbegin(), watched.cend());
            QSet<QString> desired(result.watched.cbegin(), result.watched.cend());
            const auto added = (desired - old).values();
            const auto removed = (old - desired).values();
            if (!removed.isEmpty()) files.removePaths(removed);
            if (!added.isEmpty()) files.addPaths(added);
            ++revision;
            queryDelay.start(25);
        } else {
            error = true;
            rows.clear();
            emit resultsChanged();
        }
        emit busyChanged();
    });
    connect(&searchWatcher, &QFutureWatcher<LibraryIndex::Results>::finished, this, [this] {
        searching = false;
        if (sent == revision && !scanning) {
            const auto result = searchWatcher.result();
            error = !result.ok;
            rows = result.rows;
            emit resultsChanged();
        }
        if (pendingSearch && !queryDelay.isActive())
            search();
        emit busyChanged();
    });
}

void LibraryController::activate() {
    if (started) return;
    started = true;
    if (!locations.isEmpty())
        refresh();
}

bool LibraryController::addFolder(const QUrl &url) {
    if (!url.isLocalFile()) return false;
    const QFileInfo info(url.toLocalFile());
    const auto path = info.canonicalFilePath();
    if (!info.isDir() || !info.isReadable() || path.isEmpty() || path == QDir::rootPath())
        return false;
    for (const auto &root : std::as_const(locations))
        if (root == path || root.startsWith(path + '/') || path.startsWith(root + '/'))
            return false;
    locations << path;
    changedRoots();
    return true;
}

void LibraryController::removeFolder(const QString &path) {
    if (locations.removeAll(path))
        changedRoots();
}

QString LibraryController::label(const QString &path) const {
    return QFileInfo(path).fileName();
}

void LibraryController::changedRoots() {
    started = true;
    rows.clear();
    ++completionSerial;
    emit rootsChanged();
    emit resultsChanged();
    QSettings().setValue("library/roots", locations);
    refresh();
}

void LibraryController::refresh() {
    ++revision;
    if (scanning) {
        pendingScan = true;
        return;
    }
    scanning = true;
    pendingScan = false;
    emit busyChanged();
    scanWatcher.setFuture(QtConcurrent::run(&pool, LibraryIndex::refresh, database, locations));
}

void LibraryController::find(const QString &query, const QString &folder) {
    activate();
    needle = query.trimmed().left(256);
    directory = folder;
    ++revision;
    queryDelay.start(needle.isEmpty() ? 0 : 150);
    emit busyChanged();
}

void LibraryController::search() {
    if (scanning || locations.isEmpty()) {
        emit busyChanged();
        return;
    }
    if (searching) {
        pendingSearch = true;
        return;
    }
    pendingSearch = false;
    searching = true;
    sent = revision;
    LibraryIndex::Request request{database, locations, directory, needle, {}, 0};
    searchWatcher.setFuture(QtConcurrent::run(&pool, LibraryIndex::search, request));
}

void LibraryController::complete(const QString &line, const QUrl &owner) {
    activate();
    const auto id = ++completionSerial;
    static const QRegularExpression token(QStringLiteral(
        R"((?:\[\[([^\[\]\n]*)|(?:^|\s)#([\p{L}\p{N}_-]*)|\]\(([^()\n]*))$)"));
    const auto match = token.match(line);
    if (!match.hasMatch() || locations.isEmpty()) {
        emit suggestions({}, 0);
        return;
    }
    const int kind = match.lastCapturedIndex();
    const int start = match.capturedStart(kind);
    LibraryIndex::Request request{database, locations, {}, match.captured(kind),
                                  owner.toLocalFile(), kind};
    auto *job = new QFutureWatcher<LibraryIndex::Results>(this);
    connect(job, &QFutureWatcher<LibraryIndex::Results>::finished, this, [this, job, id, start] {
        job->deleteLater();
        if (completionSerial == id)
            emit suggestions(job->result().rows, start);
    });
    job->setFuture(QtConcurrent::run(&pool, LibraryIndex::search, request));
}

QVariantList LibraryController::outline(const QString &text) const {
    return LibraryIndex::headings(text);
}

QVariantMap LibraryController::moveSection(const QString &text, int from, int to) const {
    return LibraryIndex::move(text, from, to);
}

int LibraryController::sibling(const QVariantList &list, int current, int direction) const {
    if (current < 0 || current >= list.size() || !direction) return -1;
    int level = list[current].toMap().value("level").toInt();
    for (int i = current + direction; i >= 0 && i < list.size(); i += direction) {
        int other = list[i].toMap().value("level").toInt();
        if (other < level) break;
        if (other == level) return i;
    }
    return -1;
}
