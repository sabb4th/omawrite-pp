#include "typographylayout.h"
#include "markdownhighlighter.h"

#include <QAbstractTextDocumentLayout>
#include <QFontDatabase>
#include <QFontInfo>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>

QString TypographyLayout::proportionalFamily() {
    for (const auto &family : {QStringLiteral("IBM Plex Sans"), QStringLiteral("Noto Sans"),
                               QStringLiteral("Liberation Sans")}) {
        if (QFontDatabase::hasFamily(family))
            return family;
    }
    return QFontInfo(QFont(QStringLiteral("sans-serif"))).family();
}

bool TypographyLayout::tiledDesktop(const QString &desktop) {
    const auto names = desktop.toLower().split(QLatin1Char(':'));
    return names.contains(QStringLiteral("hyprland")) || names.contains(QStringLiteral("i3"));
}

int TypographyLayout::prefixLength(const QString &text) {
    // Indented items retain their nesting. A rule made of spaced dashes
    // or stars is a block of its own, even though it starts like a list.
    static const QRegularExpression marker(QStringLiteral(
        R"(^(?:#{1,6}|>+|(?:[-+*]|[0-9]{1,9}[.)])(?: +\[[ xX]\])?) +)"));
    const auto match = marker.match(text);
    if (!match.hasMatch() || MarkdownHighlighter::isThematicBreak(text))
        return 0;
    return int(match.capturedLength());
}

void TypographyLayout::alignMarkers(QTextDocument *document, qreal top, qreal height, qreal gutter) {
    if (!document || height <= 0)
        return;

    if (document->indentWidth() != gutter)
        document->setIndentWidth(gutter);
    if (document->isEmpty())
        return;

    // Move only the first visual line, using its shaped glyph advances.
    // No document formats or extra undo commands are created by a reflow.
    auto *layout = document->documentLayout();
    const int first = layout->hitTest(QPointF(0, qMax(0.0, top)), Qt::FuzzyHit);
    for (auto block = document->findBlock(qMax(0, first)); block.isValid(); block = block.next()) {
        if (layout->blockBoundingRect(block).top() > top + height)
            break;
        if (block.userState() >= MarkdownHighlighter::InsideFence
                || block.previous().userState() >= MarkdownHighlighter::InsideFence
                || block.layout()->lineCount() == 0)
            continue;
        const int count = prefixLength(block.text());
        if (!count)
            continue;
        auto line = block.layout()->lineAt(0);
        if (line.textLength() < count)
            continue;
        const qreal advance = line.cursorToX(count) - line.cursorToX(0);
        const qreal body = block.textDirection() == Qt::RightToLeft ? 0 : gutter;
        const qreal target = body - qBound(-gutter, advance, gutter);
        if (qAbs(line.x() - target) >= 0.02) {
            line.setPosition(QPointF(target, line.y()));
            layout->updateBlock(block);
        }
    }
}
