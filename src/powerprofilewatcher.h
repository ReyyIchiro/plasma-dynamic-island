#pragma once

#include <QObject>
#include <qqmlintegration.h>

class QSocketNotifier;
struct DBusConnection;
struct DBusMessage;

// Mirrors Plasma's power-profile OSD request (the Meta+B shortcut and the battery applet) so the
// island can show it while Plasma's own OSD is hidden. Plasma's OSD service is only asked, never
// changed. A D-Bus monitor connection must never send, which QtDBus can't promise, so this uses
// libdbus, like NotificationWatcher.
class PowerProfileWatcher : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit PowerProfileWatcher(QObject *parent = nullptr);
    ~PowerProfileWatcher() override;

Q_SIGNALS:
    // A PPD profile id: "power-saver", "balanced" or "performance".
    void profileChanged(const QString &profile);

private:
    friend class TestWatchers;
    void handle(DBusMessage *message);
    void dispatch();

    DBusConnection *m_conn = nullptr;
    QSocketNotifier *m_notifier = nullptr;
};
