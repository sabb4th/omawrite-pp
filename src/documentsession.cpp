#include "documentsession.h"
#include "backend.h"

#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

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
    text = next; // Share the immutable snapshot instead of copying its suffix.
    return change;
}

// A blank line on both sides makes a single-line paragraph or ATX heading
// independent of its neighbours. Never split lists, tables, definitions,
// quotes, fenced code or a document that depends on another file.
static bool patchProse(const QString &before, const QString &after, int first, int oldEnd,
                       QList<PreviewPiece> &page) {
    if (page.isEmpty() || (first && (first < 2 || before.at(first - 2) != '\n'))
            || (oldEnd < before.size() && before.at(oldEnd) != '\n'))
        return false;
    const int end = oldEnd - (oldEnd > first && before.at(oldEnd - 1) == '\n');
    const int newEnd = end + after.size() - before.size();
    if (newEnd <= first || end <= first)
        return false;
    const QString oldLine = before.mid(first, end - first);
    const QString newLine = after.mid(first, newEnd - first);
    static const QRegularExpression prose(QStringLiteral(
        R"(\A(?:#{1,6} +)?\p{L}[^\[\]\r\n]*\z)"));
    if (!prose.match(oldLine).hasMatch() || !prose.match(newLine).hasMatch())
        return false;

    const auto it = std::lower_bound(page.cbegin(), page.cend(), first,
        [](const PreviewPiece &p, int pos) { return p.start < pos; });
    if (it == page.cend() || it->start != first || (it + 1 != page.cend() && (it + 1)->start < oldEnd))
        return false;
    const auto oldPiece = PreviewBuilder::render(oldLine, {});
    if (oldPiece.size() != 1 || oldPiece.front().html != it->html)
        return false;
    const auto replacement = PreviewBuilder::render(newLine, {});
    if (replacement.size() != 1)
        return false;

    const int index = it - page.cbegin();
    page[index].html = replacement.first().html;
    const int delta = after.size() - before.size();
    if (delta)
        for (int i = index + 1; i < page.size(); ++i)
            page[i].start += delta;
    return true;
}

DocumentAnalysis DocumentWorker::analyze(quint64 revision, const QString &text, bool preview, const QString &file) {
    using Clock = DocumentAnalysis::Clock;
    DocumentAnalysis result;
    result.started = Clock::now();
    result.revision = revision;
    const QString before = buffer.text;
    result.change = buffer.update(text);
    const auto &edit = result.change;
    const int delta = edit.inserted.size() - edit.removed;
    const int first = edit.start ? before.lastIndexOf('\n', edit.start - 1) + 1 : 0;
    int oldEnd = before.indexOf('\n', edit.start + edit.removed);
    oldEnd = oldEnd < 0 ? before.size() : oldEnd + 1;
    const bool changed = edit.removed || !edit.inserted.isEmpty();
    if (changed) {
        // Recount whole affected lines, including the LF in a CRLF pair.
        // This keeps word joiners, combining marks and emoji in context.
        const auto oldStats = Backend::statistics(before.mid(first, oldEnd - first));
        const auto newStats = Backend::statistics(text.mid(first, oldEnd - first + delta));
        words += newStats.words - oldStats.words;
        characters += newStats.characters - oldStats.characters;
    }
    result.words = words;
    result.characters = characters;
    result.counted = Clock::now();
    static const QRegularExpression list(R"(^\s*(?:[-+*]|\d+[.)])\s)");
    static const QRegularExpression inclusion(
        R"(^/([^/\r\n].*\.(?:md|txt|csv|png|jpe?g|webp|gif|svg))$)",
        QRegularExpression::CaseInsensitiveOption);
    int fence = 0;
    QChar marker;
    int oldIndex = 0;
    result.blocks.reserve(previous.size());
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
    result.classified = Clock::now();
    if (preview) {
        result.expanded = Clock::now();
        result.incremental = changed && file == previousFile
            && !edit.inserted.contains('\n')
            && !QStringView(before).mid(edit.start, edit.removed).contains('\n')
            && patchProse(before, text, first, oldEnd, previousPage);
        if (result.incremental) {
            result.page = previousPage;
        } else {
            ContentBlocks::Result expanded;
            if (text.contains('/'))
                expanded = content.expand(text, file);
            else
                expanded.text = text;
            result.dependencies = expanded.files;
            result.expanded = Clock::now();
            result.page = PreviewBuilder::render(expanded.text, file, &result.dependencies);
            for (auto &piece : result.page)
                piece.start = expanded.sourceOffset(piece.start);
            previousFile = file;
            if (result.dependencies.isEmpty() && expanded.text == text)
                previousPage = result.page;
            else
                previousPage = {};
        }
        result.rendered = true;
    } else {
        previousPage = {};
    }
    result.finished = Clock::now();
    return result;
}

DocumentSession::DocumentSession() {
    debounce.setSingleShot(true);
    previewDeadline.setSingleShot(true);
    previewDeadline.setInterval(220);
    connect(&previewDeadline, &QTimer::timeout, this, [this] {
        debounce.stop();
        dispatch();
    });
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
        previewDeadline.stop();
        dispatch();
    } else {
        debounce.start(render ? 65 : 120);
        // While typing continuously, publish periodically instead of
        // indefinitely postponing the preview until the user stops.
        if (render && !previewDeadline.isActive())
            previewDeadline.start();
    }
}

void DocumentSession::dispatch() {
    if (busy)
        return;
    previewDeadline.stop();
    busy = true;
    // At most one job touches this buffer. It may outlive the window,
    // so capture no UI pointers.
    watcher.setFuture(QtConcurrent::run([worker = worker, rev = m_revision, text = pending, enabled = render, path = filePath] {
        return worker->analyze(rev, text, enabled, path);
    }));
}
