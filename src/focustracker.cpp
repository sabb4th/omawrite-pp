#include "focustracker.h"

#include <QTextBlock>
#include <QTextBoundaryFinder>
#include <QTextDocument>

QPoint FocusTracker::range(const QTextDocument *document, int cursor, bool sentence) {
    if (!document)
        return {};
    const int position = qBound(0, cursor, document->characterCount() - 1);
    const QTextBlock block = document->findBlock(position);
    const int base = block.position();
    const int length = block.length() - 1;
    if (!sentence || !length)
        return {base, base + length};

    // Put a caret on the boundary in the next sentence, except at end of line.
    const QString text = block.text();
    QTextBoundaryFinder finder(QTextBoundaryFinder::Sentence, text);
    finder.setPosition(qMin(position - base, length - 1));
    if (!finder.isAtBoundary())
        finder.toPreviousBoundary();
    const int start = qMax(0, int(finder.position()));
    const int end = int(finder.toNextBoundary());
    return {base + start, base + (end < 0 ? length : end)};
}
