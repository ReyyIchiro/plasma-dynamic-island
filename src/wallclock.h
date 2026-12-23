#pragma once

#include <QObject>
#include <QTimer>
#include <qqmlintegration.h>

// Event-loop clock for labels that only change once a minute. Qt Quick's Timer rides the
// render animation driver, which stops while the surface is hidden or remapped and can leave
// the idle glance stale; a QTimer still runs on the main event loop. QML sets active only while
// something needs the clock, so no timer is kept alive for a hidden island.
class WallClock : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int intervalMs READ intervalMs WRITE setIntervalMs NOTIFY intervalChanged)

Q_SIGNALS:
    void tick();
    void activeChanged();
    void intervalChanged();

public:
    explicit WallClock(QObject *parent = nullptr);

    bool isActive() const { return m_active; }
    void setActive(bool active);
    int intervalMs() const { return m_timer.interval(); }
    void setIntervalMs(int ms);
    // Catch up now and restart the interval, e.g. after a screen remap or resume.
    Q_INVOKABLE void resync();

private:
    QTimer m_timer;
    bool m_active = false;
};
