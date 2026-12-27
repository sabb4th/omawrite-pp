#include "previewmodel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

void PreviewModel::publish(const QList<PreviewPiece> &pieces) {
    previous = std::move(current);
    current = pieces;
    ++latest;
    emit changed();
}

int PreviewModel::indexAt(int offset) const {
    const auto next = std::upper_bound(current.cbegin(), current.cend(), offset,
        [](int pos, const PreviewPiece &piece) { return pos < piece.start; });
    return qMax(0, int(next - current.cbegin()) - 1);
}

int PreviewModel::position(int index) const {
    return index < 0 || index >= count() ? 0 : current[index].start;
}

QString PreviewModel::packet(int displayed) const {
    // Compare with the last *published* page. If the browser missed a page
    // (or reloaded), replace everything instead of applying an unrelated diff.
    const bool patch = displayed >= 0 && displayed == latest - 1;
    int prefix = 0, suffix = 0;
    if (patch) {
        const int overlap = qMin(count(), int(previous.size()));
        while (prefix < overlap && previous[prefix].html == current[prefix].html)
            ++prefix;
        while (prefix + suffix < overlap &&
                previous[previous.size() - 1 - suffix].html == current[count() - 1 - suffix].html)
            ++suffix;
    }
    QJsonArray body;
    for (int i = prefix; i < count() - suffix; ++i)
        body.append(current[i].html);
    const QJsonObject data{{"base", patch ? displayed : -1}, {"revision", latest},
        {"start", prefix}, {"removed", patch ? int(previous.size()) - prefix - suffix : 0}, {"html", body}};
    return QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
}
