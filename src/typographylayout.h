#pragma once

#include <QString>

class QTextDocument;

namespace TypographyLayout {
QString proportionalFamily();
bool tiledDesktop(const QString &desktop);
int prefixLength(const QString &text);
void alignMarkers(QTextDocument *document, qreal top, qreal height, qreal gutter);
}
