#include "reviewcontroller.h"
#include "markdownhighlighter.h"

#include <hunspell/hunspell.hxx>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextCursor>
#include <QTextFragment>

namespace {
constexpr int origin = QTextFormat::UserProperty + 241;
const QRegularExpression wordPattern(QStringLiteral(R"(\p{L}[\p{L}\p{M}'’\-]*)"));
const QRegularExpression stylePattern(QStringLiteral(
    R"(\b(?:na verdade|basicamente|literalmente|com certeza|subir para cima|descer para baixo|elo de ligação|há muito tempo atrás|no final das contas|de certa forma|at the end of the day|actually|basically|in order to|really|very|(?:foi|foram|será|serão|era|eram|é|são)\s+(?:\p{L}+(?:ad|id)[oa]s?|escrit[oa]s?|feit[oa]s?|vist[oa]s?)|(?:is|are|was|were|been|be)\s+(?:\p{L}+ed|written|made|seen|taken))\b)"),
    QRegularExpression::UseUnicodePropertiesOption | QRegularExpression::CaseInsensitiveOption);

QString configFile(const QString &name) {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + '/' + name;
}

QJsonObject readObject(const QString &path, qint64 limit = 262144) {
    QFile file(path);
    if (file.size() > limit || !file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.read(limit)).object();
}

QByteArray sha(const QByteArray &bytes) {
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

QString recordFor(const QUrl &url) {
    if (!url.isLocalFile()) return {};
    const auto root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString name = QFileInfo(url.toLocalFile()).absoluteFilePath();
    return root + "/authorship/" + QString::fromLatin1(sha(name.toUtf8())) + ".json";
}

void setOrigin(QTextDocument *doc, int start, int end, int kind) {
    QTextCursor cursor(doc);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    QTextCharFormat format;
    format.setProperty(origin, kind);
    cursor.mergeCharFormat(format);
}

bool isCodeBlock(const QTextBlock &block) {
    return block.userState() >= MarkdownHighlighter::InsideFence
        || block.previous().userState() >= MarkdownHighlighter::InsideFence;
}

// Keep the string length in UTF-16 units so every match points at the original text.
QString proseOnly(QString line) {
    auto mask = [&line](int start, int length) {
        for (int i = start; i < start + length; ++i)
            line[i] = QChar::ObjectReplacementCharacter;
    };
    for (const auto &span : MarkdownHighlighter::codeSpans(line))
        mask(span.start, span.length);
    for (const auto &item : MarkdownHighlighter::inlineMarkup(line)) {
        if (item.kind == MarkdownHighlighter::InlineKind::Link)
            mask(item.destination.start, item.destination.length);
    }
    static const QRegularExpression destinations(QStringLiteral(
        R"((?:https?://|mailto:|www\.)\S+|\$[^$\n]+\$|^\s*/\S+\.\w+\s*$|<[^>]*>|\b\w+@\S+)"));
    auto matches = destinations.globalMatch(line);
    while (matches.hasNext()) {
        const auto match = matches.next();
        mask(match.capturedStart(), match.capturedLength());
    }
    return line;
}
}

ReviewController::ReviewController(QObject *parent) : QObject(parent) {
    auto locations = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    const QString local = QDir::homePath() + "/.local/share";
    if (!locations.contains(local))
        locations.append(local);
    for (const auto &path : locations) {
        const QDir dir(path + "/hunspell");
        for (const QString &file : dir.entryList({"*.dic"}, QDir::Files | QDir::Readable)) {
            const QString name = file.chopped(4);
            if (!dictionaries.contains(name) && dir.exists(name + ".aff"))
                dictionaries.insert(name, dir.filePath(name));
        }
    }
    if (!dictionaries.isEmpty()) {
        chosenLanguage = dictionaries.firstKey();
        for (const auto &candidate : {QLocale().name(), QString("pt_BR"), QString("en_US")}) {
            if (dictionaries.contains(candidate)) {
                chosenLanguage = candidate;
                break;
            }
        }
    }
    statsTimer.setSingleShot(true);
    statsTimer.setInterval(350);
    connect(&statsTimer, &QTimer::timeout, this, [this] {
        refreshStats();
        // A mark-only edit leaves Markdown unchanged and will not trigger autosave.
        if (document && !storage.isEmpty() && digest() == savedDigest)
            remember();
    });
    configTimer.setSingleShot(true);
    configTimer.setInterval(120);
    connect(&watcher, &QFileSystemWatcher::directoryChanged, &configTimer, qOverload<>(&QTimer::start));
    connect(&watcher, &QFileSystemWatcher::fileChanged, &configTimer, qOverload<>(&QTimer::start));
    connect(&configTimer, &QTimer::timeout, this, &ReviewController::reload);
    const auto root = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (QDir().mkpath(root)) watcher.addPath(root);
    reload();
}

ReviewController::~ReviewController() = default;

void ReviewController::reload() {
    const auto rulesPath = configFile("review.json");
    const auto keyPath = configFile("shortcuts.json");
    for (const auto &path : {rulesPath, keyPath}) {
        if (QFile::exists(path) && !watcher.files().contains(path))
            watcher.addPath(path);
    }

    const auto config = readObject(rulesPath);
    QStringList terms;
    for (const auto &value : config["style"].toArray()) {
        const QString term = value.toString().trimmed();
        if (!term.isEmpty() && term.length() <= 100)
            terms << QRegularExpression::escape(term);
        if (terms.size() >= 128) break;
    }
    custom = terms.isEmpty() ? QRegularExpression() :
        QRegularExpression("\\b(?:" + terms.join('|') + ")\\b", stylePattern.patternOptions());
    skip.clear();
    for (const auto &word : config["ignore"].toArray())
        skip.insert(word.toString().toCaseFolded());
    tags.clear();
    const auto classes = config["classes"].toObject();
    static const QMap<QString, Kind> names{{"noun", Noun}, {"verb", Verb}, {"adjective", Adjective},
                                           {"adverb", Adverb}, {"conjunction", Conjunction}};
    for (auto it = classes.begin(); it != classes.end(); ++it)
        tags.insert(it.key().toCaseFolded(), names.value(it.value().toString(), Unknown));
    if (m_syntax || m_style || m_spelling) emit changed();

    // Keep aliases in a separate chord family so a bad configuration cannot
    // replace Save, the standard editing keys or plain text input.
    static const QRegularExpression chord(QStringLiteral("^Ctrl\\+Alt\\+[A-Z]$"));
    const auto bindings = readObject(keyPath);
    QVariantMap next;
    for (auto it = bindings.begin(); it != bindings.end(); ++it) {
        const auto sequence = it.value().toString();
        if (sequence != "Ctrl+Alt+E" && chord.match(sequence).hasMatch() && !next.values().contains(sequence))
            next.insert(it.key(), sequence);
    }
    if (keys != next) {
        keys = next;
        emit shortcutsChanged();
    }
}

void ReviewController::attach(QTextDocument *doc) {
    if (document) disconnect(document, nullptr, this, nullptr);
    document = doc;
    storage.clear();
    tracking = false;
    if (doc) connect(doc, &QTextDocument::contentsChanged, this, [this] {
        if (tracking) statsTimer.start();
    });
}

void ReviewController::setSyntax(bool enabled) {
    if (m_syntax == enabled) return;
    m_syntax = enabled;
    emit changed();
}

void ReviewController::setStyle(bool enabled) {
    if (m_style == enabled) return;
    m_style = enabled;
    emit changed();
}

void ReviewController::setAuthors(bool enabled) {
    if (m_authors == enabled) return;
    m_authors = enabled;
    emit changed();
}

void ReviewController::setLanguage(const QString &name) {
    if (!dictionaries.contains(name) || (chosenLanguage == name && m_spelling)) return;
    chosenLanguage = name;
    dictionary.reset();
    spellingCache.clear();
    m_spelling = false;
    setSpelling(true);
}

void ReviewController::setSpelling(bool enabled) {
    if (m_spelling == enabled) return;
    if (enabled && !dictionary) {
        const auto path = dictionaries.value(chosenLanguage);
        if (path.isEmpty() || !QFile::exists(path + ".aff") || !QFile::exists(path + ".dic")) return;
        dictionary = std::make_unique<Hunspell>(QFile::encodeName(path + ".aff").constData(),
                                                QFile::encodeName(path + ".dic").constData());
    }
    m_spelling = enabled;
    emit changed();
}

static bool latin1(const Hunspell &dictionary) {
    const std::string &charset = dictionary.get_dict_encoding();
    return charset == "ISO8859-1" || charset == "ISO-8859-1";
}

static std::string encode(const QString &word, const Hunspell &dictionary) {
    return latin1(dictionary) ? word.toLatin1().toStdString() : word.toStdString();
}

bool ReviewController::misspelled(const QString &word) {
    if (!m_spelling || !dictionary || word.length() > 64 || word.length() < 2) return false;
    if (const auto it = spellingCache.constFind(word); it != spellingCache.cend()) return it.value();
    const bool bad = !dictionary->spell(encode(word, *dictionary));
    if (spellingCache.size() > 12000) spellingCache.clear();
    spellingCache.insert(word, bad);
    return bad;
}

void ReviewController::ignoreWord(const QString &word) {
    if (word.isEmpty()) return;
    ignored.insert(word.toCaseFolded());
    emit changed();
}

QVariantMap ReviewController::suggestionsAt(int position) {
    if (!document || !m_spelling) return {};
    auto block = document->findBlock(position);
    if (!block.isValid() || isCodeBlock(block)) return {};
    const int offset = position - block.position();
    auto words = wordPattern.globalMatch(proseOnly(block.text()));
    while (words.hasNext()) {
        const auto match = words.next();
        if (offset < match.capturedStart() || offset > match.capturedEnd()) continue;
        const auto original = match.captured();
        if (ignored.contains(original.toCaseFolded()) || skip.contains(original.toCaseFolded())
            || !misspelled(original)) break;
        QStringList suggestions;
        for (const auto &word : dictionary->suggest(encode(original, *dictionary))) {
            suggestions << (latin1(*dictionary) ? QString::fromLatin1(word.c_str()) : QString::fromStdString(word));
            if (suggestions.size() >= 5) break;
        }
        return {{"start", block.position() + match.capturedStart()},
                {"end", block.position() + match.capturedEnd()},
                {"original", original}, {"words", suggestions}};
    }
    return {};
}

ReviewController::Kind ReviewController::classify(const QString &word) const {
    if (auto it = tags.constFind(word); it != tags.cend()) return it.value();
    static const QSet<QString> conjunctions{
        "e", "mas", "porque", "ou", "porém", "logo", "enquanto", "embora", "nem", "contudo",
        "and", "but", "or", "although", "because", "while", "yet", "nor"};
    static const QSet<QString> adverbs{
        "já", "não", "sempre", "aqui", "ali", "quando", "nunca", "ontem", "hoje", "agora",
        "very", "never", "always", "now", "here", "today", "often", "there"};
    static const QSet<QString> adjectives{
        "bom", "boa", "novo", "nova", "novas", "novos", "claro", "clara", "lento", "lenta",
        "bonito", "bonita", "grande", "pequena", "pequeno", "rápido", "rápida", "azul", "verde",
        "good", "new", "great", "bright", "slow", "small", "big", "red", "green", "blue", "quick"};
    static const QSet<QString> verbs{
        "é", "são", "foi", "era", "foram", "está", "ser", "sou", "tenho", "tem", "faz",
        "escreve", "escrevo", "leio", "lê", "corre", "correm", "viaja", "anda", "dorme",
        "be", "is", "are", "was", "were", "am", "write", "writes", "read", "reads", "run", "runs",
        "jump", "jumps", "has", "have", "go", "goes"};
    static const QSet<QString> nouns{
        "dia", "nota", "notas", "casa", "texto", "tempo", "palavra", "livro", "ideia",
        "escritor", "escritora", "nome", "rio", "chuva", "janela", "sol", "noite", "manhã",
        "gato", "gatos", "cão", "cachorro", "mar", "mundo", "pessoa", "vida", "página",
        "day", "note", "house", "text", "time", "book", "idea", "word", "writer", "window",
        "cat", "dog", "fox", "page", "world", "life"};
    if (conjunctions.contains(word)) return Conjunction;
    if (adverbs.contains(word)) return Adverb;
    if (adjectives.contains(word)) return Adjective;
    if (verbs.contains(word)) return Verb;
    if (nouns.contains(word)) return Noun;
    static const QRegularExpression nounEnding("(?:ções|ção|dades?|mentos?|agens?|tion|ness|ship)$");
    static const QRegularExpression adjectiveEnding("(?:osas?|osos?|áveis|ável|ível|íveis|ful|less|ous)$");
    static const QRegularExpression verbEnding("(?:ar|er|ir|ando|endo|indo|aram|iram|emos|ing|ed)$");
    if (word.length() >= 5) {
        if (word.endsWith("mente") || word.endsWith("ly")) return Adverb;
        if (nounEnding.match(word).hasMatch()) return Noun;
        if (adjectiveEnding.match(word).hasMatch()) return Adjective;
        if (verbEnding.match(word).hasMatch()) return Verb;
    }
    return Unknown;
}

QList<ReviewController::Mark> ReviewController::marks(const QTextBlock &block, const QString &text) {
    QList<Mark> result;
    if (m_authors && tracking) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int kind = fragment.charFormat().intProperty(origin);
            if (kind >= Human && kind <= Reference)
                result.append({fragment.position() - block.position(), fragment.length(), Kind(kind)});
        }
    }
    if ((!m_style && !m_syntax && !m_spelling) || text.isEmpty() || text.length() > 32768)
        return result;
    const QString prose = proseOnly(text);
    if (m_style) {
        auto flag = [&](const QRegularExpression &pattern) {
            auto matches = pattern.globalMatch(prose);
            while (matches.hasNext()) {
                const auto match = matches.next();
                if (!skip.contains(match.captured().toCaseFolded()))
                    result.append({int(match.capturedStart()), int(match.capturedLength()), Style});
            }
        };
        flag(stylePattern);
        if (!custom.pattern().isEmpty() && custom.isValid()) flag(custom);
    }
    if (m_syntax || m_spelling) {
        auto words = wordPattern.globalMatch(prose);
        while (words.hasNext()) {
            const auto match = words.next();
            const auto word = match.captured();
            const auto folded = word.toCaseFolded();
            const int start = match.capturedStart(), size = match.capturedLength();
            if (m_syntax) {
                const Kind tag = classify(folded);
                if (tag != Unknown) result.append({start, size, tag});
            }
            if (m_spelling && !ignored.contains(folded) && !skip.contains(folded) && misspelled(word))
                result.append({start, size, Typo});
        }
    }
    return result;
}

bool ReviewController::validRange(int start, int end) const {
    return document && start >= 0 && start <= end && end < document->characterCount()
        && !document->characterAt(start).isLowSurrogate() && !document->characterAt(end).isLowSurrogate();
}

bool ReviewController::mark(int start, int end, int kind) {
    if (!validRange(start, end) || start == end || kind < Unknown || kind > Reference) return false;
    tracking = true;
    setOrigin(document, start, end, kind);
    setAuthors(true);
    refreshStats();
    statsTimer.start();
    return true;
}

int ReviewController::pasteAs(int start, int end, int kind) {
    if (!validRange(start, end) || kind < Human || kind > Reference) return -1;
    const QString text = QGuiApplication::clipboard()->text();
    if (text.isEmpty()) return -1;
    tracking = true;
    QTextCursor cursor(document);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    QTextCharFormat format;
    format.setProperty(origin, kind);
    cursor.beginEditBlock();
    cursor.insertText(text, format);
    cursor.endEditBlock();
    setAuthors(true);
    refreshStats();
    statsTimer.start();
    return cursor.position();
}

QList<ReviewController::Mark> ReviewController::ranges() const {
    QList<Mark> spans;
    if (!document || !tracking) return spans;
    for (auto block = document->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int kind = fragment.charFormat().intProperty(origin);
            if (kind >= Human && kind <= Reference)
                spans.append({fragment.position(), fragment.length(), Kind(kind)});
        }
    }
    return spans;
}

void ReviewController::refreshStats() {
    int totals[4] = {};
    for (const auto &span : ranges())
        totals[span.kind] += span.length;
    const int total = document ? document->characterCount() - document->blockCount() : 0;
    QString next;
    if (total > 0 && totals[Human] + totals[AI] + totals[Reference] > 0) {
        next = QStringLiteral("%1 %2% · %3 %4% · %5 %6%")
            .arg(tr("Human"), QString::number(qRound(100.0 * totals[Human] / total)),
                 tr("AI"), QString::number(qRound(100.0 * totals[AI] / total)),
                 tr("Reference"), QString::number(qRound(100.0 * totals[Reference] / total)));
    }
    if (stats != next) {
        stats = next;
        emit statsChanged();
    }
}

QByteArray ReviewController::digest() const {
    return sha(document->toRawText().toUtf8());
}

void ReviewController::remember() {
    if (storage.isEmpty() || !tracking || !document) return;
    QJsonArray spans;
    for (const auto &span : ranges())
        spans.append(QJsonArray{span.start, span.length, int(span.kind)});
    if (spans.isEmpty()) {
        QFile::remove(storage);
        return;
    }

    if (!QDir().mkpath(QFileInfo(storage).absolutePath())) return;
    const QJsonObject record{{"version", 1}, {"digest", QString::fromLatin1(savedDigest)}, {"ranges", spans}};
    const auto bytes = QJsonDocument(record).toJson(QJsonDocument::Compact);
    QSaveFile output(storage);
    if (output.open(QIODevice::WriteOnly) && output.write(bytes) == bytes.size())
        output.commit();
}

void ReviewController::save(const QUrl &file) {
    storage = recordFor(file);
    if (!document || storage.isEmpty()) return;
    savedDigest = digest();
    remember();
}

void ReviewController::restore(const QUrl &file) {
    statsTimer.stop();
    storage = recordFor(file);
    tracking = false;
    refreshStats();
    if (!document || storage.isEmpty()) return;
    savedDigest = digest();
    const auto record = readObject(storage, 8388608);
    if (record["version"].toInt() != 1 || record["digest"].toString().toLatin1() != savedDigest)
        return;
    QList<Mark> spans;
    int previous = 0;
    for (const auto &item : record["ranges"].toArray()) {
        const auto row = item.toArray();
        if (row.size() != 3) return;
        const auto start = row[0].toInt(-1), length = row[1].toInt(-1), kind = row[2].toInt(-1);
        if (start < previous || length <= 0 || start > document->characterCount() - length
            || !validRange(start, start + length) || kind < Human || kind > Reference)
            return;
        spans.append({start, length, Kind(kind)});
        previous = start + length;
    }
    tracking = !spans.isEmpty();
    QTextCursor batch(document);
    batch.beginEditBlock();
    for (const auto &span : spans)
        setOrigin(document, span.start, span.start + span.length, span.kind);
    batch.endEditBlock();
    statsTimer.stop();
    refreshStats();
}
