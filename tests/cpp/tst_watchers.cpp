#include "bluetoothwatcher.h"
#include "camerawatcher.h"
#include "capslockwatcher.h"
#include "fullscreenwatcher.h"
#include "inputregion.h"
#include "screens.h"
#include <QDBusConnection>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include "jobwatcher.h"
#include "notificationwatcher.h"
#include "plasmasettings.h"
#include "powerprofilewatcher.h"
#include "updateswatcher.h"

#include <QDir>
#include <QSignalSpy>
#include <dbus/dbus.h>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <KConfig>
#include <KConfigGroup>

namespace
{
DBusMessage *jobUpdate()
{
    DBusMessage *m = dbus_message_new_method_call(nullptr, "/org/kde/notificationmanager/jobs/JobView_3", "org.kde.JobViewV3", "update");
    dbus_message_set_sender(m, ":1.131");
    DBusMessageIter it, dict;
    dbus_message_iter_init_append(m, &it);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &dict);
    auto add = [&](const char *key, int type, const char *sig, const void *value) {
        DBusMessageIter entry, variant;
        dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
        dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, sig, &variant);
        dbus_message_iter_append_basic(&variant, type, value);
        dbus_message_iter_close_container(&entry, &variant);
        dbus_message_iter_close_container(&dict, &entry);
    };
    const char *title = "Copying";
    const char *dest = "/home/alnyz/Downloads/big.bin";
    const dbus_uint32_t percent = 64;
    const dbus_uint64_t total = 2147483648ULL;
    add("title", DBUS_TYPE_STRING, "s", &title);
    add("percent", DBUS_TYPE_UINT32, "u", &percent);
    add("totalBytes", DBUS_TYPE_UINT64, "t", &total);
    add("descriptionValue2", DBUS_TYPE_STRING, "s", &dest);
    dbus_message_iter_close_container(&it, &dict);
    return m;
}

DBusMessage *ownerChanged(const char *name, const char *newOwner)
{
    DBusMessage *m = dbus_message_new_signal("/org/freedesktop/DBus", "org.freedesktop.DBus", "NameOwnerChanged");
    dbus_message_set_sender(m, "org.freedesktop.DBus");
    dbus_message_append_args(m, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &newOwner, DBUS_TYPE_INVALID);
    return m;
}
}

class TestWatchers : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testNotificationDescribe()
    {
        const QVariantMap n = NotificationWatcher::describe(QStringLiteral("Discord"), QString(), QStringLiteral(" Rizky "),
                                                            QStringLiteral("jadi <b>besok</b>\njam 10"), {{QStringLiteral("desktop-entry"), QStringLiteral("discord")}});
        QCOMPARE(n.value(QStringLiteral("title")).toString(), QStringLiteral("Rizky"));
        QCOMPARE(n.value(QStringLiteral("body")).toString(), QStringLiteral("jadi besok jam 10"));
        QCOMPARE(n.value(QStringLiteral("icon")).toString(), QStringLiteral("discord"));
        QCOMPARE(n.value(QStringLiteral("desktopEntry")).toString(), QStringLiteral("discord"));

        const QVariantMap path = NotificationWatcher::describe(QStringLiteral("x"), QStringLiteral("/tmp/a.png"), QStringLiteral("t"), QString(), {});
        QCOMPARE(path.value(QStringLiteral("icon")).toString(), QStringLiteral("file:///tmp/a.png"));
        QVERIFY(NotificationWatcher::describe(QStringLiteral("x"), QString(), QStringLiteral(" "), QString(), {}).isEmpty());
    }

    void powerProfileOsd()
    {
        PowerProfileWatcher watcher;
        QSignalSpy spy(&watcher, &PowerProfileWatcher::profileChanged);

        DBusMessage *m = dbus_message_new_method_call("org.kde.plasmashell", "/org/kde/osdService", "org.kde.osdService", "powerProfileChanged");
        const char *profile = "performance";
        dbus_message_append_args(m, DBUS_TYPE_STRING, &profile, DBUS_TYPE_INVALID);
        watcher.handle(m);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("performance"));
        dbus_message_unref(m);

        // Another OSD method, destination or path, and a missing profile, must not show an alert.
        m = dbus_message_new_method_call("org.kde.plasmashell", "/org/kde/osdService", "org.kde.osdService", "volumeChanged");
        dbus_message_append_args(m, DBUS_TYPE_STRING, &profile, DBUS_TYPE_INVALID);
        watcher.handle(m);
        dbus_message_unref(m);
        m = dbus_message_new_method_call("org.example.Other", "/org/kde/osdService", "org.kde.osdService", "powerProfileChanged");
        dbus_message_append_args(m, DBUS_TYPE_STRING, &profile, DBUS_TYPE_INVALID);
        watcher.handle(m);
        dbus_message_unref(m);
        m = dbus_message_new_method_call("org.kde.plasmashell", "/org/kde/osdService", "org.kde.osdService", "powerProfileChanged");
        watcher.handle(m);
        dbus_message_unref(m);
        QCOMPARE(spy.count(), 0);
    }

    // A Notify call as Telegram would send it, with the given actions list.
    static DBusMessage *notifyWithActions(const QStringList &actionList)
    {
        DBusMessage *m = dbus_message_new_method_call("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "Notify");
        dbus_message_set_sender(m, ":1.42");
        dbus_message_set_serial(m, 17);
        const char *app = "Telegram", *icon = "", *summary = "Rina", *body = "hi";
        const dbus_uint32_t replaces = 0;
        const dbus_int32_t timeout = -1;
        DBusMessageIter it, actions, hints;
        dbus_message_iter_init_append(m, &it);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &app);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_UINT32, &replaces);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &icon);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &summary);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &body);
        dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &actions);
        QList<QByteArray> keep;
        for (const QString &a : actionList) {
            keep << a.toUtf8();
            const char *s = keep.last().constData();
            dbus_message_iter_append_basic(&actions, DBUS_TYPE_STRING, &s);
        }
        dbus_message_iter_close_container(&it, &actions);
        dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &hints);
        dbus_message_iter_close_container(&it, &hints);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_INT32, &timeout);
        return m;
    }

    void notificationButtons()
    {
        const QVariantList b = NotificationWatcher::buttons({QStringLiteral("default"), QStringLiteral("Open"), QStringLiteral("mark"), QStringLiteral("Mark as read"),
                                                             QStringLiteral("inline-reply"), QStringLiteral("Reply"), QStringLiteral("x"), QStringLiteral(" "),
                                                             QStringLiteral("a"), QStringLiteral("A"), QStringLiteral("b"), QStringLiteral("B"), QStringLiteral("c"), QStringLiteral("C")});
        QCOMPARE(b.size(), 3);
        QCOMPARE(b.at(0).toMap().value(QStringLiteral("key")).toString(), QStringLiteral("mark"));
        QCOMPARE(b.at(0).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Mark as read"));
        QCOMPARE(b.at(1).toMap().value(QStringLiteral("key")).toString(), QStringLiteral("a"));
        QCOMPARE(b.at(2).toMap().value(QStringLiteral("key")).toString(), QStringLiteral("b"));
        QVERIFY(NotificationWatcher::buttons({}).isEmpty());
        QVERIFY(NotificationWatcher::buttons({QStringLiteral("odd")}).isEmpty());
    }

    void notificationWithActionsWaitsForId()
    {
        NotificationWatcher watcher;
        QSignalSpy notified(&watcher, &NotificationWatcher::notified);
        DBusMessage *call = notifyWithActions({QStringLiteral("default"), QStringLiteral("Open"), QStringLiteral("mark"), QStringLiteral("Mark as read")});
        watcher.handle(call);
        QCOMPARE(notified.count(), 0);

        DBusMessage *reply = dbus_message_new_method_return(call);
        const dbus_uint32_t id = 99;
        dbus_message_append_args(reply, DBUS_TYPE_UINT32, &id, DBUS_TYPE_INVALID);
        watcher.handle(reply);
        QCOMPARE(notified.count(), 1);
        const QVariantMap n = notified.first().first().toMap();
        QCOMPARE(n.value(QStringLiteral("serverId")).toUInt(), 99u);
        QCOMPARE(n.value(QStringLiteral("hasDefault")).toBool(), true);
        QCOMPARE(n.value(QStringLiteral("buttons")).toList().size(), 1);
        QCOMPARE(n.value(QStringLiteral("title")).toString(), QStringLiteral("Rina"));
        // The fallback timer must not send it a second time.
        QTest::qWait(400);
        QCOMPARE(notified.count(), 1);
        dbus_message_unref(reply);
        dbus_message_unref(call);
    }

    void notificationWithActionsShowsWithoutReply()
    {
        NotificationWatcher watcher;
        QSignalSpy notified(&watcher, &NotificationWatcher::notified);
        DBusMessage *call = notifyWithActions({QStringLiteral("mark"), QStringLiteral("Mark as read")});
        watcher.handle(call);
        QCOMPARE(notified.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(notified.count(), 1, 1000);
        const QVariantMap n = notified.first().first().toMap();
        QVERIFY(!n.contains(QStringLiteral("serverId")));
        QVERIFY(!n.contains(QStringLiteral("buttons")));
        dbus_message_unref(call);
    }

    void notificationWithoutActionsIsImmediate()
    {
        NotificationWatcher watcher;
        QSignalSpy notified(&watcher, &NotificationWatcher::notified);
        DBusMessage *call = notifyWithActions({});
        watcher.handle(call);
        QCOMPARE(notified.count(), 1);
        // An unrelated reply is ignored.
        DBusMessage *reply = dbus_message_new_method_return(call);
        watcher.handle(reply);
        QCOMPARE(notified.count(), 1);
        dbus_message_unref(reply);
        dbus_message_unref(call);
    }

    void testNotifyReplaces()
    {
        DBusMessage *m = dbus_message_new_method_call(nullptr, "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "Notify");
        const char *app = "Telegram", *icon = "", *summary = "Rina", *body = "hi";
        const dbus_uint32_t replaces = 7;
        const dbus_int32_t timeout = -1;
        DBusMessageIter it, actions, hints;
        dbus_message_iter_init_append(m, &it);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &app);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_UINT32, &replaces);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &icon);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &summary);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &body);
        dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &actions);
        dbus_message_iter_close_container(&it, &actions);
        dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &hints);
        {
            DBusMessageIter entry, variant;
            const char *key = "urgency";
            const unsigned char critical = 2;
            dbus_message_iter_open_container(&hints, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
            dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
            dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "y", &variant);
            dbus_message_iter_append_basic(&variant, DBUS_TYPE_BYTE, &critical);
            dbus_message_iter_close_container(&entry, &variant);
            dbus_message_iter_close_container(&hints, &entry);
        }
        dbus_message_iter_close_container(&it, &hints);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_INT32, &timeout);

        NotificationWatcher watcher;
        QSignalSpy notified(&watcher, &NotificationWatcher::notified);
        watcher.handle(m);
        QCOMPARE(notified.count(), 1);
        QCOMPARE(notified.first().first().toMap().value(QStringLiteral("replaces")).toInt(), 7);
        QCOMPARE(notified.first().first().toMap().value(QStringLiteral("urgency")).toInt(), 2);
        dbus_message_unref(m);
    }

    void fullScreenWatcher()
    {
        FullScreenWatcher w;
        w.setScreenName(QStringLiteral("eDP-1"));
        QSignalSpy switched(&w, &FullScreenWatcher::switched);
        w.reportActivated(QStringLiteral("eDP-1"), true, QStringLiteral("steam_app_1"));
        QVERIFY(w.active());
        QCOMPARE(switched.count(), 1);
        w.reportActivated(QString(), false, QString());
        QVERIFY(w.active());
        w.reportActivated(QStringLiteral("eDP-1"), false, QStringLiteral("dynamic-island"));
        QVERIFY(w.active());
        QCOMPARE(switched.count(), 1);
        w.reportFullScreen(QStringLiteral("eDP-1"), false);
        QVERIFY(!w.active());
        QCOMPARE(switched.count(), 1);
        w.reportActivated(QStringLiteral("HDMI-A-1"), true, QStringLiteral("mpv"));
        QVERIFY(!w.active());
        QCOMPARE(switched.count(), 2);
    }

    void screenResolution()
    {
        const QStringList available = {QStringLiteral("HDMI-A-1"), QStringLiteral("eDP-1")};
        QCOMPARE(Screens::resolve(QStringLiteral("HDMI-A-1"), available, QStringLiteral("eDP-1")), QStringLiteral("HDMI-A-1"));
        QCOMPARE(Screens::resolve(QString(), available, QStringLiteral("eDP-1")), QStringLiteral("eDP-1"));
        // A chosen monitor that is unplugged falls back to the primary display.
        QCOMPARE(Screens::resolve(QStringLiteral("DP-1"), available, QStringLiteral("eDP-1")), QStringLiteral("eDP-1"));
        // If the primary is missing too, use the first connected display.
        QCOMPARE(Screens::resolve(QStringLiteral("DP-1"), available, QStringLiteral("HDMI-A-2")), QStringLiteral("HDMI-A-1"));
        QCOMPARE(Screens::resolve(QString(), {}, QStringLiteral("eDP-1")), QString());
    }

    void screenDescription()
    {
        QScreen *primary = QGuiApplication::primaryScreen();
        QVERIFY(primary);
        QList<QScreen *> input = QGuiApplication::screens();
        input.append(nullptr);
        // Put the primary last so sorting by connector name is exercised.
        input.removeOne(primary);
        input.append(primary);
        const QVariantList list = Screens::describe(input, primary);
        QCOMPARE(list.size(), QGuiApplication::screens().size());
        for (int i = 1; i < list.size(); ++i) {
            QVERIFY(list.at(i - 1).toMap().value(QStringLiteral("name")).toString()
                    <= list.at(i).toMap().value(QStringLiteral("name")).toString());
        }
        bool found = false;
        for (const QVariant &entry : list) {
            const QVariantMap map = entry.toMap();
            if (map.value(QStringLiteral("name")).toString() != primary->name())
                continue;
            QVERIFY(map.value(QStringLiteral("primary")).toBool());
            QCOMPARE(map.value(QStringLiteral("width")).toInt(), primary->geometry().width());
            QCOMPARE(map.value(QStringLiteral("height")).toInt(), primary->geometry().height());
            found = true;
        }
        QVERIFY(found);
    }

    void screensListsCurrentMonitors()
    {
        Screens screens;
        QCOMPARE(screens.screens().size(), QGuiApplication::screens().size());
        QCOMPARE(screens.primary(), QGuiApplication::primaryScreen()->name());
        bool hasPrimary = false;
        for (const QVariant &entry : screens.screens()) {
            const QVariantMap map = entry.toMap();
            if (map.value(QStringLiteral("name")).toString() == screens.primary()
                && map.value(QStringLiteral("primary")).toBool())
                hasPrimary = true;
        }
        QVERIFY(hasPrimary);
    }

    void screenApplicationFallback()
    {
        QVERIFY(!Screens::applyToWindow(nullptr, QString()));
        QWindow window;
        QScreen *primary = QGuiApplication::primaryScreen();
        QVERIFY(primary);
        QVERIFY(Screens::applyToWindow(&window, QStringLiteral("DP-not-connected")));
        QCOMPARE(window.screen(), primary);
    }

    void emptyInputRegionStaysSmall()
    {
        // An empty mask means "no mask" on Wayland: the whole window would take clicks.
        QCOMPARE(InputRegion::maskRect(QRectF(380, 0, 120, 0)), QRect(380, 0, 1, 1));
        QCOMPARE(InputRegion::maskRect(QRectF(300, 0, 300.4, 32)), QRect(300, 0, 301, 32));
    }

    void connectedBluetoothDevices()
    {
        BluezObjects objects;
        BluezInterfaces earbuds;
        earbuds.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("Noise Earbuds")},
                                                             {QStringLiteral("Icon"), QStringLiteral("audio-headset")},
                                                             {QStringLiteral("Connected"), true}});
        earbuds.insert(QStringLiteral("org.bluez.Battery1"), {{QStringLiteral("Percentage"), QVariant::fromValue<uchar>(12)}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_A")), earbuds);
        BluezInterfaces mouse;
        mouse.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("Mouse")},
                                                           {QStringLiteral("Icon"), QStringLiteral("input-mouse")},
                                                           {QStringLiteral("Connected"), true}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_B")), mouse);
        BluezInterfaces speaker;
        speaker.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("JBL Go 3")}, {QStringLiteral("Connected"), false}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_C")), speaker);
        BluezInterfaces adapter;
        adapter.insert(QStringLiteral("org.bluez.Adapter1"), {{QStringLiteral("Alias"), QStringLiteral("anu-pc")}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0")), adapter);

        const QVariantList list = BluetoothWatcher::connectedDevices(objects);
        QCOMPARE(list.size(), 2);
        // By name: Mouse, then Noise Earbuds.
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Mouse"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("battery")).toInt(), -1);
        QCOMPARE(list.at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Noise Earbuds"));
        QCOMPARE(list.at(1).toMap().value(QStringLiteral("battery")).toInt(), 12);
        QCOMPARE(list.at(1).toMap().value(QStringLiteral("path")).toString(), QStringLiteral("/org/bluez/hci0/dev_A"));
        QVERIFY(!list.at(1).toMap().contains(QStringLiteral("connected")));
    }

    void blurRegionIsRounded()
    {
        const QRegion r = InputRegion::roundedRegion(QRectF(10, 0, 200, 40), 20);
        QVERIFY(r.contains(QPoint(110, 20)));
        // The corners are cut away.
        QVERIFY(!r.contains(QPoint(11, 1)));
        QVERIFY(!r.contains(QPoint(208, 38)));
        QVERIFY(r.boundingRect().width() <= 201);
        QVERIFY(InputRegion::roundedRegion(QRectF(0, 0, 0, 0), 10).isEmpty());
    }

    void fullScreenWatcherWithoutServiceLoadsNothing()
    {
        // Another instance (here: the test) already owns the name, so this one must neither load
        // nor, on destruction, unload the other instance's KWin script.
        // The name is taken on a second connection: on the watcher's own connection D-Bus would
        // answer "already yours" and the watcher would load its script into the real KWin.
        // If a real island is running it already owns the name, which tests the same thing.
        auto other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("tst_watchers_other"));
        QVERIFY(other.isConnected());
        const bool mine = other.registerService(QStringLiteral("io.github.alnyz.DynamicIsland"));
        {
            FullScreenWatcher w;
            w.setEnabled(true);
            QVERIFY(!w.loaded());
        }
        if (mine)
            other.unregisterService(QStringLiteral("io.github.alnyz.DynamicIsland"));
        QDBusConnection::disconnectFromBus(QStringLiteral("tst_watchers_other"));
    }

    void notificationUrgency()
    {
        const QVariantMap critical = NotificationWatcher::describe(QStringLiteral("x"), QString(), QStringLiteral("t"), QString(), {{QStringLiteral("urgency"), 2}});
        QCOMPARE(critical.value(QStringLiteral("urgency")).toInt(), 2);
        const QVariantMap plain = NotificationWatcher::describe(QStringLiteral("x"), QString(), QStringLiteral("t"), QString(), {});
        QCOMPARE(plain.value(QStringLiteral("urgency")).toInt(), 1);
    }

    void testBluetoothDescribe()
    {
        const QVariantMap d = BluetoothWatcher::describe({{QStringLiteral("Alias"), QStringLiteral("Galaxy Buds2")}, {QStringLiteral("Icon"), QStringLiteral("audio-headset")}},
                                                         {{QStringLiteral("Percentage"), 82}}, true);
        QCOMPARE(d.value(QStringLiteral("name")).toString(), QStringLiteral("Galaxy Buds2"));
        QCOMPARE(d.value(QStringLiteral("icon")).toString(), QStringLiteral("audio-headset"));
        QCOMPARE(d.value(QStringLiteral("battery")).toInt(), 82);
        QCOMPARE(BluetoothWatcher::describe({{QStringLiteral("Name"), QStringLiteral("Mouse")}}, {}, false).value(QStringLiteral("battery")).toInt(), -1);

        // The device's real Connected property wins over a stale caller flag, so a failed or
        // dropped connection can never be painted as a success checkmark.
        const QVariantMap disconnected = BluetoothWatcher::describe(
            {{QStringLiteral("Alias"), QStringLiteral("Buds")}, {QStringLiteral("Connected"), false}}, {}, true);
        QVERIFY(!disconnected.value(QStringLiteral("connected")).toBool());
        const QVariantMap connected = BluetoothWatcher::describe(
            {{QStringLiteral("Alias"), QStringLiteral("Buds")}, {QStringLiteral("Connected"), true}}, {}, false);
        QVERIFY(connected.value(QStringLiteral("connected")).toBool());

        const QVariantMap failed = BluetoothWatcher::actionFailure(
            {{QStringLiteral("Alias"), QStringLiteral("Buds")}, {QStringLiteral("Connected"), false}},
            {{QStringLiteral("Percentage"), 40}}, QStringLiteral("/org/bluez/hci0/dev_A"),
            QStringLiteral("Could not connect to the device"));
        QCOMPARE(failed.value(QStringLiteral("status")).toString(), QStringLiteral("failed"));
        QVERIFY(!failed.value(QStringLiteral("connected")).toBool());
        QCOMPARE(failed.value(QStringLiteral("name")).toString(), QStringLiteral("Buds"));
        QCOMPARE(failed.value(QStringLiteral("battery")).toInt(), 40);
        QCOMPARE(failed.value(QStringLiteral("error")).toString(), QStringLiteral("Could not connect to the device"));
        const QVariantMap unknown = BluetoothWatcher::actionFailure({}, {}, QStringLiteral("/gone"), QStringLiteral("Bluetooth is turned off"));
        QCOMPARE(unknown.value(QStringLiteral("name")).toString(), QStringLiteral("Bluetooth"));
        QVERIFY(!unknown.value(QStringLiteral("connected")).toBool());
    }

    void bluetoothDeviceList()
    {
        BluezObjects objects;
        BluezInterfaces speaker;
        speaker.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("Speaker")},
                                                             {QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:01")},
                                                             {QStringLiteral("Icon"), QStringLiteral("audio-card")},
                                                             {QStringLiteral("Connected"), true},
                                                             {QStringLiteral("Paired"), true}});
        speaker.insert(QStringLiteral("org.bluez.Battery1"), {{QStringLiteral("Percentage"), 55}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_1")), speaker);

        BluezInterfaces mouse;
        mouse.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("Mouse")},
                                                           {QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:02")},
                                                           {QStringLiteral("Paired"), true},
                                                           {QStringLiteral("Connected"), false}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_2")), mouse);

        BluezInterfaces keyboard;
        keyboard.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("Keyboard")},
                                                              {QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:03")},
                                                              {QStringLiteral("Trusted"), true}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_3")), keyboard);

        BluezInterfaces phone;
        phone.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Name"), QStringLiteral("Phone")},
                                                           {QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:04")},
                                                           {QStringLiteral("RSSI"), -60}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_4")), phone);

        BluezInterfaces watch;
        watch.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("Watch")},
                                                           {QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:05")},
                                                           {QStringLiteral("RSSI"), -70}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_5")), watch);

        BluezInterfaces oldPhone;
        oldPhone.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Alias"), QStringLiteral("Old Phone")},
                                                              {QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:06")}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_6")), oldPhone);

        BluezInterfaces unnamed;
        unnamed.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Address"), QStringLiteral("AA:BB:CC:DD:EE:07")}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_7")), unnamed);

        BluezInterfaces addressOnly;
        addressOnly.insert(QStringLiteral("org.bluez.Device1"), {{QStringLiteral("Address"), QStringLiteral("11:22:33:44:55:66")},
                                                                 {QStringLiteral("Paired"), true}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0/dev_8")), addressOnly);

        BluezInterfaces adapter;
        adapter.insert(QStringLiteral("org.bluez.Adapter1"), {{QStringLiteral("Powered"), true}});
        objects.insert(QDBusObjectPath(QStringLiteral("/org/bluez/hci0")), adapter);

        const QVariantList list = BluetoothWatcher::deviceList(objects, true);
        // Connected, then paired/bonded/trusted by name, then discovered by signal; unknown names
        // fall back to the address and unpaired nameless entries are left out.
        QCOMPARE(list.size(), 7);
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Speaker"));
        QVERIFY(list.at(0).toMap().value(QStringLiteral("connected")).toBool());
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("battery")).toInt(), 55);
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("path")).toString(), QStringLiteral("/org/bluez/hci0/dev_1"));
        QVERIFY(!list.at(0).toMap().value(QStringLiteral("hasRssi")).toBool());

        QCOMPARE(list.at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("11:22:33:44:55:66"));
        QVERIFY(!list.at(1).toMap().value(QStringLiteral("connected")).toBool());
        QVERIFY(list.at(1).toMap().value(QStringLiteral("paired")).toBool());
        QCOMPARE(list.at(1).toMap().value(QStringLiteral("battery")).toInt(), -1);
        QCOMPARE(list.at(2).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Keyboard"));
        QVERIFY(list.at(2).toMap().value(QStringLiteral("trusted")).toBool());
        QCOMPARE(list.at(3).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Mouse"));
        QVERIFY(list.at(3).toMap().value(QStringLiteral("paired")).toBool());
        QCOMPARE(list.at(4).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Phone"));
        QVERIFY(list.at(4).toMap().value(QStringLiteral("hasRssi")).toBool());
        QCOMPARE(list.at(4).toMap().value(QStringLiteral("rssi")).toInt(), -60);
        QCOMPARE(list.at(5).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Watch"));
        QCOMPARE(list.at(5).toMap().value(QStringLiteral("rssi")).toInt(), -70);
        QCOMPARE(list.at(6).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Old Phone"));
        QVERIFY(!list.at(6).toMap().value(QStringLiteral("hasRssi")).toBool());

        // Unpaired, discovered devices disappear once the adapter is off.
        const QVariantList offList = BluetoothWatcher::deviceList(objects, false);
        QCOMPARE(offList.size(), 4);
        for (const QVariant &entry : offList) {
            const QVariantMap map = entry.toMap();
            const QString name = map.value(QStringLiteral("name")).toString();
            QVERIFY(name != QStringLiteral("Phone"));
            QVERIFY(name != QStringLiteral("Watch"));
            QVERIFY(name != QStringLiteral("Old Phone"));
        }
    }

    void bluetoothAddressAndErrorDescriptions()
    {
        QVERIFY(BluetoothWatcher::validAddress(QStringLiteral("AA:BB:CC:DD:EE:FF")));
        QVERIFY(BluetoothWatcher::validAddress(QStringLiteral("aa:bb:cc:dd:ee:ff")));
        QVERIFY(!BluetoothWatcher::validAddress(QStringLiteral("AA:BB:CC:DD:EE")));
        QVERIFY(!BluetoothWatcher::validAddress(QStringLiteral("AA:BB:CC:DD:EE:FF:00")));
        QVERIFY(!BluetoothWatcher::validAddress(QStringLiteral("AA-BB-CC-DD-EE-FF")));
        QVERIFY(!BluetoothWatcher::validAddress(QStringLiteral("GG:BB:CC:DD:EE:FF")));
        QVERIFY(!BluetoothWatcher::validAddress(QStringLiteral("00:11:22:33:44:55;rm")));
        QVERIFY(!BluetoothWatcher::validAddress(QString()));

        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.NotReady")), QStringLiteral("Bluetooth is turned off"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.DoesNotExist")), QStringLiteral("That device isn't available"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.AlreadyConnected")), QStringLiteral("Already connected"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.NotConnected")), QStringLiteral("Not connected"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.InProgress")), QStringLiteral("Bluetooth is busy; try again"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.AuthenticationRejected")), QStringLiteral("Pairing failed; check the device"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.ConnectionAttemptFailed")), QStringLiteral("Could not connect to the device"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.PageTimedOut")), QStringLiteral("Could not connect to the device"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.NotAuthorized")), QStringLiteral("Not allowed to control Bluetooth"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.freedesktop.DBus.Error.ServiceUnknown")), QStringLiteral("Bluetooth isn't available"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.Failed")), QStringLiteral("Bluetooth refused the request"));
        QCOMPARE(BluetoothWatcher::describeError(QString(), QString()), QStringLiteral("Bluetooth didn't answer"));
        QCOMPARE(BluetoothWatcher::describeError(QString(), QStringLiteral("  Something went wrong  ")), QStringLiteral("Something went wrong"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.example.Weird"), QStringLiteral("Odd reply")), QStringLiteral("Odd reply"));
        // BlueZ wraps detailed failures in org.bluez.Error.Failed; read the message too.
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.Failed"), QStringLiteral("br-connection-page-timeout")),
                 QStringLiteral("Could not connect to the device"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.Failed"), QStringLiteral("br-connection-profile-unavailable")),
                 QStringLiteral("Could not connect to the device"));
        QCOMPARE(BluetoothWatcher::describeError(QStringLiteral("org.bluez.Error.Failed"), QStringLiteral("AuthenticationFailed")),
                 QStringLiteral("Pairing failed; check the device"));
    }

    void testPlasmaSettings()
    {
        QTemporaryDir dir;
        QFile rc(dir.filePath(QStringLiteral("plasmanotifyrc")));
        QVERIFY(rc.open(QIODevice::WriteOnly));
        rc.write("[Applications][discord]\nSeen=true\n\n[Applications][brave-browser]\nSeen=true\n");
        rc.close();
        PlasmaSettings s(dir.path());

        s.setOsdEnabled(false);
        QCOMPARE(s.osdEnabled(), false);
        s.setOsdEnabled(true);
        QCOMPARE(s.osdEnabled(), true);

        s.setPopupsEnabled(false);
        QCOMPARE(s.popupsEnabled(QStringLiteral("discord")), false);
        QCOMPARE(s.popupsEnabled(QStringLiteral("brave-browser")), false);
        s.hidePopupsFor(QStringLiteral("org.telegram.desktop"));
        QCOMPARE(s.popupsEnabled(QStringLiteral("org.telegram.desktop")), false);
        s.setPopupsEnabled(true);
        QCOMPARE(s.popupsEnabled(QStringLiteral("discord")), true);
        QCOMPARE(s.popupsEnabled(QStringLiteral("org.telegram.desktop")), true);
    }

    void testPlasmaSettingsKeepsUserChoicesAndRecoversAfterCrash()
    {
        QTemporaryDir dir;
        const QString plasmarc = dir.filePath(QStringLiteral("plasmarc"));
        const QString notifyrc = dir.filePath(QStringLiteral("plasmanotifyrc"));
        const QString state = dir.filePath(QStringLiteral("dynamic-island-plasma-state.json"));
        {
            QFile f(plasmarc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[OSD]\nEnabled=true\n");
        }
        {
            QFile f(notifyrc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Applications][muted]\nShowPopups=false\nSeen=true\n\n"
                    "[Applications][loud]\nShowPopups=true\nSeen=true\n\n"
                    "[Applications][default]\nSeen=true\n");
        }

        {
            PlasmaSettings s(dir.path());
            QVERIFY(!s.hasSavedState());
            s.setOsdEnabled(false);
            QCOMPARE(s.osdEnabled(), false);
            s.setPopupsEnabled(false);
            QVERIFY(!s.popupsEnabled(QStringLiteral("muted")));
            QVERIFY(!s.popupsEnabled(QStringLiteral("loud")));
            QVERIFY(!s.popupsEnabled(QStringLiteral("default")));
            s.hidePopupsFor(QStringLiteral("newapp"));
            QVERIFY(!s.popupsEnabled(QStringLiteral("newapp")));
            QVERIFY(s.hasSavedState());
            QVERIFY(QFile::exists(state));
            const auto forbidden = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
            QVERIFY(!(QFile::permissions(state) & forbidden));
            // Destroyed without restoring: the recovery file must survive a crash.
        }
        QVERIFY(QFile::exists(state));

        // The next start heals the crashed run back to the user's exact original values.
        {
            PlasmaSettings healed(dir.path());
            QVERIFY(!healed.hasSavedState());
            QVERIFY(!QFile::exists(state));
            QCOMPARE(healed.osdEnabled(), true);
            QCOMPARE(healed.popupsEnabled(QStringLiteral("muted")), false);
            QCOMPARE(healed.popupsEnabled(QStringLiteral("loud")), true);
            QCOMPARE(healed.popupsEnabled(QStringLiteral("default")), true);
            KConfig notify(notifyrc, KConfig::NoGlobals);
            KConfigGroup apps(&notify, QStringLiteral("Applications"));
            QVERIFY(apps.group(QStringLiteral("muted")).hasKey(QStringLiteral("ShowPopups")));
            QVERIFY(apps.group(QStringLiteral("loud")).hasKey(QStringLiteral("ShowPopups")));
            QVERIFY(!apps.group(QStringLiteral("default")).hasKey(QStringLiteral("ShowPopups")));
            QVERIFY(!apps.hasGroup(QStringLiteral("newapp")));
            KConfig rc(plasmarc, KConfig::NoGlobals);
            KConfigGroup osd(&rc, QStringLiteral("OSD"));
            QVERIFY(osd.hasKey(QStringLiteral("Enabled")));
            QCOMPARE(osd.readEntry(QStringLiteral("Enabled"), false), true);
        }
    }

    void testPlasmaSettingsRestoresAbsentOsdKey()
    {
        QTemporaryDir dir;
        const QString plasmarc = dir.filePath(QStringLiteral("plasmarc"));
        {
            QFile f(plasmarc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Theme]\nName=breeze\n");
        }
        PlasmaSettings s(dir.path());
        s.setOsdEnabled(false);
        QCOMPARE(s.osdEnabled(), false);
        QVERIFY(s.hasSavedState());
        QVERIFY(s.restoreAll());
        QVERIFY(!s.hasSavedState());
        KConfig rc(plasmarc, KConfig::NoGlobals);
        QVERIFY(!KConfigGroup(&rc, QStringLiteral("OSD")).hasKey(QStringLiteral("Enabled")));
        // An absent key means Plasma's default (enabled).
        QCOMPARE(s.osdEnabled(), true);
    }

    void testPlasmaSettingsIgnoresCorruptRecoveryFile()
    {
        QTemporaryDir dir;
        const QString plasmarc = dir.filePath(QStringLiteral("plasmarc"));
        const QString state = dir.filePath(QStringLiteral("dynamic-island-plasma-state.json"));
        {
            QFile f(plasmarc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[OSD]\nEnabled=true\n");
        }
        {
            QFile f(state);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("{not json");
        }
        PlasmaSettings s(dir.path());
        QVERIFY(!QFile::exists(state));
        QVERIFY(!s.hasSavedState());
        QCOMPARE(s.osdEnabled(), true);
        // A fresh snapshot still works after the bad file is discarded.
        s.setOsdEnabled(false);
        QCOMPARE(s.osdEnabled(), false);
        QVERIFY(QFile::exists(state));
        QVERIFY(s.restoreAll());
        QCOMPARE(s.osdEnabled(), true);
    }

    void testPlasmaSettingsLeavesAlreadyDisabledFeaturesAlone()
    {
        QTemporaryDir dir;
        const QString plasmarc = dir.filePath(QStringLiteral("plasmarc"));
        const QString notifyrc = dir.filePath(QStringLiteral("plasmanotifyrc"));
        {
            QFile f(plasmarc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[OSD]\nEnabled=false\n");
        }
        {
            QFile f(notifyrc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Applications][muted]\nShowPopups=false\nSeen=true\n");
        }
        PlasmaSettings s(dir.path());
        // Starting with our features off must not turn the user's own settings on.
        s.setOsdEnabled(true);
        QCOMPARE(s.osdEnabled(), false);
        s.setPopupsEnabled(true);
        QVERIFY(!s.popupsEnabled(QStringLiteral("muted")));

        // Suppressing a box that is already off must not claim ownership of it.
        s.setOsdEnabled(false);
        QVERIFY(!s.hasSavedState());
        s.setPopupsEnabled(false);
        QVERIFY(!s.popupsEnabled(QStringLiteral("muted")));
        s.hidePopupsFor(QStringLiteral("newapp"));
        QVERIFY(!s.popupsEnabled(QStringLiteral("newapp")));
        QVERIFY(s.restoreAll());
        QCOMPARE(s.osdEnabled(), false);
        QVERIFY(!s.popupsEnabled(QStringLiteral("muted")));
        QCOMPARE(s.popupsEnabled(QStringLiteral("newapp")), true);
    }

    void testJobReadProps()
    {
        DBusMessage *m = jobUpdate();
        const QVariantMap p = JobWatcher::readProps(m);
        QCOMPARE(p.value(QStringLiteral("title")).toString(), QStringLiteral("Copying"));
        QCOMPARE(p.value(QStringLiteral("percent")).toLongLong(), 64);
        QCOMPARE(p.value(QStringLiteral("totalBytes")).toLongLong(), 2147483648LL);
        QCOMPARE(p.value(QStringLiteral("descriptionValue2")).toString(), QStringLiteral("/home/alnyz/Downloads/big.bin"));
        dbus_message_unref(m);
    }

    void testJobKey()
    {
        DBusMessage *m = jobUpdate();
        QCOMPARE(JobWatcher::key(m), QStringLiteral(":1.131 /org/kde/notificationmanager/jobs/JobView_3"));
        dbus_message_unref(m);
    }

    void testOwnerGone()
    {
        JobWatcher w;
        QSignalSpy gone(&w, &JobWatcher::ownerGone);
        DBusMessage *left = ownerChanged(":1.131", "");
        DBusMessage *moved = ownerChanged(":1.140", ":1.140");
        w.handle(left);
        w.handle(moved);
        QCOMPARE(gone.count(), 1);
        QCOMPARE(gone.first().first().toString(), QStringLiteral(":1.131"));
        dbus_message_unref(left);
        dbus_message_unref(moved);
    }

    void testCameraScan()
    {
        QTemporaryDir proc;
        auto fakeProcess = [&](const QString &pid, const QString &comm, const QString &target) {
            QDir(proc.path()).mkpath(pid + QStringLiteral("/fd"));
            QFile f(proc.filePath(pid + QStringLiteral("/comm")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(comm.toUtf8() + "\n");
            f.close();
            QVERIFY(QFile::link(target, proc.filePath(pid + QStringLiteral("/fd/3"))));
        };
        fakeProcess(QStringLiteral("100"), QStringLiteral("brave"), QStringLiteral("/dev/video0"));
        fakeProcess(QStringLiteral("200"), QStringLiteral("konsole"), QStringLiteral("/dev/pts/1"));
        QCOMPARE(CameraWatcher::scan(proc.path()), QStringList{QStringLiteral("brave")});
    }

    void testLockAlertsOnlyForKeyPresses()
    {
        QTemporaryDir leds;
        QVERIFY(leds.isValid());
        const auto setLed = [&](const char *value) {
            QDir(leds.path()).mkpath(QStringLiteral("input2::numlock"));
            QFile f(leds.filePath(QStringLiteral("input2::numlock/brightness")));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(value);
        };
        setLed("1");
        CapsLockWatcher watcher;
        watcher.setLedRoot(leds.path());
        QSignalSpy pressed(&watcher, &CapsLockWatcher::numLockPressed);
        // Num Lock already on: switching the alerts on or off says nothing about the key.
        watcher.setEnabled(true);
        QCOMPARE(watcher.numLock(), true);
        QCOMPARE(pressed.count(), 0);
        watcher.setEnabled(false);
        QCOMPARE(watcher.numLock(), false);
        QCOMPARE(pressed.count(), 0);
        watcher.setEnabled(true);
        QCOMPARE(pressed.count(), 0);
        setLed("0");
        watcher.pollNow();
        QCOMPARE(pressed.count(), 1);
    }

    void testCapsLockRead()
    {
        QTemporaryDir leds;
        auto fakeLed = [&](const QString &name, const QString &value) {
            QDir(leds.path()).mkpath(name);
            QFile f(leds.filePath(name + QStringLiteral("/brightness")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(value.toUtf8() + "\n");
        };
        fakeLed(QStringLiteral("input2::numlock"), QStringLiteral("1"));
        fakeLed(QStringLiteral("input2::capslock"), QStringLiteral("0"));
        QVERIFY(!CapsLockWatcher::read(leds.path()));
        fakeLed(QStringLiteral("input11::capslock"), QStringLiteral("1"));
        QVERIFY(CapsLockWatcher::read(leds.path()));
        QVERIFY(!CapsLockWatcher::read(leds.filePath(QStringLiteral("missing"))));
        // Num Lock reads from its own LED.
        QVERIFY(CapsLockWatcher::read(leds.path(), QStringLiteral("numlock")));
        fakeLed(QStringLiteral("input2::numlock"), QStringLiteral("0"));
        QVERIFY(!CapsLockWatcher::read(leds.path(), QStringLiteral("numlock")));
        QVERIFY(!CapsLockWatcher::read(leds.path(), QStringLiteral("scrolllock")));
    }

    void testUpdatesParse()
    {
        QCOMPARE(UpdatesWatcher::parse(0, "linux 6.1-1 -> 6.2-1\nfoo 1-1 -> 1-2\n"), 2);
        QCOMPARE(UpdatesWatcher::parse(2, ""), 0);
        QCOMPARE(UpdatesWatcher::parse(1, "boom"), -1);
    }

    void testUpdatesList()
    {
        const QVariantList list = UpdatesWatcher::parseList("linux 6.1-1 -> 6.2-1\n  foo  1-1  ->  1-2 \nnot a package line\n\n");
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("linux"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("from")).toString(), QStringLiteral("6.1-1"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("to")).toString(), QStringLiteral("6.2-1"));
        QCOMPARE(list.at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("foo"));
        QVERIFY(UpdatesWatcher::parseList("").isEmpty());
    }

    void testUpgradeCommand()
    {
        QCOMPARE(UpdatesWatcher::upgradeCommand(true, true), QStringList({QStringLiteral("paru"), QStringLiteral("-Syu")}));
        QCOMPARE(UpdatesWatcher::upgradeCommand(false, true), QStringList({QStringLiteral("yay"), QStringLiteral("-Syu")}));
        QCOMPARE(UpdatesWatcher::upgradeCommand(false, false), QStringList({QStringLiteral("sudo"), QStringLiteral("pacman"), QStringLiteral("-Syu")}));
    }
};

QTEST_MAIN(TestWatchers)
#include "tst_watchers.moc"
