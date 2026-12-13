#ifndef FIRETIMER_H
#define FIRETIMER_H

#include <QMetaObject>
#include <QString>
#include <QTimer>

/**
 * @brief Makes a running timer fire now, so that a test need not wait for it.
 * @param owner The object the timer is a child of.
 * @param name The timer's object name.
 * @return False if there is no such timer or it is not running.
 */
[[nodiscard]] inline bool fireTimer(const QObject &owner, const QString &name)
{
    auto *timer = owner.findChild<QTimer *>(name);
    if (!timer || !timer->isActive()) {
        return false;
    }
    if (timer->isSingleShot()) {
        timer->stop();
    }
    return QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection);
}

#endif  // FIRETIMER_H
