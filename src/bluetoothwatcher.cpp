#include "bluetoothwatcher.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>

namespace
{
const QString kBluez = QStringLiteral("org.bluez");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kAdapterIface = QStringLiteral("org.bluez.Adapter1");
const QString kDeviceIface = QStringLiteral("org.bluez.Device1");
const QString kBatteryIface = QStringLiteral("org.bluez.Battery1");
constexpr int kDiscoveryMs = 15000;
constexpr int kRefreshDelayMs = 120;

QString deviceName(const QVariantMap &device)
{
    const QString alias = device.value(QStringLiteral("Alias")).toString().trimmed();
    return alias.isEmpty() ? device.value(QStringLiteral("Name")).toString().trimmed() : alias;
}
} // namespace

BluetoothWatcher::BluetoothWatcher(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<BluezInterfaces>();
    qDBusRegisterMetaType<BluezObjects>();

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    connect(m_refreshTimer, &QTimer::timeout, this, &BluetoothWatcher::refresh);

    m_discoveryTimer = new QTimer(this);
    m_discoveryTimer->setSingleShot(true);
    m_discoveryTimer->setInterval(kDiscoveryMs);
    connect(m_discoveryTimer, &QTimer::timeout, this, &BluetoothWatcher::stopDiscovery);

    // An empty path matches every device.
    QDBusConnection::systemBus().connect(kBluez, QString(), kProps, QStringLiteral("PropertiesChanged"), this,
                                         SLOT(onPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
    // Devices paired, removed, or their battery interface coming and going.
    const QString om = QStringLiteral("org.freedesktop.DBus.ObjectManager");
    QDBusConnection::systemBus().connect(kBluez, QStringLiteral("/"), om, QStringLiteral("InterfacesAdded"), this, SLOT(onObjectsChanged()));
    QDBusConnection::systemBus().connect(kBluez, QStringLiteral("/"), om, QStringLiteral("InterfacesRemoved"), this, SLOT(onObjectsChanged()));
    refresh();
}

BluetoothWatcher::~BluetoothWatcher() = default;

void BluetoothWatcher::scheduleRefresh()
{
    if (m_refreshTimer && !m_refreshTimer->isActive())
        m_refreshTimer->start(kRefreshDelayMs);
}

void BluetoothWatcher::onObjectsChanged()
{
    scheduleRefresh();
}

void BluetoothWatcher::refresh()
{
    const int generation = ++m_generation;
    auto msg = QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("GetManagedObjects"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, generation] {
        call->deleteLater();
        if (generation != m_generation)
            return;
        const QDBusPendingReply<BluezObjects> reply = *call;
        if (reply.isError()) {
            if (m_active && m_error.isEmpty())
                setError(describeError(reply.error().name(), reply.error().message()));
            const QString name = reply.error().name();
            if (name.contains(QLatin1String("ServiceUnknown")) || name.contains(QLatin1String("NameHasNoOwner"))
                || name.contains(QLatin1String("Disconnected"))) {
                m_adapterPath.clear();
                m_objects.clear();
                applyAdapter(false, false, false);
                if (!m_devices.isEmpty()) {
                    m_devices.clear();
                    Q_EMIT devicesChanged();
                }
                rebuildAllDevices();
            }
            return;
        }
        applyObjects(reply.value());
    });
}

void BluetoothWatcher::applyObjects(const BluezObjects &objects)
{
    m_objects = objects;

    QString adapterPath;
    QVariantMap adapter;
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        const QVariantMap found = it.value().value(kAdapterIface);
        if (found.isEmpty())
            continue;
        const QString path = it.key().path();
        if (adapterPath.isEmpty() || path < adapterPath) {
            adapterPath = path;
            adapter = found;
        }
    }

    m_adapterPath = adapterPath;
    if (adapter.isEmpty())
        applyAdapter(false, false, false);
    else
        applyAdapter(true, adapter.value(QStringLiteral("Powered")).toBool(),
                      adapter.value(QStringLiteral("Discovering")).toBool());

    const QVariantList list = connectedDevices(objects);
    if (list != m_devices) {
        m_devices = list;
        Q_EMIT devicesChanged();
    }
    rebuildAllDevices();
}

void BluetoothWatcher::applyAdapter(bool present, bool powered, bool discovering)
{
    const bool wasPowered = m_powered;
    const bool wasPresent = m_present;
    const bool adapterDiffers = present != m_present || powered != m_powered;
    const bool discoveringDiffers = discovering != m_discovering;
    m_present = present;
    m_powered = powered;
    m_discovering = discovering;

    if (!powered) {
        m_startedDiscovery = false;
        if (m_discoveryTimer)
            m_discoveryTimer->stop();
    }
    if (adapterDiffers)
        Q_EMIT adapterChanged();
    if (discoveringDiffers)
        Q_EMIT discoveringChanged();
    // Start discovery when the adapter comes up; once a scan has run its course and
    // Discovering drops, let it rest until the user asks again.
    if (present && powered && m_active && (!wasPresent || !wasPowered))
        maybeStartDiscovery();
}

void BluetoothWatcher::rebuildAllDevices()
{
    const QVariantList list = deviceList(m_objects, m_powered);
    if (list == m_allDevices)
        return;
    m_allDevices = list;
    Q_EMIT allDevicesChanged();
}

void BluetoothWatcher::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated, const QDBusMessage &message)
{
    const QString path = message.path();
    if (interface == kAdapterIface) {
        if (m_adapterPath.isEmpty() || path != m_adapterPath) {
            scheduleRefresh();
            return;
        }
        bool powered = m_powered;
        bool discovering = m_discovering;
        if (changed.contains(QStringLiteral("Powered")))
            powered = changed.value(QStringLiteral("Powered")).toBool();
        if (changed.contains(QStringLiteral("Discovering")))
            discovering = changed.value(QStringLiteral("Discovering")).toBool();
        if (changed.contains(QStringLiteral("Powered")) || changed.contains(QStringLiteral("Discovering"))) {
            applyAdapter(true, powered, discovering);
            rebuildAllDevices();
        }
        if (invalidated.contains(QStringLiteral("Powered")) || invalidated.contains(QStringLiteral("Discovering")))
            scheduleRefresh();
        return;
    }
    if (interface == kBatteryIface) {
        scheduleRefresh();
        return;
    }
    if (interface != kDeviceIface)
        return;

    const bool connectedChange = changed.contains(QStringLiteral("Connected"));
    if (connectedChange) {
        // The list follows connections; the battery arrives a moment later and refreshes again.
        refresh();
        QTimer::singleShot(3000, this, &BluetoothWatcher::refresh);
        const bool connected = changed.value(QStringLiteral("Connected")).toBool();
        // Battery1 shows up a moment after the connection, so give it time.
        QTimer::singleShot(connected ? 2500 : 0, this, [this, path, connected] { report(path, connected); });
    }

    const bool relevant = connectedChange
        || changed.contains(QStringLiteral("Paired")) || changed.contains(QStringLiteral("Bonded"))
        || changed.contains(QStringLiteral("Trusted")) || changed.contains(QStringLiteral("Name"))
        || changed.contains(QStringLiteral("Alias")) || changed.contains(QStringLiteral("Icon"))
        || changed.contains(QStringLiteral("Address")) || changed.contains(QStringLiteral("RSSI"));
    const bool invalid = invalidated.contains(QStringLiteral("Connected"))
        || invalidated.contains(QStringLiteral("Paired")) || invalidated.contains(QStringLiteral("Bonded"))
        || invalidated.contains(QStringLiteral("Trusted")) || invalidated.contains(QStringLiteral("Name"))
        || invalidated.contains(QStringLiteral("Alias")) || invalidated.contains(QStringLiteral("Icon"))
        || invalidated.contains(QStringLiteral("Address")) || invalidated.contains(QStringLiteral("RSSI"));
    if (relevant || invalid)
        scheduleRefresh();
}

void BluetoothWatcher::report(const QString &path, bool connected)
{
    // By value: the battery lookup runs after this call (and the timer that made it) is gone.
    auto getAll = [path](const QString &iface) {
        auto msg = QDBusMessage::createMethodCall(kBluez, path, kProps, QStringLiteral("GetAll"));
        msg << iface;
        return QDBusConnection::systemBus().asyncCall(msg);
    };
    auto *device = new QDBusPendingCallWatcher(getAll(kDeviceIface), this);
    connect(device, &QDBusPendingCallWatcher::finished, this, [=, this] {
        device->deleteLater();
        const QVariantMap props = QDBusPendingReply<QVariantMap>(*device).value();
        auto *battery = new QDBusPendingCallWatcher(getAll(kBatteryIface), this);
        connect(battery, &QDBusPendingCallWatcher::finished, this, [=, this] {
            battery->deleteLater();
            Q_EMIT deviceChanged(describe(props, QDBusPendingReply<QVariantMap>(*battery).value(), connected));
        });
    });
}

QVariantList BluetoothWatcher::connectedDevices(const BluezObjects &objects)
{
    QList<QVariantMap> found;
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        const QVariantMap device = it.value().value(kDeviceIface);
        if (device.isEmpty() || !device.value(QStringLiteral("Connected")).toBool())
            continue;
        QVariantMap d = describe(device, it.value().value(kBatteryIface), true);
        d.remove(QStringLiteral("connected"));
        d.insert(QStringLiteral("path"), it.key().path());
        found.append(d);
    }
    std::sort(found.begin(), found.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return a.value(QStringLiteral("name")).toString().localeAwareCompare(b.value(QStringLiteral("name")).toString()) < 0;
    });
    QVariantList out;
    for (const QVariantMap &d : found)
        out.append(d);
    return out;
}

QVariantList BluetoothWatcher::deviceList(const BluezObjects &objects, bool powered)
{
    struct Row
    {
        QVariantMap item;
        int group = 2;
        QString name;
        bool hasRssi = false;
        int rssi = 0;
    };
    QList<Row> rows;
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        const QVariantMap device = it.value().value(kDeviceIface);
        if (device.isEmpty())
            continue;

        const bool connected = device.value(QStringLiteral("Connected")).toBool();
        const bool paired = device.value(QStringLiteral("Paired")).toBool();
        const bool bonded = device.value(QStringLiteral("Bonded")).toBool();
        const bool trusted = device.value(QStringLiteral("Trusted")).toBool();
        QString name = deviceName(device);
        const QString address = device.value(QStringLiteral("Address")).toString();

        // Unpaired devices are only worth listing while they are being discovered.
        if (!connected && !paired && !bonded && !trusted && (!powered || name.isEmpty()))
            continue;
        if (name.isEmpty())
            name = address;
        if (name.isEmpty())
            continue;

        const QVariantMap battery = it.value().value(kBatteryIface);
        const bool hasRssi = device.contains(QStringLiteral("RSSI"));

        QVariantMap item;
        item.insert(QStringLiteral("path"), it.key().path());
        item.insert(QStringLiteral("name"), name);
        item.insert(QStringLiteral("address"), address);
        item.insert(QStringLiteral("icon"), device.value(QStringLiteral("Icon"), QStringLiteral("bluetooth")).toString());
        item.insert(QStringLiteral("connected"), connected);
        item.insert(QStringLiteral("paired"), paired);
        item.insert(QStringLiteral("bonded"), bonded);
        item.insert(QStringLiteral("trusted"), trusted);
        item.insert(QStringLiteral("battery"), battery.contains(QStringLiteral("Percentage"))
                                                       ? battery.value(QStringLiteral("Percentage")).toInt()
                                                       : -1);
        item.insert(QStringLiteral("rssi"), hasRssi ? device.value(QStringLiteral("RSSI")).toInt() : 0);
        item.insert(QStringLiteral("hasRssi"), hasRssi);

        Row row;
        row.item = item;
        row.group = connected ? 0 : (paired || bonded || trusted ? 1 : 2);
        row.name = name;
        row.hasRssi = hasRssi;
        row.rssi = item.value(QStringLiteral("rssi")).toInt();
        rows.append(row);
    }

    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        if (a.group != b.group)
            return a.group < b.group;
        if (a.group < 2)
            return a.name.localeAwareCompare(b.name) < 0;
        if (a.hasRssi != b.hasRssi)
            return a.hasRssi;
        if (a.hasRssi && a.rssi != b.rssi)
            return a.rssi > b.rssi;
        return a.name.localeAwareCompare(b.name) < 0;
    });

    QVariantList out;
    out.reserve(rows.size());
    for (const Row &row : rows)
        out.append(row.item);
    return out;
}

QVariantMap BluetoothWatcher::describe(const QVariantMap &device, const QVariantMap &battery, bool connected)
{
    return {
        {QStringLiteral("name"), deviceName(device)},
        {QStringLiteral("icon"), device.value(QStringLiteral("Icon"), QStringLiteral("bluetooth")).toString()},
        {QStringLiteral("connected"), connected},
        {QStringLiteral("battery"), battery.contains(QStringLiteral("Percentage")) ? battery.value(QStringLiteral("Percentage")).toInt() : -1},
    };
}

QString BluetoothWatcher::describeError(const QString &name, const QString &message)
{
    const QString text = message.trimmed();
    if (name.isEmpty())
        return text.isEmpty() ? QStringLiteral("Bluetooth didn't answer") : text;
    if (name.contains(QLatin1String("NotReady")))
        return QStringLiteral("Bluetooth is turned off");
    if (name.contains(QLatin1String("NotAvailable")) || name.contains(QLatin1String("DoesNotExist")))
        return QStringLiteral("That device isn't available");
    if (name.contains(QLatin1String("AlreadyConnected")))
        return QStringLiteral("Already connected");
    if (name.contains(QLatin1String("NotConnected")))
        return QStringLiteral("Not connected");
    if (name.contains(QLatin1String("InProgress")))
        return QStringLiteral("Bluetooth is busy; try again");
    if (name.contains(QLatin1String("Authentication")))
        return QStringLiteral("Pairing failed; check the device");
    if (name.contains(QLatin1String("ConnectionAttemptFailed")) || name.contains(QLatin1String("PageTimedOut")))
        return QStringLiteral("Could not connect to the device");
    if (name.contains(QLatin1String("NotAuthorized")) || name.contains(QLatin1String("NotPermitted")))
        return QStringLiteral("Not allowed to control Bluetooth");
    if (name.contains(QLatin1String("ServiceUnknown")) || name.contains(QLatin1String("NameHasNoOwner"))
        || name.contains(QLatin1String("NoReply")) || name.contains(QLatin1String("Disconnected"))) {
        return QStringLiteral("Bluetooth isn't available");
    }
    if (name.contains(QLatin1String("Failed")))
        return QStringLiteral("Bluetooth refused the request");
    return text.isEmpty() ? QStringLiteral("Bluetooth didn't answer") : text;
}

bool BluetoothWatcher::validAddress(const QString &address)
{
    static const QRegularExpression re(QStringLiteral("^[0-9A-Fa-f]{2}(?::[0-9A-Fa-f]{2}){5}$"));
    return re.match(address).hasMatch();
}

void BluetoothWatcher::setActive(bool active)
{
    if (m_active == active) {
        if (active) {
            refresh();
            maybeStartDiscovery();
        }
        return;
    }
    m_active = active;
    if (active) {
        setError(QString());
        refresh();
        maybeStartDiscovery();
    } else {
        if (m_discoveryTimer)
            m_discoveryTimer->stop();
        if (m_startedDiscovery || m_discoveryCallPending)
            stopDiscovery();
        m_startedDiscovery = false;
    }
}

void BluetoothWatcher::setPowered(bool on)
{
    if (!m_present || m_adapterPath.isEmpty()) {
        setError(QStringLiteral("No Bluetooth adapter"));
        return;
    }
    auto msg = QDBusMessage::createMethodCall(kBluez, m_adapterPath, kProps, QStringLiteral("Set"));
    msg << kAdapterIface << QStringLiteral("Powered") << QVariant::fromValue(QDBusVariant(on));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, on] {
        call->deleteLater();
        const QDBusPendingReply<> reply = *call;
        if (reply.isError()) {
            setError(describeError(reply.error().name(), reply.error().message()));
            return;
        }
        setError(QString());
        if (!on) {
            m_startedDiscovery = false;
            if (m_discoveryTimer)
                m_discoveryTimer->stop();
        }
        scheduleRefresh();
    });
}

void BluetoothWatcher::maybeStartDiscovery()
{
    if (!m_active || !m_present || !m_powered || m_adapterPath.isEmpty())
        return;
    if (m_discovering) {
        if (m_startedDiscovery && m_discoveryTimer && !m_discoveryTimer->isActive())
            m_discoveryTimer->start(kDiscoveryMs);
        return;
    }
    if (m_discoveryCallPending || !m_busyPath.isEmpty())
        return;

    m_discoveryCallPending = true;
    auto msg = QDBusMessage::createMethodCall(kBluez, m_adapterPath, kAdapterIface, QStringLiteral("StartDiscovery"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        m_discoveryCallPending = false;
        const QDBusPendingReply<> reply = *call;
        if (reply.isError()) {
            const QString name = reply.error().name();
            if (name.contains(QLatin1String("InProgress"))) {
                if (!m_active) {
                    stopDiscoveryNow();
                    return;
                }
                m_startedDiscovery = true;
                applyAdapter(m_present, m_powered, true);
                if (m_discoveryTimer)
                    m_discoveryTimer->start(kDiscoveryMs);
                return;
            }
            if (m_active && !name.contains(QLatin1String("NotReady")))
                setError(describeError(name, reply.error().message()));
            return;
        }
        if (!m_active) {
            stopDiscoveryNow();
            return;
        }
        m_startedDiscovery = true;
        applyAdapter(m_present, m_powered, true);
        if (m_discoveryTimer)
            m_discoveryTimer->start(kDiscoveryMs);
    });
}

void BluetoothWatcher::startDiscovery()
{
    if (!m_present) {
        setError(QStringLiteral("No Bluetooth adapter"));
        return;
    }
    if (!m_powered) {
        setError(QStringLiteral("Bluetooth is turned off"));
        return;
    }
    setError(QString());
    if (m_discovering || m_discoveryCallPending) {
        if (m_discoveryTimer)
            m_discoveryTimer->start(kDiscoveryMs);
        scheduleRefresh();
        return;
    }
    maybeStartDiscovery();
}

void BluetoothWatcher::stopDiscoveryNow()
{
    if (!m_present || !m_powered || m_adapterPath.isEmpty())
        return;
    auto msg = QDBusMessage::createMethodCall(kBluez, m_adapterPath, kAdapterIface, QStringLiteral("StopDiscovery"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        const QDBusPendingReply<> reply = *call;
        if (reply.isError() && m_active) {
            const QString name = reply.error().name();
            if (!name.contains(QLatin1String("NotReady")) && !name.contains(QLatin1String("InProgress")))
                setError(describeError(name, reply.error().message()));
        }
        scheduleRefresh();
    });
}

void BluetoothWatcher::stopDiscovery()
{
    if (m_discoveryTimer)
        m_discoveryTimer->stop();
    const bool wasOurs = m_startedDiscovery;
    m_startedDiscovery = false;
    if (!m_present || !m_powered || m_adapterPath.isEmpty())
        return;
    if (!m_discovering && !wasOurs && !m_discoveryCallPending)
        return;
    stopDiscoveryNow();
}

void BluetoothWatcher::connectDevice(const QString &path)
{
    if (busy())
        return;
    if (!m_present) {
        setError(QStringLiteral("No Bluetooth adapter"));
        return;
    }
    if (!m_powered) {
        setError(QStringLiteral("Bluetooth is turned off"));
        return;
    }
    QVariantMap device;
    if (!deviceInfo(path, &device)) {
        setError(QStringLiteral("That device isn't available"));
        return;
    }
    if (device.value(QStringLiteral("Connected")).toBool())
        return;

    const QString address = device.value(QStringLiteral("Address")).toString();
    const bool paired = device.value(QStringLiteral("Paired")).toBool() || device.value(QStringLiteral("Bonded")).toBool();
    const quint64 op = ++m_actionOp;
    setError(QString());
    setBusy(path);
    if (paired)
        connectNow(op, path);
    else
        pairThenConnect(op, path, address);
}

void BluetoothWatcher::pairThenConnect(quint64 op, const QString &path, const QString &address)
{
    if (!validAddress(address)) {
        finishAction(op, QStringLiteral("That device has no valid address"));
        return;
    }
    if (m_pairProcess) {
        finishAction(op, QStringLiteral("Bluetooth is busy; try again"));
        return;
    }

    auto *process = new QProcess(this);
    m_pairProcess = process;
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setProgram(QStringLiteral("bluetoothctl"));
    // NoInputNoOutput pairs headsets and speakers that only show a passkey, and nothing here
    // goes through a shell, so the address cannot turn into an option.
    process->setArguments({QStringLiteral("--agent"), QStringLiteral("NoInputNoOutput"), QStringLiteral("--timeout"),
                           QStringLiteral("25"), QStringLiteral("pair"), address.toUpper()});

    connect(process, &QProcess::errorOccurred, this, [this, op, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || m_pairProcess != process)
            return;
        m_pairProcess = nullptr;
        process->deleteLater();
        finishAction(op, QStringLiteral("Could not start pairing"));
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, op, process, path](int code, QProcess::ExitStatus status) {
        if (m_pairProcess != process)
            return;
        m_pairProcess = nullptr;
        const QString output = QString::fromUtf8(process->readAll()).trimmed();
        process->deleteLater();
        if (op != m_actionOp)
            return;

        const bool paired = output.contains(QStringLiteral("Pairing successful"), Qt::CaseInsensitive)
            || output.contains(QStringLiteral("AlreadyExists"), Qt::CaseInsensitive)
            || output.contains(QStringLiteral("Already paired"), Qt::CaseInsensitive)
            || (status == QProcess::NormalExit && code == 0 && output.contains(QStringLiteral("Paired: yes"), Qt::CaseInsensitive));
        if (paired) {
            // Let BlueZ finish writing the bond before connecting.
            QTimer::singleShot(250, this, [this, op, path] {
                if (op == m_actionOp)
                    connectNow(op, path);
            });
            return;
        }

        QString message;
        static const QRegularExpression errorRe(QStringLiteral("org\\.bluez\\.Error\\.([A-Za-z0-9]+)"));
        const auto match = errorRe.match(output);
        if (match.hasMatch()) {
            message = describeError(QStringLiteral("org.bluez.Error.") + match.captured(1), output);
        } else if (output.contains(QStringLiteral("not available"), Qt::CaseInsensitive)) {
            message = QStringLiteral("That device isn't available");
        } else if (output.contains(QStringLiteral("InProgress"), Qt::CaseInsensitive)) {
            message = QStringLiteral("Bluetooth is busy; try again");
        } else if (output.contains(QStringLiteral("Authentication"), Qt::CaseInsensitive)) {
            message = QStringLiteral("Pairing failed; check the device");
        } else if (status == QProcess::CrashExit) {
            message = QStringLiteral("Pairing timed out");
        } else {
            message = QStringLiteral("Could not pair with ") + labelFor(path);
        }
        finishAction(op, message);
    });

    QTimer::singleShot(40000, this, [this, op, process] {
        if (op == m_actionOp && m_pairProcess == process && process->state() != QProcess::NotRunning)
            process->kill();
    });
    process->start();
}

void BluetoothWatcher::connectNow(quint64 op, const QString &path)
{
    auto msg = QDBusMessage::createMethodCall(kBluez, path, kDeviceIface, QStringLiteral("Connect"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 30000), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, op] {
        call->deleteLater();
        if (op != m_actionOp)
            return;
        const QDBusPendingReply<> reply = *call;
        if (reply.isError()) {
            finishAction(op, describeError(reply.error().name(), reply.error().message()));
            return;
        }
        finishAction(op);
    });
}

void BluetoothWatcher::disconnectDevice(const QString &path)
{
    if (busy())
        return;
    QVariantMap device;
    if (!deviceInfo(path, &device)) {
        setError(QStringLiteral("That device isn't available"));
        return;
    }
    if (!device.value(QStringLiteral("Connected")).toBool())
        return;

    const quint64 op = ++m_actionOp;
    setError(QString());
    setBusy(path);
    auto msg = QDBusMessage::createMethodCall(kBluez, path, kDeviceIface, QStringLiteral("Disconnect"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 15000), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, op] {
        call->deleteLater();
        if (op != m_actionOp)
            return;
        const QDBusPendingReply<> reply = *call;
        if (reply.isError()) {
            finishAction(op, describeError(reply.error().name(), reply.error().message()));
            return;
        }
        finishAction(op);
    });
}

void BluetoothWatcher::finishAction(quint64 op, const QString &failure)
{
    if (op != m_actionOp)
        return;
    ++m_actionOp;
    setBusy(QString());
    if (!failure.isEmpty())
        setError(failure);
    scheduleRefresh();
    if (m_active && m_present && m_powered)
        maybeStartDiscovery();
}

void BluetoothWatcher::clearError()
{
    setError(QString());
}

void BluetoothWatcher::setBusy(const QString &path)
{
    if (m_busyPath == path)
        return;
    m_busyPath = path;
    Q_EMIT busyChanged();
}

void BluetoothWatcher::setError(const QString &message)
{
    if (m_error == message)
        return;
    m_error = message;
    Q_EMIT errorChanged();
}

bool BluetoothWatcher::deviceInfo(const QString &path, QVariantMap *device, QVariantMap *battery) const
{
    const auto it = m_objects.constFind(QDBusObjectPath(path));
    if (it == m_objects.cend())
        return false;
    const QVariantMap found = it.value().value(kDeviceIface);
    if (found.isEmpty())
        return false;
    if (device)
        *device = found;
    if (battery)
        *battery = it.value().value(kBatteryIface);
    return true;
}

QString BluetoothWatcher::labelFor(const QString &path) const
{
    QVariantMap device;
    if (!deviceInfo(path, &device))
        return QStringLiteral("the device");
    QString name = deviceName(device);
    if (name.isEmpty())
        name = device.value(QStringLiteral("Address")).toString();
    return name.isEmpty() ? QStringLiteral("the device") : name;
}
