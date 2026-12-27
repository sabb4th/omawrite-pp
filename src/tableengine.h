#pragma once
#include "editplan.h"

namespace TableEngine {
bool contains(QTextDocument *doc, int position);
bool edit(QTextDocument *doc, int position, const QString &action, EditPlan &plan);
}
