#pragma once

#include <QPoint>
class QTextDocument;

namespace FocusTracker {
// The two coordinates are UTF-16 offsets in the editor, end exclusive.
QPoint range(const QTextDocument *document, int cursor, bool sentence);
}
