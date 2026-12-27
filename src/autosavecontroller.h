#pragma once

#include <QObject>
#include <QTimer>

class AutoSaveController : public QObject {
    Q_OBJECT
public:
    explicit AutoSaveController(int idleMs = 5000, int limitMs = 30000, int retryMs = 1000);
    void schedule();
    void stop();
    void setComposing(bool composing) { m_composing = composing; }
    bool isActive() const { return idle.isActive() || deadline.isActive() || retry.isActive(); }
signals:
    void due();
private:
    void attempt();
    QTimer idle, deadline, retry;
    bool m_composing = false;
};

namespace CursorStore {
int read(const QString &path, int maximum);
void write(const QString &path, int position);
}
