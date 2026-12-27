#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <memory>

class Hunspell;

// Only explicit authorship changes write document formats. Everything else
// is a transient decoration composed by MarkdownHighlighter.
class ReviewController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool syntax READ syntax WRITE setSyntax NOTIFY changed)
    Q_PROPERTY(bool style READ style WRITE setStyle NOTIFY changed)
    Q_PROPERTY(bool authors READ authors WRITE setAuthors NOTIFY changed)
    Q_PROPERTY(bool spelling READ spelling WRITE setSpelling NOTIFY changed)
    Q_PROPERTY(QStringList languages READ languages CONSTANT)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    Q_PROPERTY(QString authorshipStats READ authorshipStats NOTIFY statsChanged)
    Q_PROPERTY(QVariantMap shortcuts READ shortcuts NOTIFY shortcutsChanged)

public:
    enum Kind { Unknown, Human, AI, Reference, Noun, Verb, Adjective, Adverb, Conjunction, Style, Typo };
    struct Mark { int start; int length; Kind kind; };

    explicit ReviewController(QObject *parent = nullptr);
    ~ReviewController() override;
    void attach(QTextDocument *doc);
    void restore(const QUrl &file);
    void save(const QUrl &file);
    bool syntax() const { return m_syntax; }
    bool style() const { return m_style; }
    bool authors() const { return m_authors; }
    bool spelling() const { return m_spelling; }
    bool active() const { return m_syntax || m_style || m_authors || m_spelling; }
    void setSyntax(bool enabled);
    void setStyle(bool enabled);
    void setAuthors(bool enabled);
    void setSpelling(bool enabled);
    void setLanguage(const QString &name);
    QStringList languages() const { return dictionaries.keys(); }
    QString language() const { return chosenLanguage; }
    QString authorshipStats() const { return stats; }
    QVariantMap shortcuts() const { return keys; }

    QList<Mark> marks(const QTextBlock &block, const QString &text);
    Q_INVOKABLE bool mark(int start, int end, int kind);
    Q_INVOKABLE int pasteAs(int start, int end, int kind);
    Q_INVOKABLE QVariantMap suggestionsAt(int position);
    Q_INVOKABLE void ignoreWord(const QString &word);

signals:
    void changed();
    void statsChanged();
    void shortcutsChanged();

private:
    void reload();
    void refreshStats();
    void remember();
    bool validRange(int start, int end) const;
    bool misspelled(const QString &word);
    QByteArray digest() const;
    Kind classify(const QString &word) const;
    QList<Mark> ranges() const;

    QPointer<QTextDocument> document;
    QMap<QString, QString> dictionaries;
    QString chosenLanguage;
    std::unique_ptr<Hunspell> dictionary;
    QHash<QString, bool> spellingCache;
    QSet<QString> ignored;
    QSet<QString> skip;
    QRegularExpression custom;
    QHash<QString, Kind> tags;
    QTimer statsTimer;
    QTimer configTimer;
    QFileSystemWatcher watcher;
    QVariantMap keys;
    QString stats;
    QString storage;
    QByteArray savedDigest;
    bool tracking = false;
    bool m_syntax = false;
    bool m_style = false;
    bool m_authors = false;
    bool m_spelling = false;
};
