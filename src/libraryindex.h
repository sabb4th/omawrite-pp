#pragma once
#include <QStringList>
#include <QVariantList>

namespace LibraryIndex {
struct Scan {
    QStringList watched;
    bool ok = false;
};

struct Request {
    QString database;
    QStringList roots;
    QString folder;
    QString query;
    QString owner;
    int completion = 0; // 1 wiki, 2 tag, 3 relative path
};

struct Results {
    QVariantList rows;
    bool ok = false;
};

Scan refresh(const QString &database, const QStringList &roots);
Results search(const Request &request);
QVariantList headings(const QString &text);
QVariantMap move(const QString &text, int from, int to);
}
