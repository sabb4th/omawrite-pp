#pragma once

#include <QList>
#include <QStringList>

struct PreviewPiece {
    int start;
    QString html;
};

class PreviewBuilder {
public:
    // Offsets are UTF-16 indices in the expanded Markdown.
    static QList<PreviewPiece> render(const QString &expanded, const QString &filePath,
                                      QStringList *dependencies = nullptr);
};
