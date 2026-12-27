#include "autosavecontroller.h"

#include <QFileInfo>
#include <QSettings>
#include <QUrl>
#ifdef Q_OS_LINUX
#include <sys/xattr.h>
#endif

AutoSaveController::AutoSaveController(int idleMs, int limitMs, int retryMs) {
    for (auto *timer : {&idle, &deadline, &retry}) {
        timer->setSingleShot(true);
        timer->setTimerType(Qt::PreciseTimer);
        connect(timer, &QTimer::timeout, this, &AutoSaveController::attempt);
    }
    idle.setInterval(idleMs);
    deadline.setInterval(limitMs);
    retry.setInterval(retryMs);
}

void AutoSaveController::schedule() {
    if (retry.isActive())
        return;
    idle.start();
    if (!deadline.isActive())
        deadline.start();
}

void AutoSaveController::stop() {
    idle.stop();
    deadline.stop();
    retry.stop();
}

void AutoSaveController::attempt() {
    stop();
    if (m_composing)
        retry.start();
    else
        emit due();
}

namespace {
constexpr auto attribute = "user.net.omawrite.editingPosition";
QString key(const QString &path) {
    return "cursor/" + QString::fromLatin1(QUrl::toPercentEncoding(QFileInfo(path).absoluteFilePath()));
}
}

int CursorStore::read(const QString &path, int maximum) {
    if (path.isEmpty())
        return 0;
    QByteArray value = QSettings().value(key(path)).toByteArray();
#ifdef Q_OS_LINUX
    char bytes[32];
    if (value.isEmpty()) {
        const auto n = getxattr(QFile::encodeName(path), attribute, bytes, sizeof(bytes));
        if (n > 0)
            value = QByteArray(bytes, n);
    }
#endif
    bool ok = false;
    const int position = value.toInt(&ok);
    return ok ? qBound(0, position, maximum) : 0;
}

void CursorStore::write(const QString &path, int position) {
    if (position < 0 || !QFileInfo(path).isFile())
        return;
    const auto value = QByteArray::number(position);
#ifdef Q_OS_LINUX
    if (setxattr(QFile::encodeName(path), attribute, value.constData(), value.size(), 0) == 0) {
        QSettings().remove(key(path));
        return;
    }
#endif
    QSettings().setValue(key(path), value);
}
