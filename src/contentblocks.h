#pragma once

#include <QCache>
#include <QStringList>

// One instance per document worker. The original text stays editable while
// consumers share a snapshot of its local, recursively expanded dependencies.
class ContentBlocks {
public:
    struct Result {
        QString text;
        QStringList files;
        // A whole inclusion maps to its marker in the top-level note.
        int sourceOffset(int expandedOffset) const;
    private:
        friend class ContentBlocks;
        struct Replacement { int start, length, sourceStart, sourceLength; };
        QList<Replacement> replacements;
    };

    Result expand(const QString &source, const QString &filePath);
    static QString localPath(const QString &root, const QString &folder, const QString &relative);
    static QString referenceFor(const QString &filePath, const QString &targetPath);

private:
    struct CachedText { qint64 size, modified, changed; QString text; };
    QCache<QString, CachedText> cache{8 * 1024 * 1024};
    struct State;
    QString expandLines(const QString &source, const QString &folder, State &state, bool top);
    QString includeFile(const QString &relative, const QString &folder, State &state);
};
