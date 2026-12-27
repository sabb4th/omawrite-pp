#pragma once

#include "previewbuilder.h"
#include <QObject>

class PreviewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
    int count() const { return current.size(); }
    int revision() const { return latest; }
    void publish(const QList<PreviewPiece> &pieces);
    Q_INVOKABLE int indexAt(int position) const;
    Q_INVOKABLE int position(int index) const;
    Q_INVOKABLE QString packet(int displayed) const;
signals:
    void changed();
private:
    QList<PreviewPiece> current, previous;
    int latest = 0;
};
