#include "powerprofilewatcher.h"

#include <QDebug>
#include <QSocketNotifier>
#include <dbus/dbus.h>

namespace
{
const QString kService = QStringLiteral("org.kde.plasmashell");
const QString kPath = QStringLiteral("/org/kde/osdService");
const QString kInterface = QStringLiteral("org.kde.osdService");
const QString kMethod = QStringLiteral("powerProfileChanged");
}

PowerProfileWatcher::PowerProfileWatcher(QObject *parent)
    : QObject(parent)
{
    DBusError err;
    dbus_error_init(&err);
    m_conn = dbus_bus_get_private(DBUS_BUS_SESSION, &err);
    if (!m_conn) {
        qWarning("PowerProfileWatcher: %s", err.message);
        dbus_error_free(&err);
        return;
    }
    dbus_connection_set_exit_on_disconnect(m_conn, false);

    // Only this one OSD call, so the monitor carries almost nothing.
    DBusMessage *become = dbus_message_new_method_call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus.Monitoring", "BecomeMonitor");
    const char *ruleList[] = {"type='method_call',interface='org.kde.osdService',member='powerProfileChanged'"};
    const char **rules = ruleList;
    dbus_uint32_t flags = 0;
    dbus_message_append_args(become, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &rules, 1, DBUS_TYPE_UINT32, &flags, DBUS_TYPE_INVALID);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(m_conn, become, 2000, &err);
    dbus_message_unref(become);
    if (!reply) {
        qWarning("PowerProfileWatcher: %s", err.message);
        dbus_error_free(&err);
        return;
    }
    dbus_message_unref(reply);

    dbus_connection_add_filter(
        m_conn,
        [](DBusConnection *, DBusMessage *message, void *self) {
            static_cast<PowerProfileWatcher *>(self)->handle(message);
            return DBUS_HANDLER_RESULT_HANDLED;
        },
        this, nullptr);

    int fd = -1;
    if (!dbus_connection_get_unix_fd(m_conn, &fd) || fd < 0) {
        qWarning("PowerProfileWatcher: no session bus socket");
        return;
    }
    m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &PowerProfileWatcher::dispatch);
    dispatch();
}

PowerProfileWatcher::~PowerProfileWatcher()
{
    if (m_conn) {
        dbus_connection_close(m_conn);
        dbus_connection_unref(m_conn);
    }
}

void PowerProfileWatcher::dispatch()
{
    if (!dbus_connection_read_write(m_conn, 0)) {
        m_notifier->setEnabled(false);
        return;
    }
    while (dbus_connection_dispatch(m_conn) == DBUS_DISPATCH_DATA_REMAINS) {
    }
}

void PowerProfileWatcher::handle(DBusMessage *message)
{
    if (dbus_message_get_type(message) != DBUS_MESSAGE_TYPE_METHOD_CALL)
        return;
    if (!dbus_message_is_method_call(message, kInterface.toUtf8().constData(), kMethod.toUtf8().constData()))
        return;
    const char *destination = dbus_message_get_destination(message);
    const char *path = dbus_message_get_path(message);
    if (!destination || kService != QLatin1String(destination) || !path || kPath != QLatin1String(path))
        return;

    DBusMessageIter it;
    if (!dbus_message_iter_init(message, &it) || dbus_message_iter_get_arg_type(&it) != DBUS_TYPE_STRING)
        return;
    const char *profile = nullptr;
    dbus_message_iter_get_basic(&it, &profile);
    if (profile && *profile)
        Q_EMIT profileChanged(QString::fromUtf8(profile));
}
