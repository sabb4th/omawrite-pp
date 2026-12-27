#include "documentsession.h"
#include "backend.h"

#include <QtConcurrent/QtConcurrentRun>
#include <QTextBoundaryFinder>

DocumentBuffer::Change DocumentBuffer::update(const QString &next) {
    const int n = text.size(), m = next.size();
    int start = 0;
    while (start < qMin(n, m) && text.at(start) == next.at(start))
        ++start;
    if (start && start < n && text.at(start).isLowSurrogate())
        --start;
    int suffix = 0;
    while (suffix < qMin(n, m) - start && text.at(n - 1 - suffix) == next.at(m - 1 - suffix))
        ++suffix;
    if (suffix && text.at(n - suffix).isLowSurrogate())
        --suffix;
    Change change{start, n - start - suffix, next.mid(start, m - start - suffix)};
    if (change.removed || !change.inserted.isEmpty())
        text.replace(start, change.removed, change.inserted);
    return change;
}

DocumentAnalysis DocumentWorker::analyze(quint64 revision, const QString &text, bool preview, const QString &file) {
    DocumentAnalysis result;
    result.revision = revision;
    result.change = buffer.update(text);
    result.words = Backend::countWords(buffer.text);
    QTextBoundaryFinder chars(QTextBoundaryFinder::Grapheme, buffer.text);
    while (chars.toNextBoundary() >= 0)
        ++result.characters;

    static const QRegularExpression list(R"(^\s*(?:[-+*]|\d+[.)])\s)");
    static const QRegularExpression inclusion(
        R"(^/([^/\r\n].*\.(?:md|txt|csv|png|jpe?g|webp|gif|svg))$)",
        QRegularExpression::CaseInsensitiveOption);
    int fence = 0;
    QChar marker;
    int oldIndex = 0;
    const int delta = result.change.inserted.size() - result.change.removed;
    for (int pos = 0; pos <= buffer.text.size();) {
        int end = buffer.text.indexOf('\n', pos);
        if (end < 0)
            end = buffer.text.size();
        const int oldPos = pos <= result.change.start ? pos : pos - delta;
        while (oldIndex < previous.size() && previous.at(oldIndex).start < oldPos)
            ++oldIndex;
        const QStringView line = QStringView(buffer.text).mid(pos, end - pos);
        const auto trimmed = line.trimmed();
        PreviewBlock block{pos, PreviewBlock::Paragraph, {}, {}};
        // A fence change can invalidate the unchanged suffix. Re-evaluate fence
        // boundaries before reusing any of its inline token ranges.
        if (fence) {
            block.kind = PreviewBlock::Code;
            block.source = line.toString();
            if (MarkdownHighlighter::closesFence(block.source, fence, marker))
                fence = 0;
        } else if (oldIndex < previous.size() && previous.at(oldIndex).start == oldPos
                   && previous.at(oldIndex).kind != PreviewBlock::Code
                   && previous.at(oldIndex).source == line) {
            block = previous.at(oldIndex);
            block.start = pos;
        } else {
            block.source = line.toString();
            fence = MarkdownHighlighter::openingFenceLength(block.source);
            if (fence > 0) {
                marker = trimmed.front();
                block.kind = PreviewBlock::Code;
            } else {
                if (trimmed.isEmpty()) block.kind = PreviewBlock::Empty;
                else if (trimmed.startsWith('#')) block.kind = PreviewBlock::Heading;
                else if (trimmed.startsWith('>')) block.kind = PreviewBlock::Quote;
                else if (trimmed.startsWith('|')) block.kind = PreviewBlock::Table;
                else if (list.matchView(line).hasMatch()) block.kind = PreviewBlock::List;
                else if (inclusion.matchView(trimmed).hasMatch()) block.kind = PreviewBlock::Inclusion;
                block.tokens = MarkdownHighlighter::inlineMarkup(block.source);
            }
        }
        if (block.kind == PreviewBlock::Inclusion)
            result.inclusions.append(trimmed.mid(1).toString());
        result.blocks.append(std::move(block));
        pos = end + 1;
    }
    previous = result.blocks;
    if (preview) {
        const auto expanded = content.expand(text, file);
        result.page = PreviewBuilder::render(expanded.text, file);
        for (auto &piece : result.page)
            piece.start = expanded.sourceOffset(piece.start);
        result.dependencies = expanded.files;
        result.rendered = true;
    }
    return result;
}

DocumentSession::DocumentSession() {
    debounce.setSingleShot(true);
    debounce.setInterval(120);
    connect(&debounce, &QTimer::timeout, this, &DocumentSession::dispatch);
    connect(&watcher, &QFutureWatcher<DocumentAnalysis>::finished, this, [this] {
        busy = false;
        auto result = watcher.result();
        if (result.revision == m_revision) {
            m_latest = std::move(result);
            emit ready(m_revision);
        } else if (!debounce.isActive()) {
            dispatch();
        }
    });
}

void DocumentSession::configurePreview(bool enabled, const QString &file) {
    if (render == enabled && filePath == file)
        return;
    render = enabled;
    filePath = file;
    submit(pending, true);
}

void DocumentSession::submit(const QString &text, bool immediate) {
    ++m_revision;
    pending = text;
    if (immediate) {
        debounce.stop();
        dispatch();
    } else {
        debounce.start();
    }
}

void DocumentSession::dispatch() {
    if (busy)
        return;
    busy = true;
    // At most one job touches this buffer. It may outlive the window,
    // so capture no UI pointers.
    watcher.setFuture(QtConcurrent::run([worker = worker, rev = m_revision, text = pending, enabled = render, path = filePath] {
        return worker->analyze(rev, text, enabled, path);
    }));
}
