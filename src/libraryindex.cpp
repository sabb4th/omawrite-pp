#include "libraryindex.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QDirListing>
#include <QFile>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <sqlite3.h>
#include <algorithm>
#include <memory>
#include <stdexcept>

namespace {
using namespace LibraryIndex;
using Handle = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;

void execute(sqlite3 *db, const char *sql) {
    if (sqlite3_exec(db, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db));
}

Handle openIndex(const QString &name, bool write) {
    const QFileInfo info(name);
    if (info.isSymLink() || (write && !QDir().mkpath(info.absolutePath())))
        throw std::runtime_error("invalid index path");
    sqlite3 *raw = nullptr;
    int status = sqlite3_open_v2(name.toUtf8().constData(), &raw,
        write ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY, nullptr);
    Handle db(raw, sqlite3_close);
    if (status != SQLITE_OK) throw std::runtime_error("index unavailable");
    sqlite3_busy_timeout(raw, 2000);
    if (write) {
        if (!QFile::setPermissions(name, QFile::ReadOwner | QFile::WriteOwner))
            throw std::runtime_error("index permissions");
        execute(raw, R"SQL(
            PRAGMA journal_mode=WAL;
            PRAGMA synchronous=NORMAL;
            PRAGMA foreign_keys=ON;
            CREATE TABLE IF NOT EXISTS Location(path TEXT PRIMARY KEY);
            CREATE TABLE IF NOT EXISTS Item(
                id INTEGER PRIMARY KEY, path TEXT UNIQUE, root TEXT, reversed TEXT,
                stamp INTEGER, bytes INTEGER, brief TEXT);
            CREATE INDEX IF NOT EXISTS ItemSuffix ON Item(reversed COLLATE NOCASE);
            CREATE VIRTUAL TABLE IF NOT EXISTS Content USING fts5(body, tokenize='unicode61 remove_diacritics 2');
            CREATE TABLE IF NOT EXISTS Symbol(
                item INTEGER REFERENCES Item(id) ON DELETE CASCADE, name TEXT, kind TEXT);
            CREATE INDEX IF NOT EXISTS Symbols ON Symbol(item);
            CREATE TABLE IF NOT EXISTS Reference(
                item INTEGER REFERENCES Item(id) ON DELETE CASCADE, destination TEXT);
            CREATE INDEX IF NOT EXISTS Edges ON Reference(item);
            CREATE TRIGGER IF NOT EXISTS DropContent AFTER DELETE ON Item BEGIN
                DELETE FROM Content WHERE rowid=old.id;
            END;
        )SQL");
    }
    return db;
}

class Statement {
    sqlite3_stmt *stmt = nullptr;
public:
    Statement(sqlite3 *db, const char *sql) {
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(db));
    }
    Q_DISABLE_COPY_MOVE(Statement)
    ~Statement() { sqlite3_finalize(stmt); }
    void bind(int index, const QString &s) {
        const QByteArray u = s.toUtf8();
        if (sqlite3_bind_text(stmt, index, u.constData(), u.size(), SQLITE_TRANSIENT) != SQLITE_OK)
            throw std::runtime_error("bind text");
    }
    void bind(int index, qint64 n) {
        if (sqlite3_bind_int64(stmt, index, n) != SQLITE_OK)
            throw std::runtime_error("bind integer");
    }
    QString text(int i) const {
        return QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(stmt, i)),
                                 sqlite3_column_bytes(stmt, i));
    }
    qint64 number(int i) const { return sqlite3_column_int64(stmt, i); }
    bool next() {
        int status = sqlite3_step(stmt);
        if (status == SQLITE_ROW) return true;
        if (status != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(sqlite3_db_handle(stmt)));
        sqlite3_reset(stmt);
        return false;
    }
};

QString normalized(QString s) {
    return s.normalized(QString::NormalizationForm_C).toCaseFolded();
}

QString reversed(const QString &s) {
    auto codes = normalized(s).toStdU32String();
    std::reverse(codes.begin(), codes.end());
    return QString::fromStdU32String(codes);
}

// A rolling dynamic-programming row scores the best subsequence ending at
// each character. Contiguous and word-boundary matches earn more points.
int score(const QString &key, const QString &value) {
    if (key.isEmpty()) return 1;
    if (value == key) return 100000;
    if (value.size() < key.size()) return 0;
    const int at = value.indexOf(key);
    if (at >= 0) return 20000 + (at == 0 ? 1000 : 0) - qMin(999, int(value.size()));
    int n = qMin(int(value.size()), 1024);
    QVector<int> row(n, 0);
    for (int i = 0; i < key.size(); ++i) {
        int best = 0, adjacent = 0;
        bool found = false;
        for (int j = 0; j < n; ++j) {
            int old = row[j];
            row[j] = 0;
            if ((i == 0 || best) && key.at(i) == value.at(j)) {
                const int bonus = (!j || !value.at(j-1).isLetterOrNumber()) ? 5 : 0;
                row[j] = 1 + bonus + qMax(best, adjacent ? adjacent + 8 : 0);
                found = true;
            }
            best = qMax(best, old);
            adjacent = old;
        }
        if (!found) return 0;
    }
    return *std::max_element(row.cbegin(), row.cend());
}

struct Match {
    QString path, brief;
    double rank = 0;
    bool folder = false;
};

QString ftsQuery(QString needle) {
    // FTS syntax is passed as a bound value, never concatenated into SQL.
    static const QRegularExpression syntax(R"((?:\b(?:AND|OR|NOT|NEAR)\b|["()]))");
    if (syntax.match(needle).hasMatch()) return needle;
    QStringList terms;
    for (const auto &word : needle.simplified().split(' ', Qt::SkipEmptyParts))
        terms << '"' + word + "\"*";
    return terms.join(" AND ");
}

QString shortest(const QString &path, const QString &owner, Statement &suffix) {
    QString name = QFileInfo(path).fileName();
    QString dir = QFileInfo(path).absolutePath();
    // Full component boundary and escaped LIKE prevent a partial suffix
    // (e.g. A.md matching AA.md) from being mistaken for a duplicate.
    while (true) {
        QString pattern = reversed('/' + name);
        pattern.replace("\\", "\\\\").replace("_", "\\_").replace("%", "\\%");
        suffix.bind(1, pattern + '%');
        int count = 0;
        while (suffix.next()) ++count;
        if (count == 1) return name;
        if (dir == "/" || dir.isEmpty()) break;
        name = QFileInfo(dir).fileName() + '/' + name;
        dir = QFileInfo(dir).absolutePath();
    }
    return owner.isEmpty() ? name : QFileInfo(owner).dir().relativeFilePath(path);
}

QVariantList completions(sqlite3 *db, const Request &request) {
    const auto key = normalized(request.query.section('|', 0, 0));
    const auto alias = request.query.mid(request.query.section('|', 0, 0).size());
    const bool tags = request.completion == 2;
    const bool relative = request.completion == 3;
    Statement items(db, tags ? "SELECT DISTINCT name FROM Symbol WHERE kind='tag'"
                             : "SELECT path FROM Item");
    QVector<QPair<int, QString>> matches;
    while (items.next()) {
        const auto path = items.text(0);
        if (!tags && path == request.owner) continue;
        const int rank = score(key, normalized(tags ? path : QFileInfo(path).fileName()));
        if (rank) matches.append({rank, path});
    }
    std::sort(matches.begin(), matches.end(), [](const auto &a, const auto &b) {
        return a.first == b.first ? a.second < b.second : a.first > b.first;
    });
    Statement suffix(db, "SELECT 1 FROM Item WHERE reversed LIKE ? ESCAPE '\\' LIMIT 2");
    QVariantList result;
    for (const auto &pair : matches) {
        const auto &path = pair.second;
        QString value = path;
        if (relative) {
            if (request.owner.isEmpty()) break;
            value = QString::fromLatin1(QUrl::toPercentEncoding(
                QFileInfo(request.owner).dir().relativeFilePath(path), "/.")) + ')';
        } else if (!tags) {
            value = shortest(path, request.owner, suffix) + alias + "]]";
        }
        result << QVariantMap{{"title", tags ? '#' + value : value.left(value.size() - (relative ? 1 : 2))},
                              {"value", value}};
        if (result.size() == 30) break;
    }
    return result;
}

QVariantList lookup(sqlite3 *db, const Request &request) {
    if (request.completion)
        return completions(db, request);
    const bool browse = request.query.isEmpty();
    const bool names = request.query.startsWith("name:", Qt::CaseInsensitive);
    const bool body = request.query.startsWith("text:", Qt::CaseInsensitive);
    const bool wiki = request.query.startsWith("[[") && request.query.endsWith("]]");
    QString term = request.query;
    if (names || body) term = term.mid(5).trimmed();
    if (wiki) term = term.mid(2, term.size() - 4).section('|', 0, 0);
    const QString key = normalized(QString(term).remove('"'));
    QHash<qint64, Match> items;
    QSet<QString> folders;
    QList<QPair<int, qint64>> pathHits, symbolHits;
    QList<qint64> textHits;
    Statement all(db, "SELECT id,path,root,brief FROM Item");
    const auto prefix = request.folder.isEmpty() ? QString() : request.folder + '/';
    while (all.next()) {
        const QString path = all.text(1);
        if (!request.roots.contains(all.text(2)) || !path.startsWith(prefix)) continue;
        const QString relative = path.mid(prefix.size());
        if (browse && !prefix.isEmpty() && relative.contains('/')) {
            folders << prefix + relative.section('/', 0, 0);
            continue;
        }
        const auto id = all.number(0);
        items.insert(id, Match{path, all.text(3)});
        if (!browse && !body) {
            const QString base = normalized(QFileInfo(path).fileName());
            const int rank = qMax(score(key, base), qMax(score(key, normalized(QFileInfo(path).completeBaseName())),
                                                          names ? 0 : score(key, normalized(QDir(all.text(2)).relativeFilePath(path)))));
            if (rank) pathHits.append({rank, id});
        }
    }

    auto fuse = [&items](const auto &sources) {
        int position = 0;
        for (const auto id : sources) items[id].rank += 1. / (60 + ++position);
    };
    if (!browse && !names && !wiki) {
        if (!body) {
            QHash<qint64, int> best;
            Statement symbols(db, "SELECT item,name FROM Symbol");
            while (symbols.next()) {
                const auto id = symbols.number(0);
                if (!items.contains(id)) continue;
                const int rank = score(key, normalized(symbols.text(1)));
                if (rank > best.value(id)) best[id] = rank;
            }
            for (auto it = best.cbegin(); it != best.cend(); ++it)
                symbolHits.append({it.value(), it.key()});
        }
        if (!term.isEmpty()) {
            Statement text(db, "SELECT rowid,snippet(Content,0,'','',' … ',18) FROM Content "
                               "WHERE Content MATCH ? ORDER BY rank,rowid");
            text.bind(1, ftsQuery(term));
            try {
                while (text.next()) {
                    auto it = items.find(text.number(0));
                    if (it == items.end()) continue;
                    textHits << it.key();
                    it->brief = text.text(1).simplified().left(200);
                }
            } catch (const std::runtime_error &) {
                // An unfinished expression while typing has no body hits.
                if (sqlite3_errcode(db) != SQLITE_ERROR) throw;
            }
        }
        fuse(textHits);
    }
    QCollator collator{QLocale(QLocale::English)};
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    for (auto *hits : {&pathHits, &symbolHits}) {
        std::sort(hits->begin(), hits->end(), [&](const auto &a, const auto &b) {
            if (a.first != b.first) return a.first > b.first;
            return collator.compare(items.value(a.second).path, items.value(b.second).path) < 0;
        });
        QList<qint64> ids;
        for (auto &pair : *hits) ids << pair.second;
        fuse(ids);
    }
    QList<Match> ordered;
    for (const QString &folder : folders) ordered << Match{folder, {}, 0, true};
    for (const Match &item : std::as_const(items))
        if (browse || item.rank > 0) ordered << item;
    std::sort(ordered.begin(), ordered.end(), [&](const Match &a, const Match &b) {
        if (a.folder != b.folder) return a.folder;
        if (a.rank != b.rank) return a.rank > b.rank;
        int order = collator.compare(a.path, b.path);
        return order ? order < 0 : a.path < b.path;
    });
    QVariantList rows;
    for (const Match &entry : ordered) {
        rows << QVariantMap{{"title", QFileInfo(entry.path).fileName()},
                            {"detail", entry.brief}, {"folder", entry.folder},
                            {"path", entry.path}, {"file", QUrl::fromLocalFile(entry.path)}};
        if (!browse && rows.size() == 400) break;
    }
    return rows;
}
} // namespace

LibraryIndex::Results LibraryIndex::search(const Request &request) {
    try {
        auto db = openIndex(request.database, false);
        execute(db.get(), "BEGIN");
        auto result = lookup(db.get(), request);
        return {result, true};
    } catch (const std::runtime_error &) {
        return {};
    }
}

LibraryIndex::Scan LibraryIndex::refresh(const QString &database, const QStringList &roots) {
    try {
        auto handle = openIndex(database, true);
        auto *db = handle.get();
        execute(db, "BEGIN IMMEDIATE; DELETE FROM Location; CREATE TEMP TABLE Seen(path TEXT PRIMARY KEY);");
        Statement rootRow(db, "INSERT INTO Location VALUES(?)");
        Statement seen(db, "INSERT OR IGNORE INTO Seen VALUES(?)");
        Statement old(db, "SELECT bytes, stamp, root FROM Item WHERE path=?");
        Statement drop(db, "DELETE FROM Item WHERE path=?");
        Statement item(db, "INSERT INTO Item(path, root, reversed, stamp, bytes, brief) VALUES(?,?,?,?,?,?)");
        Statement content(db, "INSERT INTO Content(rowid,body) VALUES(?,?)");
        Statement symbol(db, "INSERT INTO Symbol(item,name,kind) VALUES(?,?,?)");
        Statement reference(db, "INSERT INTO Reference(item,destination) VALUES(?,?)");
        static const QRegularExpression tags(QStringLiteral(R"((?<![\p{L}\p{N}_])#([\p{L}\p{N}_-]+))"));
        static const QRegularExpression links(QStringLiteral(R"(\[\[([^\]\n|]+)(?:\|[^\]\n]*)?\]\])"));
        QSet<QString> watched;
        for (const QString &root : roots) {
            rootRow.bind(1, root);
            rootRow.next();
            const QFileInfo rootInfo(root);
            watched << rootInfo.absolutePath();
            if (!rootInfo.isDir() || rootInfo.canonicalFilePath() != root) continue;
            watched << root;
            for (const auto &entry : QDirListing(root, QDirListing::IteratorFlag::Recursive)) {
                if (entry.isSymLink()) continue;
                const QString path = entry.filePath();
                if (entry.isDir()) {
                    watched << path;
                    continue;
                }
                const auto ext = entry.suffix().toLower();
                if (ext != "md" && ext != "markdown" && ext != "txt" && ext != "mdown") continue;
                if (!entry.isFile()) continue;
                watched << path;
                const auto size = entry.size();
                const auto stamp = entry.fileInfo().lastModified().toMSecsSinceEpoch();
                if (size > 4 * 1024 * 1024) continue;
                bool unchanged = false;
                old.bind(1, path);
                while (old.next())
                    unchanged = old.number(0) == size && old.number(1) == stamp && old.text(2) == root;
                if (!unchanged) {
                    QFile f(path);
                    if (!f.open(QIODevice::ReadOnly)) continue;
                    const auto bytes = f.read(4 * 1024 * 1024 + 1);
                    if (bytes.size() != size || bytes.contains('\0')) continue;
                    const auto body = QString::fromUtf8(bytes);
                    drop.bind(1, path);
                    drop.next();
                    item.bind(1, path);
                    item.bind(2, root);
                    item.bind(3, reversed(path));
                    item.bind(4, stamp);
                    item.bind(5, size);
                    item.bind(6, body.left(240).simplified().left(120));
                    item.next();
                    const auto id = sqlite3_last_insert_rowid(db);
                    content.bind(1, id);
                    content.bind(2, body);
                    content.next();
                    auto insertSymbol = [&](const QString &value, const QString &kind) {
                        symbol.bind(1, id);
                        symbol.bind(2, value);
                        symbol.bind(3, kind);
                        symbol.next();
                    };
                    for (const auto &heading : headings(body))
                        insertSymbol(heading.toMap().value("title").toString(), "heading");
                    for (auto matches = tags.globalMatch(body); matches.hasNext();)
                        insertSymbol(matches.next().captured(1), "tag");
                    for (auto matches = links.globalMatch(body); matches.hasNext();) {
                        reference.bind(1, id);
                        reference.bind(2, matches.next().captured(1));
                        reference.next();
                    }
                }
                seen.bind(1, path);
                seen.next();
            }
        }
        execute(db, "DELETE FROM Item WHERE path NOT IN (SELECT path FROM Seen); COMMIT");
        return {watched.values(), true};
    } catch (const std::runtime_error &) {
        return {};
    }
}
