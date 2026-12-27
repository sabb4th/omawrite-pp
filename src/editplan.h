#pragma once
#include <QList>
#include <QPoint>
#include <QString>

class QTextDocument;

// All offsets refer to the same original UTF-16 text. Selection positions
// explicitly supplied by a command refer to the final document.
class EditPlan {
public:
    void replace(int start, int end, const QString &text);
    void select(int anchor, int cursor) { selection = QPoint(anchor, cursor); }
    void caret(int position) { select(position, position); }
    bool empty() const { return steps.isEmpty(); }
    int map(int position) const;
    QPoint apply(QTextDocument *doc, QPoint before, bool joinPrevious = false) const;
private:
    struct Step { int start, end; QString text; };
    QList<Step> steps;
    QPoint selection{-1, -1};
};
