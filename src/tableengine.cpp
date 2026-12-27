#include "tableengine.h"
#include "markdownhighlighter.h"

#include <QCollator>
#include <QTextBlock>
#include <QTextBoundaryFinder>
#include <QTextDocument>
#include <algorithm>

namespace {
struct Row {
    QStringList cells;
    QList<int> start;
    QList<int> end;
    bool padded = false;
};

// Pipes in code spans and pipes escaped with an odd number of slashes
// belong to the cell, including the final pipe of a borderless row.
Row parse(const QString &line) {
    auto code = MarkdownHighlighter::codeSpans(line);
    QList<int> cuts;
    int run = 0;
    for (int i = 0; i < line.size(); ++i) {
        if (run < code.size() && i == code[run].start) {
            i += code[run++].length - 1;
        } else if (line[i] == '\\') {
            ++i;
        } else if (line[i] == '|') {
            cuts << i;
        }
    }
    Row row;
    if (cuts.isEmpty())
        return row;
    if (!line.left(cuts.first()).trimmed().isEmpty())
        cuts.prepend(-1);
    if (!line.mid(cuts.last() + 1).trimmed().isEmpty())
        cuts.append(line.size());
    for (int i = 1; i < cuts.size(); ++i) {
        const int left = cuts[i - 1] + 1, right = cuts[i];
        int start = left, end = right;
        while (start < right && line[start].isSpace()) ++start;
        while (end > start && line[end - 1].isSpace()) --end;
        if (start > left && (end < right || start == right))
            row.padded = true;
        if (start == right && start > left)
            start = end = left + 1;
        row.start << start;
        row.end << right;
        row.cells << line.mid(start, end - start);
    }
    return row;
}

int displayWidth(const QString &text) {
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    int width = 0;
    for (int pos = 0; pos >= 0 && pos < text.size(); pos = finder.toNextBoundary()) {
        const auto c = text.at(pos).unicode();
        width += (c >= 0x2e80 && c <= 0x9fff) || (c >= 0xac00 && c <= 0xd7af)
               || QChar::isHighSurrogate(c) || (c >= 0xff01 && c <= 0xff60) ? 2 : 1;
    }
    return width;
}

struct Table {
    int start = 0, end = 0;
    int row = 0, col = 0, offset = 0;
    bool separator = false, padded = true;
    QList<QStringList> rows;
    QStringList align;

    bool read(QTextDocument *doc, int position) {
        const auto here = doc->findBlock(position);
        if (!here.isValid() || !here.text().contains('|'))
            return false;
        auto first = here;
        while (first.previous().isValid() && first.previous().text().contains('|')
               && first.previous().userState() < MarkdownHighlighter::InsideFence)
            first = first.previous();
        static const QRegularExpression rule("^:?-{3,}:?$");
        for (; first.isValid() && first.position() <= here.position(); first = first.next()) {
            if (!first.next().isValid())
                return false;
            const auto header = parse(first.text());
            const auto sep = parse(first.next().text());
            if (header.cells.isEmpty() || sep.cells.size() != header.cells.size()
                || !std::all_of(sep.cells.cbegin(), sep.cells.cend(),
                                [](const QString &s) { return rule.match(s).hasMatch(); }))
                continue;
            padded = header.padded || sep.padded;
            start = first.position();
            for (const auto &s : sep.cells)
                align << (s.startsWith(':') ? (s.endsWith(':') ? "center" : "left")
                                            : (s.endsWith(':') ? "right" : "none"));
            break;
        }
        if (align.isEmpty())
            return false;
        for (auto b = first; b.isValid() && b.text().contains('|'); b = b.next()) {
            const auto parsed = parse(b.text());
            if (parsed.cells.isEmpty() || parsed.cells.size() > align.size())
                break;
            if (b == here) {
                separator = b == first.next();
                row = separator ? 0 : rows.size();
                const int local = position - b.position();
                while (col + 1 < parsed.cells.size() && local > parsed.end[col]) ++col;
                offset = qBound(0, local - parsed.start[col], int(parsed.cells[col].size()));
            }
            if (b != first.next()) {
                rows << parsed.cells;
                rows.last().resize(align.size());
            }
            end = b.position() + b.length() - 1;
        }
        return position <= end;
    }

    bool transform(const QString &action) {
        const int width = align.size(), height = rows.size();
        if (action == "auto")
            return !separator;
        separator = false;
        offset = 0;
        if (action == "next" || action == "previous" || action == "enter") {
            if (action == "previous") {
                if (row || col) {
                    if (--col < 0) { col = width - 1; --row; }
                }
            } else if (action == "enter") {
                ++row;
            } else if (++col == width) {
                col = 0;
                ++row;
            }
            if (row == height)
                rows.append(QStringList(width));
        } else if (action == "above" || action == "below") {
            row += action == "below";
            rows.insert(row, QStringList(width));
        } else if (action == "deleteRow" && height > 1) {
            rows.removeAt(row);
            row = qMin(height - 2, row);
        } else if (action == "up" || action == "down") {
            const int to = qBound(0, row + (action == "up" ? -1 : 1), height - 1);
            rows.swapItemsAt(row, to);
            row = to;
        } else if (action == "before" || action == "after") {
            col += action == "after";
            for (auto &r : rows) r.insert(col, QString());
            align.insert(col, "none");
        } else if (action == "deleteColumn" && width > 1) {
            for (auto &r : rows) r.removeAt(col);
            align.removeAt(col);
            col = qMin(width - 2, col);
        } else if (action == "moveLeft" || action == "moveRight") {
            const int to = qBound(0, col + (action == "moveLeft" ? -1 : 1), width - 1);
            for (auto &r : rows) r.swapItemsAt(col, to);
            align.swapItemsAt(col, to);
            col = to;
        } else if (action == "left" || action == "center" || action == "right" || action == "none") {
            align[col] = action;
        } else if (action == "ascending" || action == "descending") {
            QCollator collator;
            collator.setNumericMode(true);
            collator.setCaseSensitivity(Qt::CaseInsensitive);
            std::stable_sort(rows.begin() + 1, rows.end(), [&](const auto &a, const auto &b) {
                const int order = collator.compare(a[col], b[col]);
                return action == "ascending" ? order < 0 : order > 0;
            });
        } else if (action == "transpose") {
            QList<QStringList> result(width);
            for (const auto &r : std::as_const(rows))
                for (int c = 0; c < width; ++c)
                    result[c] << r[c];
            rows.swap(result);
            std::swap(row, col);
            align = QStringList(height, "none");
        } else if (action == "merge" && col + 1 < width) {
            rows[row][col] += "<br>" + rows[row][col + 1];
            rows[row][col + 1].clear();
        } else if (action == "split" && col + 1 < width && rows[row][col + 1].isEmpty()) {
            const int at = rows[row][col].indexOf("<br>");
            if (at < 0) return false;
            rows[row][col + 1] = rows[row][col].mid(at + 4);
            rows[row][col].truncate(at);
        } else if (action == "compact" || action == "padded") {
            padded = action == "padded";
        } else {
            return false;
        }
        return true;
    }

    void render(QTextDocument *doc, EditPlan &plan, bool select) const {
        QList<int> widths;
        for (const auto &a : align)
            widths << (a == "none" ? 3 : a == "center" ? 5 : 4);
        if (padded)
            for (const auto &r : rows)
                for (int i = 0; i < r.size(); ++i)
                    widths[i] = qMax(widths[i], displayWidth(r[i]));
        QString out;
        for (int n = 0; n <= rows.size(); ++n) {
            const int r = n == 0 ? 0 : n - 1;
            if (n) out += '\n';
            out += '|';
            for (int c = 0; c < align.size(); ++c) {
                if (padded) out += ' ';
                if (n == 1) {
                    QString rule(widths[c], '-');
                    if (align[c] == "left" || align[c] == "center") rule.front() = ':';
                    if (align[c] == "right" || align[c] == "center") rule.back() = ':';
                    out += rule;
                } else {
                    const auto &cell = rows[r][c];
                    if (r == row && c == col) {
                        const int base = start + out.size();
                        if (select) plan.select(base, base + cell.size());
                        else plan.caret(base + offset);
                    }
                    out += cell;
                    if (padded) out += QString(widths[c] - displayWidth(cell), ' ');
                }
                out += padded ? " |" : "|";
            }
        }
        QTextCursor original(doc);
        original.setPosition(start);
        original.setPosition(end, QTextCursor::KeepAnchor);
        if (original.selectedText().replace(QChar::ParagraphSeparator, '\n') != out)
            plan.replace(start, end, out);
    }
};
}

bool TableEngine::contains(QTextDocument *doc, int position) {
    return doc && Table().read(doc, position);
}

bool TableEngine::edit(QTextDocument *doc, int position, const QString &action, EditPlan &plan) {
    Table table;
    if (!table.read(doc, position) || !table.transform(action))
        return false;
    table.render(doc, plan, action != "auto");
    return action != "auto" || !plan.empty();
}
