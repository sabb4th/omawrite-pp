#pragma once

#include "markdownhighlighter.h"
#include "contentblocks.h"
#include "previewbuilder.h"
#include <QFutureWatcher>
#include <QTimer>
#include <chrono>
#include <memory>

struct DocumentBuffer {
    struct Change {
        int start = 0;
        int removed = 0;
        QString inserted;
    };
    QString text;
    Change update(const QString &next);
};

struct PreviewBlock {
    enum Kind { Paragraph, Empty, Heading, Code, Quote, List, Table, Inclusion };
    int start;
    Kind kind;
    QString source;
    QList<MarkdownHighlighter::InlineMarkup> tokens;
};

struct DocumentAnalysis {
    using Clock = std::chrono::steady_clock;
    Clock::time_point started, counted, classified, expanded, finished;
    quint64 revision = 0;
    int words = 0;
    int characters = 0;
    DocumentBuffer::Change change;
    QList<PreviewBlock> blocks;
    QStringList inclusions;
    QStringList dependencies;
    QList<PreviewPiece> page;
    bool rendered = false;
    bool incremental = false;
};

class DocumentWorker {
public:
    DocumentAnalysis analyze(quint64 revision, const QString &text, bool preview = false, const QString &file = {});
private:
    ContentBlocks content;
    DocumentBuffer buffer;
    QList<PreviewBlock> previous;
    QList<PreviewPiece> previousPage;
    QString previousFile;
    int words = 0;
    int characters = 0;
};

class DocumentSession : public QObject {
    Q_OBJECT
public:
    DocumentSession();
    void configurePreview(bool enabled, const QString &file);
    void submit(const QString &text, bool immediate = false);
    quint64 revision() const { return m_revision; }
    const DocumentAnalysis &latest() const { return m_latest; }
signals:
    void ready(quint64 revision);
private:
    friend class OmawriteTest;
    void dispatch();
    QFutureWatcher<DocumentAnalysis> watcher;
    QTimer debounce;
    QTimer previewDeadline;
    std::shared_ptr<DocumentWorker> worker = std::make_shared<DocumentWorker>();
    quint64 m_revision = 0;
    bool busy = false;
    bool render = false;
    QString filePath;
    QString pending;
    DocumentAnalysis m_latest;
};
