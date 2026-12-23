#include "wallclock.h"

#include <QCoreApplication>
#include <QGuiApplication>

namespace
{
constexpr int kTickMs = 15 * 1000;
}

WallClock::WallClock(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(kTickMs);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &WallClock::tick);

    // A resume or compositor give-back of focus must not wait for the rest of the interval.
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive)
                resync();
        });
    }
}

void WallClock::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    if (!m_active)
        m_timer.stop();
    Q_EMIT activeChanged();
    if (m_active)
        resync();
}

void WallClock::setIntervalMs(int ms)
{
    ms = qMax(1, ms);
    if (intervalMs() == ms)
        return;
    m_timer.setInterval(ms);
    Q_EMIT intervalChanged();
    if (m_active)
        m_timer.start();
}

void WallClock::resync()
{
    if (!m_active)
        return;
    m_timer.start();
    Q_EMIT tick();
}
