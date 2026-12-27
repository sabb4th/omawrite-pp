#pragma once
#include "editplan.h"
#include <QObject>
#include <QMap>
#include <QPointer>
#include <QTextDocument>

class SnippetEngine {
public:
    bool expand(const QString &prefix, int offset, EditPlan &plan);
    bool move(int start, int end, bool back, EditPlan &plan);
    void change(int position, int removed, int added);
    bool activeField() const { return !fields.isEmpty(); }
    void cancel() { fields.clear(); }
private:
    QList<QPoint> fields;
    int active = 0;
};

class MarkdownEditEngine : public QObject {
    Q_OBJECT
public:
    void attach(QTextDocument *document);
    void reset();
    Q_INVOKABLE QPoint edit(const QString &command, const QString &value, int anchor, int cursor);
    Q_INVOKABLE void replaceRange(int start, int end, const QString &text, int anchor, int cursor);
    Q_INVOKABLE QPoint undoSelection() const;
    Q_INVOKABLE bool betweenTableEdits() const;
    Q_INVOKABLE bool inTable(int position) const;
    Q_INVOKABLE int taskAt(int position) const;
    void setComposing(bool composing) { m_composing = composing; }
private:
    QPoint commit(const EditPlan &plan, QPoint before, bool join = false);
    QPointer<QTextDocument> doc;
    QMap<int, QPoint> history;
    QMap<int, int> formatGroups;
    QMap<int, QChar> automatic;
    SnippetEngine snippets;
    bool expanding = false;
    bool m_composing = false;
};
