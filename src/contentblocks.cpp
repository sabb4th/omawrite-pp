#include "contentblocks.h"
#include "markdownhighlighter.h"

#include <QObject>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStringConverter>
#include <QUrl>
#include <algorithm>

namespace {
constexpr int maxText = 2 * 1024 * 1024;
constexpr int maxTotal = 8 * 1024 * 1024;
constexpr int maxFileCount = 256;
constexpr int maxDepth = 16;

QString warning(const QString &what) { return QStringLiteral("> ⚠ ") + what; }
QString unavailable() {
    return warning(QObject::tr("Content unavailable"));
}

QString language(const QString &suffix) {
    static const QHash<QString, QString> languages{
        {"txt", "text"}, {"log", "text"}, {"c", "c"}, {"h", "c"},
        {"cpp", "cpp"}, {"hpp", "cpp"}, {"js", "javascript"}, {"ts", "typescript"},
        {"py", "python"}, {"rs", "rust"}, {"go", "go"}, {"java", "java"}, {"css", "css"},
        {"html", "html"}, {"sh", "bash"}, {"json", "json"}, {"xml", "xml"}, {"lua", "lua"},
        {"toml", "toml"}, {"yml", "yaml"}, {"yaml", "yaml"}, {"sql", "sql"}};
    return languages.value(suffix);
}

bool image(const QString &suffix) {
    static const QSet<QString> images{"png", "jpg", "jpeg", "webp", "gif", "svg"};
    return images.contains(suffix);
}

bool supported(const QString &path) {
    const auto suffix = QFileInfo(path).suffix().toLower();
    return suffix == "md" || suffix == "markdown" || suffix == "csv"
           || image(suffix) || !language(suffix).isEmpty();
}

} // namespace

// Resolve each component, including symlinks. Keep missing, in-tree paths so
// that their parent directories can be watched for a later create or rename.
QString ContentBlocks::localPath(const QString &root, const QString &folder, const QString &relative) {
    if (root.isEmpty() || relative.isEmpty() || QDir::isAbsolutePath(relative)
            || relative.contains(QChar::Null) || relative.contains('\n') || relative.contains('\r'))
        return {};
    const QString path = QDir::cleanPath(QDir(folder).absoluteFilePath(relative));
    const QString fromRoot = QDir(root).relativeFilePath(path);
    if (fromRoot == ".." || fromRoot.startsWith("../"))
        return {};
    QString current = root;
    for (const QString &part : fromRoot.split('/')) {
        if (part.startsWith('.') || part.isEmpty()) return {};
        const QFileInfo entry(QDir(current), part);
        current = entry.isSymLink() ? entry.canonicalFilePath() : entry.absoluteFilePath();
        if (current.isEmpty() || !current.startsWith(root == "/" ? root : root + '/'))
            return {};
    }
    return current;
}

namespace {
QString imageUrl(const QString &root, const QString &path) {
    return QString::fromLatin1(QUrl::toPercentEncoding(QDir(root).relativeFilePath(path), "/"));
}

// Nested notes can have regular inline image links as well as /image.png.
// Rebase only relative paths. Leave URLs and titles to the Markdown renderer.
QString rebaseImages(const QString &line, const QString &folder, const QString &root) {
    if (!line.contains("![") || folder == root)
        return line;
    static const QRegularExpression link(R"(!\[[^\]\n]*\]\((?:<([^>]+)>|([^\s)]+)))");
    auto matches = link.globalMatch(line);
    int last = 0;
    QString result;
    while (matches.hasNext()) {
        const auto match = matches.next();
        const int group = match.capturedStart(1) < 0 ? 2 : 1;
        const QString url = match.captured(group);
        if (!QUrl(url).isRelative()) continue;
        const auto path = ContentBlocks::localPath(root, folder, QUrl::fromPercentEncoding(url.toUtf8()));
        if (path.isEmpty()) continue;
        result += QStringView(line).mid(last, match.capturedStart(group) - last - (group == 1 ? 1 : 0));
        result += imageUrl(root, path);
        last = match.capturedEnd(group) + (group == 1 ? 1 : 0);
    }
    return result + line.mid(last);
}

using Rows = QList<QStringList>;
Rows parseCsv(const QString &text, QChar separator) {
    Rows rows;
    QStringList row;
    QString cell;
    bool quoted = false, closed = false;
    int count = 0;
    for (int i = 0; i <= text.size(); ++i) {
        const bool end = i == text.size();
        const QChar c = end ? '\n' : text.at(i);
        if (quoted) {
            if (c == '"') {
                if (i + 1 < text.size() && text.at(i + 1) == '"') {
                    cell += '"';
                    ++i;
                } else {
                    quoted = false;
                    closed = true;
                }
            } else {
                cell += c == '\n' ? QChar(' ') : c;
            }
        } else if (c == '\n' || c == separator) {
            if (c == '\n' && row.isEmpty() && cell.isEmpty() && !closed)
                continue;
            if (++count > 100000 || row.size() >= 256 || rows.size() >= 10000)
                return {};
            row.append(cell);
            cell.clear();
            closed = false;
            if (c == '\n') {
                rows.append(row);
                row.clear();
            } else if (separator == ' ') {
                while (i + 1 < text.size() && text.at(i + 1) == ' ') ++i;
            }
        } else if (closed) {
            if (!c.isSpace()) return {};
        } else if (c == '"' && cell.isEmpty()) {
            quoted = true;
        } else {
            cell += c;
        }
    }
    return quoted ? Rows{} : rows;
}

QString csvTable(const QString &text) {
    Rows best;
    int width = 0;
    bool single = false;
    // Prefer the first consistent separator. An incidental space in a name
    // should not turn a comma-separated table into a space-separated one.
    for (QChar sep : QStringLiteral(",;:\t ")) {
        Rows rows = parseCsv(text, sep);
        if (rows.size() < 2) {
            single |= rows.size() == 1;
            continue;
        }
        const int columns = rows.first().size();
        if (columns <= width || !std::all_of(rows.cbegin(), rows.cend(),
                                             [columns](const auto &r) { return r.size() == columns; }))
            continue;
        best = std::move(rows);
        width = columns;
        if (width > 1) break;
    }
    if (best.isEmpty()) {
        if (single) return warning(QObject::tr("CSV needs at least two rows"));
        return warning(QObject::tr("Invalid CSV"));
    }
    QString result;
    for (int i = 0; i < best.size(); ++i) {
        if (i != 0) result += '\n';
        result += '|';
        for (auto cell : std::as_const(best[i])) {
            cell.replace("\\", "\\\\").replace("|", "\\|");
            for (auto c : QStringLiteral("`*_~[]<>$"))
                cell.replace(c, QStringLiteral("\\") + c);
            result += ' ' + cell + " |";
        }
        if (i == 0) result += "\n|" + QStringLiteral(" --- |").repeated(width);
    }
    return result;
}

QString literalBlock(const QString &text, const QString &language) {
    // Pick a fence that cannot be closed by any line of the included file.
    int longest = 2, run = 0;
    for (const auto c : text) {
        run = c == '`' ? run + 1 : 0;
        longest = qMax(longest, run);
    }
    const QString fence(longest + 1, '`');
    return fence + language + '\n' + text + (text.endsWith('\n') ? "" : "\n") + fence;
}
} // namespace

struct ContentBlocks::State {
    QString root;
    Result result;
    QSet<QString> active;
    int remaining = maxTotal;
    int outputBudget = maxTotal;
    int references = 0;
};

int ContentBlocks::Result::sourceOffset(int expandedOffset) const {
    const int at = qBound(0, expandedOffset, int(text.size()));
    const auto next = std::upper_bound(replacements.cbegin(), replacements.cend(), at,
        [](int value, const Replacement &r) { return value < r.start; });
    if (next == replacements.cbegin()) return at;
    const auto &r = *std::prev(next);
    const int after = at - r.start - r.length;
    return after < 0 ? r.sourceStart : r.sourceStart + r.sourceLength + after;
}

QString ContentBlocks::referenceFor(const QString &filePath, const QString &targetPath) {
    const auto root = QFileInfo(filePath).canonicalPath();
    const auto target = QFileInfo(targetPath).canonicalFilePath();
    if (root.isEmpty() || target.isEmpty() || !supported(target)
            || target == QFileInfo(filePath).canonicalFilePath() || !QFileInfo(target).isFile())
        return {};
    const auto relative = QDir(root).relativeFilePath(target);
    return localPath(root, root, relative) == target ? '/' + relative : QString{};
}

ContentBlocks::Result ContentBlocks::expand(const QString &source, const QString &filePath) {
    State state;
    if (!filePath.isEmpty() && QFileInfo(filePath).isAbsolute()) {
        const QFileInfo owner(filePath);
        state.root = owner.canonicalPath();
        state.active.insert(owner.canonicalFilePath().isEmpty() ? owner.absoluteFilePath()
                                                                : owner.canonicalFilePath());
    }
    state.result.text = expandLines(source, state.root, state, true);
    return std::move(state.result);
}

QString ContentBlocks::expandLines(const QString &source, const QString &folder, State &state, bool top) {
    int fence = 0;
    QChar marker;
    QString result;
    result.reserve(source.size());
    for (int start = 0; start < source.size();) {
        const auto end = source.indexOf('\n', start);
        const int length = (end < 0 ? source.size() : end) - start;
        const QString line = source.mid(start, length);
        const QString candidate = line.trimmed();
        if (fence) {
            result += line;
            if (MarkdownHighlighter::closesFence(line, fence, marker)) fence = 0;
        } else if ((fence = MarkdownHighlighter::openingFenceLength(line)) != 0) {
            result += line;
            marker = candidate.front();
        } else if (candidate.startsWith('/') && !candidate.startsWith("//")
                   && line.indexOf('/') <= 3 && !line.startsWith('\t') && supported(candidate)) {
            const auto replacement = includeFile(candidate.mid(1), folder, state);
            if (top) {
                state.result.replacements.append({int(result.size()), int(replacement.size()), start, length});
            }
            result += replacement;
        } else {
            result += top ? line : rebaseImages(line, folder, state.root);
        }
        if (end < 0) break;
        result += '\n';
        start = end + 1;
    }
    return result;
}

QString ContentBlocks::includeFile(const QString &relative, const QString &folder, State &state) {
    if (++state.references > maxFileCount || state.active.size() >= maxDepth)
        return unavailable();
    const auto path = localPath(state.root, folder, relative);
    if (path.isEmpty()) return unavailable();
    if (state.active.contains(path))
        return warning(QObject::tr("Circular inclusion"));
    if (!state.result.files.contains(path)) state.result.files.append(path);

    const QFileInfo file(path);
    if (!file.isFile()) return unavailable();
    const auto suffix = file.suffix().toLower();
    if (image(suffix)) {
        if (suffix == "svg" || file.size() > 6 * 1024 * 1024) return unavailable();
        const QString alt = file.fileName().toHtmlEscaped().replace("\\", "\\\\").replace("]", "\\]");
        return "![" + alt + "](" + imageUrl(state.root, path) + ')';
    }
    const auto size = file.size();
    if (!supported(path) || size < 0 || size > maxText || size > state.remaining)
        return unavailable();
    state.remaining -= size;

    const qint64 modified = file.lastModified().toMSecsSinceEpoch();
    const qint64 changed = file.metadataChangeTime().toMSecsSinceEpoch();
    QString source;
    const auto *cached = cache.object(path);
    if (cached && cached->size == size && cached->modified == modified && cached->changed == changed) {
        source = cached->text;
    } else {
        QFile input(path);
        if (!input.open(QIODevice::ReadOnly)) return unavailable();
        const auto bytes = input.read(maxText + 1);
        if (bytes.size() != size || bytes.contains('\0')) return unavailable();
        QStringDecoder decode(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
        source = decode(bytes);
        if (decode.hasError()) return unavailable();
        source.replace("\r\n", "\n").replace('\r', '\n');
        cache.insert(path, new CachedText{size, modified, changed, source},
                     qMax(1, int(source.size()) * 2));
    }

    QString output;
    if (suffix == "csv") {
        output = csvTable(source);
    } else if (suffix == "md" || suffix == "markdown") {
        state.active.insert(path);
        output = expandLines(source, file.absolutePath(), state, false);
        state.active.remove(path);
    } else {
        output = literalBlock(source, language(suffix));
    }
    if (state.active.size() == 1) {
        if (output.size() > state.outputBudget) return unavailable();
        state.outputBudget -= output.size();
    }
    return output;
}
