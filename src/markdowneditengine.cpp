#include "markdowneditengine.h"
#include "markdownhighlighter.h"
#include "tableengine.h"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTextBlock>

namespace {
const QPoint ignored{-1, -1};
const QRegularExpression taskPattern(R"(^\s*(?:[-*+]|\d+[.)])\s+(\[[ xX]\])(?:\s|$))");

bool fenced(const QTextBlock &block) {
    return block.userState() >= MarkdownHighlighter::InsideFence
        || block.previous().userState() >= MarkdownHighlighter::InsideFence;
}

namespace InlineMarkerController {
bool toggle(const QString &text, int from, int to, const QString &left, EditPlan &plan) {
    if (left.isEmpty()) return false;
    const QString right = left == "[[" ? "]]" : left;
    int a = from, b = to;
    while (a < b && text[a].isSpace()) ++a;
    while (b > a && text[b - 1].isSpace()) --b;
    if (a >= left.size() && text.mid(a - left.size(), left.size()) == left
            && text.mid(b, right.size()) == right) {
        a -= left.size();
        b += right.size();
    }
    const auto selected = text.mid(a, b - a);
    if (selected.size() >= left.size() + right.size()
            && selected.startsWith(left) && selected.endsWith(right)) {
        const auto inside = selected.mid(left.size(), selected.size() - left.size() - right.size());
        plan.replace(a, b, inside);
        plan.select(a, a + inside.size());
    } else {
        plan.replace(a, b, left + selected + right);
        plan.select(a + left.size(), b + left.size());
    }
    return true;
}

bool paste(const QString &text, int a, int b, QString value, EditPlan &plan) {
    if (value.isEmpty()) return false;
    value.replace("\r\n", "\n").replace('\r', '\n');
    if (!value.contains('\n')) {
        const QString markers = "*_~`=$";
        const bool inside = a > 0 && b < text.size() && markers.contains(text[a - 1])
                            && text[a - 1] == text[b];
        if (inside && !value.trimmed().isEmpty())
            value = value.trimmed();
        if (a < b && !text.mid(a, b - a).trimmed().isEmpty()) {
            if (text[a].isSpace() && !value.front().isSpace()) value.prepend(text[a]);
            if (text[b - 1].isSpace() && !value.back().isSpace()) value.append(text[b - 1]);
        }
    }
    plan.replace(a, b, value);
    plan.caret(a + value.size());
    return true;
}
}

bool formatBlocks(QTextDocument *doc, int start, int end, const QString &command,
                  const QString &value, EditPlan &plan) {
    auto first = doc->findBlock(start);
    const auto last = doc->findBlock(qMax(start, end - 1));
    static const QRegularExpression heading(R"(^#{1,6} +)");
    static const QRegularExpression alert(R"(^> \[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]$)");
    const auto prefix = command == "heading" ? QString(qBound(1, value.toInt(), 6), '#') + " " : "> ";
    bool remove = true;
    for (auto b = first; b.isValid() && b.position() <= last.position(); b = b.next()) {
        if (fenced(b)) return false;
        if (!b.text().startsWith(prefix)) remove = false;
    }
    if (command == "alert") {
        const QString title = "> [!" + value + "]";
        if (!alert.match(title).hasMatch()) return false;
        if (first.previous().isValid() && first.text().startsWith("> ")
                && alert.match(first.previous().text()).hasMatch())
            first = first.previous();
        if (alert.match(first.text()).hasMatch()) {
            if (first.text() != title) {
                plan.replace(first.position(), first.position() + first.length() - 1, title);
                return true;
            }
            plan.replace(first.position(), first.position() + first.text().size()
                        + int(first.next().isValid()), {});
            first = first.next();
            remove = true;
        } else {
            plan.replace(first.position(), first.position(), title + "\n");
            remove = false;
        }
    }
    for (auto b = first; b.isValid() && b.position() <= last.position(); b = b.next()) {
        const int p = b.position();
        if (remove && b.text().startsWith(prefix))
            plan.replace(p, p + prefix.size(), {});
        else if (!remove && command == "heading")
            plan.replace(p, p + qMax(0, int(heading.match(b.text()).capturedLength())), prefix);
        else if (!remove && !b.text().startsWith(prefix))
            plan.replace(p, p, prefix);
    }
    return true;
}
}

bool SnippetEngine::expand(const QString &prefix, int offset, EditPlan &plan) {
    static const QRegularExpression trigger(R"((?:^|\s)(;[\p{L}\d_-]+)$)");
    const auto match = trigger.match(prefix);
    if (!match.hasMatch()) return false;
    const QString name = match.captured(1);
    const auto now = QDateTime::currentDateTime();
    static const QHash<QString, QString> defaults{
        {";data", "{{date}}"}, {";date", "{{date}}"}, {";hora", "{{time}}"}, {";time", "{{time}}"},
        {";link", "[${1:Texto}](${2:https://})${0}"},
        {";nota", "## ${1:Título} · {{date}}\n\n${2:Texto}${0}"},
        {";tabela", "| ${1:A} | ${2:B} |\n| --- | --- |\n| ${3:1} | ${4:2} |${0}"}};
    QString body = defaults.value(name);
    QFile file(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/snippets.json");
    if (file.open(QIODevice::ReadOnly) && file.size() <= 262144) {
        const auto custom = QJsonDocument::fromJson(file.readAll()).object();
        body = custom.value(name).toString(body);
    }
    if (body.isEmpty()) return false;
    body.replace("{{date}}", now.date().toString(Qt::ISODate))
        .replace("{{time}}", now.time().toString("HH:mm"));
    static const QRegularExpression field(R"(\$\{(\d+)(?::([^}]*))?\})");
    auto matches = field.globalMatch(body);
    const int base = offset + match.capturedStart(1);
    int prev = 0;
    QMultiMap<int, QPoint> targets;
    QString result;
    while (matches.hasNext()) {
        const auto part = matches.next();
        result += body.mid(prev, part.capturedStart() - prev);
        const int start = base + result.size();
        result += part.captured(2);
        const int index = part.captured(1).toInt();
        targets.insert(index == 0 ? INT_MAX : index, QPoint(start, base + result.size()));
        prev = part.capturedEnd();
    }
    result += body.mid(prev);
    plan.replace(base, offset + prefix.size(), result);
    fields = targets.values();
    active = 0;
    if (fields.isEmpty()) plan.caret(base + result.size());
    else plan.select(fields.first().x(), fields.first().y());
    return true;
}

bool SnippetEngine::move(int start, int end, bool back, EditPlan &plan) {
    if (fields.isEmpty()) return false;
    if (start < fields[active].x() || end > fields[active].y()) {
        cancel();
        return false;
    }
    if (!back && active + 1 == fields.size()) {
        plan.caret(fields.last().y());
        cancel();
    } else {
        active = qMax(0, active + (back ? -1 : 1));
        plan.select(fields[active].x(), fields[active].y());
        if (active == fields.size() - 1 && fields[active].x() == fields[active].y())
            cancel();
    }
    return true;
}

void SnippetEngine::change(int position, int removed, int added) {
    if (fields.isEmpty()) return;
    if (position < fields[active].x() || position + removed > fields[active].y()) {
        cancel();
        return;
    }
    const int delta = added - removed;
    for (int i = 0; i < fields.size(); ++i) {
        if (i == active) fields[i].ry() += delta;
        else if (fields[i].x() >= position + removed) fields[i] += QPoint(delta, delta);
    }
}

void MarkdownEditEngine::attach(QTextDocument *document) {
    if (doc) disconnect(doc, nullptr, this, nullptr);
    doc = document;
    reset();
    connect(doc, &QTextDocument::undoCommandAdded, this, [this] {
        const int depth = doc->availableUndoSteps();
        history.erase(history.lowerBound(depth), history.end());
        formatGroups.erase(formatGroups.lowerBound(depth), formatGroups.end());
    });
    connect(doc, &QTextDocument::contentsChange, this, [this](int pos, int removed, int added) {
        if (!expanding) snippets.change(pos, removed, added);
        if (!doc->isUndoRedoEnabled()) {
            reset();
            return;
        }
        if (automatic.isEmpty()) return;
        QMap<int, QChar> shifted;
        for (auto it = automatic.cbegin(); it != automatic.cend(); ++it) {
            if (it.key() >= pos && it.key() < pos + removed) continue;
            const int at = it.key() < pos ? it.key() : it.key() + added - removed;
            if (at >= 0 && at < doc->characterCount() - 1 && doc->characterAt(at) == it.value())
                shifted.insert(at, it.value());
        }
        automatic.swap(shifted);
    });
}

void MarkdownEditEngine::reset() {
    history.clear();
    formatGroups.clear();
    automatic.clear();
    snippets.cancel();
}

bool MarkdownEditEngine::betweenTableEdits() const {
    if (!doc || !doc->isRedoAvailable()) return false;
    const int depth = doc->availableUndoSteps();
    const auto next = formatGroups.upperBound(depth);
    return next != formatGroups.cend() && next.value() == depth;
}

QPoint MarkdownEditEngine::undoSelection() const {
    return doc ? history.value(doc->availableUndoSteps(), ignored) : ignored;
}

QPoint MarkdownEditEngine::commit(const EditPlan &plan, QPoint before, bool join) {
    const int depth = doc->availableUndoSteps();
    const auto prior = join ? history.value(depth, ignored) : before;
    const auto result = plan.apply(doc, before, join);
    const int after = doc->availableUndoSteps();
    if (!plan.empty() && result != ignored && after > depth) {
        if (prior != ignored)
            history.insert(after, prior);
        // Qt can join an explicit edit block, but a native TextEdit
        // keystroke may stay separate. Remember that boundary both ways.
        if (join)
            formatGroups.insert(after, depth);
    }
    return result;
}

void MarkdownEditEngine::replaceRange(int start, int end, const QString &text, int anchor, int cursor) {
    if (!doc || m_composing) return;
    EditPlan plan;
    plan.replace(start, end, text);
    commit(plan, {anchor, cursor});
}

bool MarkdownEditEngine::inTable(int position) const {
    return doc && !fenced(doc->findBlock(position)) && TableEngine::contains(doc, position);
}

int MarkdownEditEngine::taskAt(int pos) const {
    if (!doc) return -1;
    const auto block = doc->findBlock(pos);
    if (!block.isValid() || fenced(block)) return -1;
    const auto match = taskPattern.match(block.text());
    if (!match.hasMatch()) return -1;
    const int at = block.position() + match.capturedStart(1);
    return pos >= at && pos <= at + 2 ? at + 1 : -1;
}

QPoint MarkdownEditEngine::edit(const QString &command, const QString &value, int anchor, int cursor) {
    const int a = qMin(anchor, cursor), b = qMax(anchor, cursor);
    if (!doc || m_composing || a < 0 || b >= doc->characterCount()) return ignored;
    const auto block = doc->findBlock(a);
    const int base = block.position();
    const auto line = block.text();
    const auto prefix = line.left(a - base);
    const QPoint before(anchor, cursor);
    EditPlan plan;
    if (command == "cancel") {
        const bool active = snippets.activeField();
        snippets.cancel();
        return active ? QPoint(cursor, cursor) : ignored;
    }
    if (command == "tab" && snippets.move(a, b, value == "back", plan))
        return commit(plan, before);
    if (fenced(block)) return ignored;
    if ((command == "tab" || command == "space") && value != "back" && a == b
            && snippets.expand(prefix, base, plan)) {
        expanding = true;
        auto result = commit(plan, before);
        expanding = false;
        return result;
    }
    if (command == "table" || command == "tab" || command == "enter") {
        if (command == "table" && value == "insert") {
            const QString lead = prefix.isEmpty() ? "" : "\n\n";
            const QString tail = b == base + line.size() ? "" : "\n\n";
            plan.replace(a, b, lead + "| A   | B   |\n| --- | --- |\n|     |     |" + tail);
            plan.select(a + lead.size() + 2, a + lead.size() + 3);
        } else {
            const QString op = command == "enter" ? "enter" : command == "tab"
                              ? (value == "back" ? "previous" : "next") : value;
            if (op == "auto" && (snippets.activeField() || a != b || !doc->isUndoAvailable()
                                 || doc->isRedoAvailable())) return ignored;
            if (!TableEngine::edit(doc, cursor, op, plan)) return ignored;
            return commit(plan, before, op == "auto");
        }
    } else if (command == "task") {
        const int at = taskAt(value.toInt());
        if (at < 0) return ignored;
        plan.replace(at, at + 1, doc->characterAt(at) == ' ' ? "x" : " ");
        plan.select(anchor, cursor);
    } else if (command == "heading" || command == "quote" || command == "alert") {
        if (!formatBlocks(doc, a, b, command, value, plan)) return ignored;
    } else if (command == "wrap" || command == "paste") {
        QString text = doc->toRawText();
        text.replace(QChar::ParagraphSeparator, '\n');
        if (command == "wrap") {
            if (!InlineMarkerController::toggle(text, a, b, value, plan)) return ignored;
        } else if (!InlineMarkerController::paste(text, a, b, value, plan)) {
            return ignored;
        }
    } else if (command == "backspace") {
        if (a != b || !a || !automatic.contains(a)) return ignored;
        const QString opens = "([{\"'*_`$";
        const QString closes = ")]}\"'*_`$";
        const int index = opens.indexOf(doc->characterAt(a - 1));
        if (index < 0 || closes[index] != automatic[a]) return ignored;
        plan.replace(a - 1, a + 1, {});
        plan.caret(a - 1);
    } else if (command == "space") {
        // A leading star followed by Space starts a list, not emphasis.
        if (a != b || automatic.value(a) != '*' || prefix.trimmed() != "*") return ignored;
        plan.replace(a, a + 1, " ");
        plan.caret(a + 1);
    } else if (command == "pair") {
        if (value.size() != 1) return ignored;
        const QChar key = value[0];
        const QChar last = a > base ? doc->characterAt(a - 1) : QChar();
        const QChar next = doc->characterAt(b);
        const bool doubleStar = (key == '*' || key == '_') && last == key && next == key
                                && !prefix.endsWith(QString(2, key));
        if (a == b && automatic.value(a) == key && !doubleStar) {
            automatic.remove(a);
            return {a + 1, a + 1};
        }
        const QString opens = "([{\"'*_`$";
        const QString closes = ")]}\"'*_`$";
        const int index = opens.indexOf(key);
        if (index < 0 || last == '\\') return ignored;
        if (a == b) {
            if (last.isLetterOrNumber() && index >= 3) return ignored;
            if (next.isLetterOrNumber() || next == '_') return ignored;
            if (key == '`' && prefix.endsWith('`')) return ignored;
            for (const auto &code : MarkdownHighlighter::codeSpans(line))
                if (a - base > code.start && a - base < code.start + code.length) return ignored;
        }
        plan.replace(a, a, key);
        plan.replace(b, b, closes[index]);
        plan.select(anchor + 1, cursor + 1);
        const auto after = commit(plan, before);
        if (a == b && after != ignored)
            automatic.insert(a + 1, closes[index]);
        return after;
    } else {
        return ignored;
    }
    return commit(plan, before);
}
