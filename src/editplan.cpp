#include "editplan.h"
#include <QTextCursor>
#include <QTextDocument>
#include <algorithm>

void EditPlan::replace(int start, int end, const QString &text) {
    auto pos = std::upper_bound(steps.begin(), steps.end(), start,
                                [](int index, const Step &step) { return index < step.start; });
    steps.insert(pos, Step{start, end, text});
}

int EditPlan::map(int position) const {
    int delta = 0;
    for (const auto &step : steps) {
        if (position < step.start)
            break;
        if (position < step.end)
            return step.start + delta + qMin(position - step.start, int(step.text.size()));
        delta += step.text.size() - (step.end - step.start);
    }
    return position + delta;
}

QPoint EditPlan::apply(QTextDocument *doc, QPoint before, bool joinPrevious) const {
    if (!doc)
        return {-1, -1};
    int previous = 0;
    const int length = doc->characterCount() - 1;
    const auto splitsPair = [doc](int pos) {
        return pos > 0 && doc->characterAt(pos).isLowSurrogate()
                       && doc->characterAt(pos - 1).isHighSurrogate();
    };
    for (const auto &step : steps) {
        if (step.start < previous || step.end < step.start || step.end > length
                || splitsPair(step.start) || splitsPair(step.end))
            return {-1, -1};
        previous = step.end;
    }
    if (!steps.isEmpty()) {
        QTextCursor edit(doc);
        if (joinPrevious && doc->isUndoAvailable())
            edit.joinPreviousEditBlock();
        else
            edit.beginEditBlock();
        for (auto it = steps.crbegin(); it != steps.crend(); ++it) {
            edit.setPosition(it->start);
            edit.setPosition(it->end, QTextCursor::KeepAnchor);
            edit.insertText(it->text);
        }
        edit.endEditBlock();
    }
    const auto result = selection.x() < 0 ? QPoint(map(before.x()), map(before.y())) : selection;
    const int last = doc->characterCount() - 1;
    return {qBound(0, result.x(), last), qBound(0, result.y(), last)};
}
