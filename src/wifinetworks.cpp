#include "wifinetworks.h"

#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QMetaType>
#include <QSharedPointer>
#include <QTimer>
#include <QUuid>
#include <algorithm>

namespace
{
const QString kNm = QStringLiteral("org.freedesktop.NetworkManager");
const QString kNmPath = QStringLiteral("/org/freedesktop/NetworkManager");
const QString kSettingsPath = QStringLiteral("/org/freedesktop/NetworkManager/Settings");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kSettingsIface = QStringLiteral("org.freedesktop.NetworkManager.Settings");
const QString kConnectionIface = QStringLiteral("org.freedesktop.NetworkManager.Settings.Connection");
const QString kWirelessIface = QStringLiteral("org.freedesktop.NetworkManager.Device.Wireless");
const QString kAccessPointIface = QStringLiteral("org.freedesktop.NetworkManager.AccessPoint");
const QString kActiveIface = QStringLiteral("org.freedesktop.NetworkManager.Connection.Active");
const QString kDeviceIface = QStringLiteral("org.freedesktop.NetworkManager.Device");

constexpr uint kPrivacy = 0x1; // NM_802_11_AP_FLAGS_PRIVACY
constexpr uint kPairWep40 = 0x1;
constexpr uint kPairWep104 = 0x2;
constexpr uint kGroupWep40 = 0x10;
constexpr uint kGroupWep104 = 0x20;
constexpr uint kWepFlags = kPairWep40 | kPairWep104 | kGroupWep40 | kGroupWep104;
constexpr uint kKeyPsk = 0x100;
constexpr uint kKey8021x = 0x200;
constexpr uint kKeySae = 0x400;
constexpr uint kKeyOwe = 0x800;
constexpr uint kKeyOweTm = 0x1000;
constexpr uint kKeyEapSuiteB = 0x2000;

QStringList pathsFromVariant(const QVariant &value)
{
    QStringList out;
    if (value.metaType() == QMetaType::fromType<QList<QDBusObjectPath>>()) {
        for (const QDBusObjectPath &p : value.value<QList<QDBusObjectPath>>())
            out.append(p.path());
        return out;
    }
    if (value.metaType() == QMetaType::fromType<QDBusArgument>()) {
        const QDBusArgument arg = value.value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            QDBusObjectPath p;
            arg >> p;
            if (!p.path().isEmpty())
                out.append(p.path());
        }
        arg.endArray();
        return out;
    }
    if (value.metaType() == QMetaType::fromType<QStringList>())
        return value.toStringList();
    return out;
}

QString objectPathFromVariant(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QDBusObjectPath>())
        return value.value<QDBusObjectPath>().path();
    if (value.metaType() == QMetaType::fromType<QString>())
        return value.toString();
    if (value.metaType() == QMetaType::fromType<QDBusArgument>()) {
        const QDBusArgument arg = value.value<QDBusArgument>();
        QDBusObjectPath path;
        arg >> path;
        return path.path();
    }
    return {};
}

QByteArray bytesFromVariant(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QByteArray>())
        return value.toByteArray();
    if (value.metaType() == QMetaType::fromType<QDBusArgument>()) {
        const QDBusArgument arg = value.value<QDBusArgument>();
        QByteArray bytes;
        arg.beginArray();
        while (!arg.atEnd()) {
            uchar b = 0;
            arg >> b;
            bytes.append(char(b));
        }
        arg.endArray();
        return bytes;
    }
    if (value.metaType() == QMetaType::fromType<QList<uchar>>()) {
        QByteArray bytes;
        const auto list = value.value<QList<uchar>>();
        bytes.reserve(list.size());
        for (uchar b : list)
            bytes.append(char(b));
        return bytes;
    }
    return {};
}

bool allHex(const QString &text)
{
    if (text.isEmpty())
        return false;
    for (const QChar c : text) {
        const ushort u = c.unicode();
        const bool digit = u >= '0' && u <= '9';
        const bool lower = u >= 'a' && u <= 'f';
        const bool upper = u >= 'A' && u <= 'F';
        if (!digit && !lower && !upper)
            return false;
    }
    return true;
}

uint keyMgmt(uint wpaFlags, uint rsnFlags)
{
    return wpaFlags | rsnFlags;
}

// 0 when unusable, 1 for a direct hex/ASCII key, 2 for a passphrase.
uint wepKeyType(const QString &password)
{
    const int n = password.length();
    if (n == 10 || n == 26)
        return allHex(password) ? 1 : (n >= 8 && n <= 63 ? 2 : 0);
    if (n == 5 || n == 13)
        return 1;
    if (n >= 8 && n <= 63)
        return 2;
    return 0;
}

QString keyMgmtValue(uint wpaFlags, uint rsnFlags)
{
    const uint km = keyMgmt(wpaFlags, rsnFlags);
    if (km & kKeyEapSuiteB)
        return QStringLiteral("wpa-eap-suite-b-192");
    if (km & kKey8021x)
        return QStringLiteral("wpa-eap");
    if (km & kKeySae)
        return (km & kKeyPsk) ? QStringLiteral("wpa-psk") : QStringLiteral("sae");
    if (km & (kKeyOwe | kKeyOweTm))
        return QStringLiteral("owe");
    if (km & kKeyPsk)
        return QStringLiteral("wpa-psk");
    return QStringLiteral("none");
}

QVariantMap securitySection(uint flags, uint wpaFlags, uint rsnFlags, const QString &password)
{
    QVariantMap sec;
    sec.insert(QStringLiteral("key-mgmt"), keyMgmtValue(wpaFlags, rsnFlags));
    const uint km = keyMgmt(wpaFlags, rsnFlags);
    if (km & (kKeyEapSuiteB | kKey8021x))
        return sec;
    if (km & (kKeyPsk | kKeySae)) {
        if (!password.isEmpty())
            sec.insert(QStringLiteral("psk"), password);
        return sec;
    }
    if (km & (kKeyOwe | kKeyOweTm))
        return sec;
    if (WifiNetworks::isSecured(flags, wpaFlags, rsnFlags)) {
        const uint type = wepKeyType(password);
        if (!password.isEmpty()) {
            sec.insert(QStringLiteral("wep-key0"), password);
            if (type)
                sec.insert(QStringLiteral("wep-key-type"), type);
        }
    }
    return sec;
}

QVariantMap summaryItem(const WifiNetwork &network)
{
    QVariantMap item;
    item.insert(QStringLiteral("ssid"), QString::fromUtf8(network.ssid));
    item.insert(QStringLiteral("path"), network.path);
    item.insert(QStringLiteral("devicePath"), network.devicePath);
    item.insert(QStringLiteral("strength"), qBound(0, network.strength, 100));
    item.insert(QStringLiteral("security"), WifiNetworks::securityLabel(network.flags, network.wpaFlags, network.rsnFlags));
    item.insert(QStringLiteral("secured"), WifiNetworks::isSecured(network.flags, network.wpaFlags, network.rsnFlags));
    item.insert(QStringLiteral("needsPassword"), WifiNetworks::needsPassword(network.flags, network.wpaFlags, network.rsnFlags));
    item.insert(QStringLiteral("enterprise"), WifiNetworks::isEnterprise(network.flags, network.wpaFlags, network.rsnFlags));
    item.insert(QStringLiteral("saved"), !network.savedPath.isEmpty());
    item.insert(QStringLiteral("savedPath"), network.savedPath);
    item.insert(QStringLiteral("connected"), network.active);
    return item;
}

QVariantList summarized(const QList<WifiNetwork> &found, QHash<QString, WifiNetwork> *selected)
{
    struct Best
    {
        WifiNetwork network;
        bool valid = false;
        QString savedPath;
        qlonglong timestamp = -1;
    };
    QHash<QByteArray, Best> best;
    QList<QByteArray> order;
    for (const WifiNetwork &network : found) {
        if (network.ssid.isEmpty() || network.ssid.size() > 32)
            continue;
        auto it = best.find(network.ssid);
        if (it == best.end()) {
            Best entry;
            entry.network = network;
            entry.valid = true;
            entry.savedPath = network.savedPath;
            entry.timestamp = network.savedPath.isEmpty() ? -1 : network.timestamp;
            best.insert(network.ssid, entry);
            order.append(network.ssid);
            continue;
        }
        Best &entry = it.value();
        if (!entry.savedPath.isEmpty() && !network.savedPath.isEmpty() && network.timestamp > entry.timestamp) {
            entry.savedPath = network.savedPath;
            entry.timestamp = network.timestamp;
        } else if (entry.savedPath.isEmpty() && !network.savedPath.isEmpty()) {
            entry.savedPath = network.savedPath;
            entry.timestamp = network.timestamp;
        }
        const int oldStrength = qBound(0, entry.network.strength, 100);
        const int newStrength = qBound(0, network.strength, 100);
        const bool replace = (network.active && !entry.network.active)
            || (network.active == entry.network.active && newStrength > oldStrength);
        if (replace) {
            const QString savedPath = entry.savedPath;
            const qlonglong timestamp = entry.timestamp;
            entry.network = network;
            entry.savedPath = savedPath;
            entry.timestamp = timestamp;
        }
    }
    QList<QByteArray> keys = order;
    QList<QVariantMap> items;
    items.reserve(keys.size());
    QHash<QString, WifiNetwork> chosen;
    for (const QByteArray &key : keys) {
        Best entry = best.value(key);
        WifiNetwork network = entry.network;
        network.savedPath = entry.savedPath;
        network.timestamp = entry.timestamp < 0 ? 0 : entry.timestamp;
        const QVariantMap item = summaryItem(network);
        items.append(item);
        if (selected)
            chosen.insert(item.value(QStringLiteral("ssid")).toString(), network);
    }
    std::sort(items.begin(), items.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const bool ac = a.value(QStringLiteral("connected")).toBool();
        const bool bc = b.value(QStringLiteral("connected")).toBool();
        if (ac != bc)
            return ac;
        const int as = a.value(QStringLiteral("strength")).toInt();
        const int bs = b.value(QStringLiteral("strength")).toInt();
        if (as != bs)
            return as > bs;
        return a.value(QStringLiteral("ssid")).toString().localeAwareCompare(b.value(QStringLiteral("ssid")).toString()) < 0;
    });
    QVariantList out;
    for (const QVariantMap &item : items)
        out.append(item);
    if (selected)
        *selected = chosen;
    return out;
}

QString activeFailureReason(uint reason, const QString &ssid)
{
    switch (reason) {
    case 6: // CONNECT_TIMEOUT
    case 7: // SERVICE_START_TIMEOUT
        return QStringLiteral("The connection timed out");
    case 9: // NO_SECRETS
        return QStringLiteral("The network needs its password");
    case 10: // LOGIN_FAILED
        return QStringLiteral("Could not connect: check the password");
    case 14: // DEVICE_REMOVED
        return QStringLiteral("The Wi-Fi adapter went away");
    default:
        return QStringLiteral("Could not connect to ") + ssid;
    }
}
} // namespace

QDBusArgument &operator<<(QDBusArgument &arg, const NmSettings &settings)
{
    arg.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QVariantMap>());
    for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
        arg.beginMapEntry();
        arg << it.key() << it.value();
        arg.endMapEntry();
    }
    arg.endMap();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, NmSettings &settings)
{
    settings.clear();
    arg.beginMap();
    while (!arg.atEnd()) {
        arg.beginMapEntry();
        QString key;
        arg >> key;
        QVariantMap inner;
        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            QString k;
            QVariant value;
            arg >> k >> value;
            inner.insert(k, value);
            arg.endMapEntry();
        }
        arg.endMap();
        arg.endMapEntry();
        settings.insert(key, inner);
    }
    arg.endMap();
    return arg;
}

WifiNetworks::WifiNetworks(QObject *parent)
    : QObject(parent)
{
    static const bool registered = [] {
        qRegisterMetaType<NmSettings>();
        qDBusRegisterMetaType<NmSettings>();
        return true;
    }();
    Q_UNUSED(registered);

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    connect(m_refreshTimer, &QTimer::timeout, this, &WifiNetworks::refresh);

    m_scanTimer = new QTimer(this);
    m_scanTimer->setSingleShot(true);
    connect(m_scanTimer, &QTimer::timeout, this, [this] {
        setScanning(false);
        if (m_active)
            refresh();
    });

    m_connectTimer = new QTimer(this);
    m_connectTimer->setSingleShot(true);
    connect(m_connectTimer, &QTimer::timeout, this, [this] {
        if (!m_pendingActivePath.isEmpty())
            failConnect(m_connectOp, QStringLiteral("The connection timed out"));
    });

    readEnabled();
}

WifiNetworks::~WifiNetworks() = default;

QString WifiNetworks::securityLabel(uint flags, uint wpaFlags, uint rsnFlags)
{
    const uint km = keyMgmt(wpaFlags, rsnFlags);
    if (km & kKeyEapSuiteB)
        return QStringLiteral("WPA3 Enterprise");
    if (km & kKey8021x)
        return QStringLiteral("WPA2 Enterprise");
    if (km & kKeySae)
        return (km & kKeyPsk) ? QStringLiteral("WPA2/WPA3") : QStringLiteral("WPA3");
    if (km & kKeyPsk) {
        const bool wpa = (wpaFlags & kKeyPsk) != 0;
        const bool rsn = (rsnFlags & kKeyPsk) != 0;
        if (wpa && rsn)
            return QStringLiteral("WPA/WPA2");
        return rsn ? QStringLiteral("WPA2") : QStringLiteral("WPA");
    }
    if (km & (kKeyOwe | kKeyOweTm))
        return QStringLiteral("Enhanced Open");
    if (isSecured(flags, wpaFlags, rsnFlags))
        return QStringLiteral("WEP");
    return QStringLiteral("Open");
}

bool WifiNetworks::isSecured(uint flags, uint wpaFlags, uint rsnFlags)
{
    return (flags & kPrivacy) || keyMgmt(wpaFlags, rsnFlags) != 0 || ((wpaFlags | rsnFlags) & kWepFlags) != 0;
}

bool WifiNetworks::isEnterprise(uint flags, uint wpaFlags, uint rsnFlags)
{
    Q_UNUSED(flags);
    return (keyMgmt(wpaFlags, rsnFlags) & (kKey8021x | kKeyEapSuiteB)) != 0;
}

bool WifiNetworks::needsPassword(uint flags, uint wpaFlags, uint rsnFlags)
{
    if (isEnterprise(flags, wpaFlags, rsnFlags))
        return false;
    const uint km = keyMgmt(wpaFlags, rsnFlags);
    if (km & (kKeyPsk | kKeySae))
        return true;
    if (km & (kKeyOwe | kKeyOweTm))
        return false;
    return isSecured(flags, wpaFlags, rsnFlags);
}

bool WifiNetworks::validPassword(uint flags, uint wpaFlags, uint rsnFlags, const QString &password)
{
    if (isEnterprise(flags, wpaFlags, rsnFlags) || !needsPassword(flags, wpaFlags, rsnFlags))
        return true;
    const uint km = keyMgmt(wpaFlags, rsnFlags);
    if (km & (kKeyPsk | kKeySae)) {
        if (password.size() >= 8 && password.size() <= 63)
            return true;
        return password.size() == 64 && allHex(password);
    }
    return wepKeyType(password) != 0;
}

NmSettings WifiNetworks::buildSettings(const QByteArray &ssid, uint flags, uint wpaFlags, uint rsnFlags, const QString &password)
{
    NmSettings settings;
    QVariantMap connection;
    connection.insert(QStringLiteral("id"), QString::fromUtf8(ssid));
    connection.insert(QStringLiteral("type"), QStringLiteral("802-11-wireless"));
    connection.insert(QStringLiteral("uuid"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    connection.insert(QStringLiteral("autoconnect"), true);
    settings.insert(QStringLiteral("connection"), connection);

    QVariantMap wireless;
    wireless.insert(QStringLiteral("ssid"), ssid);
    wireless.insert(QStringLiteral("mode"), QStringLiteral("infrastructure"));
    const bool secured = isSecured(flags, wpaFlags, rsnFlags);
    if (secured)
        wireless.insert(QStringLiteral("security"), QStringLiteral("802-11-wireless-security"));
    settings.insert(QStringLiteral("802-11-wireless"), wireless);
    if (secured)
        settings.insert(QStringLiteral("802-11-wireless-security"), securitySection(flags, wpaFlags, rsnFlags, password));
    return settings;
}

NmSettings WifiNetworks::updateSettings(const NmSettings &existing, uint flags, uint wpaFlags, uint rsnFlags, const QString &password)
{
    NmSettings settings = existing;
    QVariantMap wireless = settings.value(QStringLiteral("802-11-wireless"));
    const bool secured = isSecured(flags, wpaFlags, rsnFlags);
    if (secured)
        wireless.insert(QStringLiteral("security"), QStringLiteral("802-11-wireless-security"));
    else
        wireless.remove(QStringLiteral("security"));
    settings.insert(QStringLiteral("802-11-wireless"), wireless);

    if (!secured) {
        settings.remove(QStringLiteral("802-11-wireless-security"));
        return settings;
    }

    QVariantMap sec = settings.value(QStringLiteral("802-11-wireless-security"));
    const uint km = keyMgmt(wpaFlags, rsnFlags);
    const bool enterprise = isEnterprise(flags, wpaFlags, rsnFlags);
    const bool owe = !enterprise && !(km & (kKeyPsk | kKeySae)) && (km & (kKeyOwe | kKeyOweTm));
    if (enterprise) {
        for (const QString &key : {QStringLiteral("psk"), QStringLiteral("psk-flags"), QStringLiteral("wep-key0"),
                                   QStringLiteral("wep-key-type"), QStringLiteral("wep-key-flags")})
            sec.remove(key);
        sec.insert(QStringLiteral("key-mgmt"), keyMgmtValue(wpaFlags, rsnFlags));
    } else if (km & (kKeyPsk | kKeySae)) {
        for (const QString &key : {QStringLiteral("wep-key0"), QStringLiteral("wep-key-type"), QStringLiteral("wep-key-flags")})
            sec.remove(key);
        const bool saeOnly = (km & kKeySae) && !(km & kKeyPsk);
        sec.insert(QStringLiteral("key-mgmt"), saeOnly ? QStringLiteral("sae") : QStringLiteral("wpa-psk"));
        if (!password.isEmpty()) {
            sec.insert(QStringLiteral("psk"), password);
            sec.insert(QStringLiteral("psk-flags"), uint(0));
        }
    } else if (owe) {
        for (const QString &key : {QStringLiteral("psk"), QStringLiteral("psk-flags"), QStringLiteral("wep-key0"),
                                   QStringLiteral("wep-key-type"), QStringLiteral("wep-key-flags")})
            sec.remove(key);
        sec.insert(QStringLiteral("key-mgmt"), keyMgmtValue(wpaFlags, rsnFlags));
    } else {
        for (const QString &key : {QStringLiteral("psk"), QStringLiteral("psk-flags")})
            sec.remove(key);
        sec.insert(QStringLiteral("key-mgmt"), QStringLiteral("none"));
        if (!password.isEmpty()) {
            const uint type = wepKeyType(password);
            sec.insert(QStringLiteral("wep-key0"), password);
            if (type)
                sec.insert(QStringLiteral("wep-key-type"), type);
            sec.insert(QStringLiteral("wep-key-flags"), uint(0));
        }
    }
    settings.insert(QStringLiteral("802-11-wireless-security"), sec);
    return settings;
}

bool WifiNetworks::parseProfile(const NmSettings &settings, QByteArray *ssid, qlonglong *timestamp)
{
    const QVariantMap connection = settings.value(QStringLiteral("connection"));
    const QString type = connection.value(QStringLiteral("type")).toString();
    if (!type.isEmpty() && type != QLatin1String("802-11-wireless"))
        return false;
    const QVariantMap wireless = settings.value(QStringLiteral("802-11-wireless"));
    const QByteArray bytes = bytesFromVariant(wireless.value(QStringLiteral("ssid")));
    if (bytes.isEmpty() || bytes.size() > 32)
        return false;
    if (ssid)
        *ssid = bytes;
    if (timestamp)
        *timestamp = connection.value(QStringLiteral("timestamp")).toLongLong();
    return true;
}

QVariantList WifiNetworks::summarize(const QList<WifiNetwork> &found)
{
    return summarized(found, nullptr);
}

QString WifiNetworks::describeError(const QDBusError &error)
{
    const QString name = error.name();
    const QString message = error.message().trimmed();
    if (name.contains(QLatin1String("ServiceUnknown")) || name.contains(QLatin1String("NoReply"))
        || name.contains(QLatin1String("NameHasNoOwner")) || name.contains(QLatin1String("Disconnected"))) {
        return QStringLiteral("NetworkManager isn't available");
    }
    if (name.contains(QLatin1String("NotAuthorized")) || name.contains(QLatin1String("AccessDenied"))
        || name.contains(QLatin1String("PermissionDenied"))) {
        return QStringLiteral("Not allowed to change Wi-Fi");
    }
    if (name.contains(QLatin1String("Secrets")) || name.contains(QLatin1String("NoSecrets")))
        return QStringLiteral("The network needs its password");
    if (name.contains(QLatin1String("AuthFailed")) || name.contains(QLatin1String("Wifi.AuthFailed")))
        return QStringLiteral("Could not connect: check the password");
    if (name.contains(QLatin1String("Wifi.Disabled")) || name.contains(QLatin1String("NetworkManager.Disabled")))
        return QStringLiteral("Wi-Fi is turned off");
    if (name.contains(QLatin1String("NotAllowed")))
        return QStringLiteral("A scan was just started; try again");
    if (name.contains(QLatin1String("InvalidProperty")) || name.contains(QLatin1String("InvalidSetting"))
        || name.contains(QLatin1String("InvalidConnection"))) {
        return QStringLiteral("Those Wi-Fi settings aren't valid");
    }
    if (name.contains(QLatin1String("UnknownConnection")) || name.contains(QLatin1String("NoConnection"))
        || name.contains(QLatin1String("ConnectionNotAvailable"))) {
        return QStringLiteral("That network isn't available");
    }
    if (name.contains(QLatin1String("AccessPointNotFound")))
        return QStringLiteral("The network went out of range");
    if (name.contains(QLatin1String("Timeout")))
        return QStringLiteral("The connection timed out");
    if (message.contains(QLatin1String("password"), Qt::CaseInsensitive) || message.contains(QLatin1String("secret"), Qt::CaseInsensitive))
        return QStringLiteral("Could not connect: check the password");
    return message.isEmpty() ? QStringLiteral("NetworkManager didn't answer") : message;
}

void WifiNetworks::subscribe(bool on)
{
    if (m_subscribed == on)
        return;
    m_subscribed = on;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (on) {
        bus.connect(kNm, kNmPath, kProps, QStringLiteral("PropertiesChanged"), this,
                    SLOT(onRootPropertiesChanged(QString, QVariantMap, QStringList)));
        bus.connect(kNm, QString(), kProps, QStringLiteral("PropertiesChanged"), this,
                    SLOT(onPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
        bus.connect(kNm, kSettingsPath, kSettingsIface, QStringLiteral("ConnectionAdded"), this, SLOT(onConnectionsChanged()));
        bus.connect(kNm, kSettingsPath, kSettingsIface, QStringLiteral("ConnectionRemoved"), this, SLOT(onConnectionsChanged()));
        bus.connect(kNm, QString(), kConnectionIface, QStringLiteral("Updated"), this, SLOT(onConnectionUpdated()));
        bus.connect(kNm, QString(), kConnectionIface, QStringLiteral("Removed"), this, SLOT(onConnectionUpdated()));
    } else {
        bus.disconnect(kNm, kNmPath, kProps, QStringLiteral("PropertiesChanged"), this,
                       SLOT(onRootPropertiesChanged(QString, QVariantMap, QStringList)));
        bus.disconnect(kNm, QString(), kProps, QStringLiteral("PropertiesChanged"), this,
                       SLOT(onPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
        bus.disconnect(kNm, kSettingsPath, kSettingsIface, QStringLiteral("ConnectionAdded"), this, SLOT(onConnectionsChanged()));
        bus.disconnect(kNm, kSettingsPath, kSettingsIface, QStringLiteral("ConnectionRemoved"), this, SLOT(onConnectionsChanged()));
        bus.disconnect(kNm, QString(), kConnectionIface, QStringLiteral("Updated"), this, SLOT(onConnectionUpdated()));
        bus.disconnect(kNm, QString(), kConnectionIface, QStringLiteral("Removed"), this, SLOT(onConnectionUpdated()));
    }
}

void WifiNetworks::maybeUnsubscribe()
{
    if (m_subscribed && !m_active && m_busySsid.isEmpty() && m_pendingActivePath.isEmpty())
        subscribe(false);
}

void WifiNetworks::readEnabled()
{
    auto msg = QDBusMessage::createMethodCall(kNm, kNmPath, kProps, QStringLiteral("Get"));
    msg << QStringLiteral("org.freedesktop.NetworkManager") << QStringLiteral("WirelessEnabled");
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *call;
        if (reply.isError())
            return;
        setEnabledState(reply.value().variant().toBool());
    });
}

void WifiNetworks::setActive(bool active)
{
    if (m_active == active) {
        if (active) {
            m_scanWanted = true;
            refresh();
            if (m_enabled && !m_devicePath.isEmpty())
                requestScanIfReady();
        }
        return;
    }
    m_active = active;
    if (active) {
        subscribe(true);
        setError(QString());
        m_scanWanted = true;
        m_profilesDirty = true;
        refresh();
        if (m_enabled && !m_devicePath.isEmpty())
            requestScanIfReady();
    } else {
        ++m_profileRequest;
        m_scanWanted = false;
        if (m_refreshTimer)
            m_refreshTimer->stop();
        if (m_scanTimer)
            m_scanTimer->stop();
        setScanning(false);
        setError(QString());
        ++m_generation;
        maybeUnsubscribe();
    }
}

void WifiNetworks::clearError()
{
    setError(QString());
}

void WifiNetworks::setEnabled(bool on)
{
    auto msg = QDBusMessage::createMethodCall(kNm, kNmPath, kProps, QStringLiteral("Set"));
    msg << QStringLiteral("org.freedesktop.NetworkManager") << QStringLiteral("WirelessEnabled")
        << QVariant::fromValue(QDBusVariant(on));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, on] {
        call->deleteLater();
        const QDBusPendingReply<> reply = *call;
        if (reply.isError()) {
            setError(describeError(reply.error()));
            return;
        }
        setError(QString());
        setEnabledState(on);
        if (on) {
            m_scanWanted = true;
            if (m_active)
                scheduleRefresh(150);
        } else {
            m_scanWanted = false;
        }
    });
}

void WifiNetworks::refresh()
{
    const int generation = ++m_generation;
    if (m_active && m_profilesDirty)
        refreshProfiles();

    auto msg = QDBusMessage::createMethodCall(kNm, kNmPath, kProps, QStringLiteral("GetAll"));
    msg << QStringLiteral("org.freedesktop.NetworkManager");
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, generation] {
        call->deleteLater();
        if (generation != m_generation)
            return;
        const QDBusPendingReply<QVariantMap> reply = *call;
        if (reply.isError()) {
            applyNoDevice(false);
            setEnabledState(false);
            setError(describeError(reply.error()));
            return;
        }
        const QVariantMap root = reply.value();
        const bool enabled = root.value(QStringLiteral("WirelessEnabled")).toBool();
        setEnabledState(enabled);
        if (!enabled) {
            m_rawNetworks.clear();
            rebuildNetworks();
        }
        const QStringList devices = pathsFromVariant(root.value(QStringLiteral("Devices")));
        if (!m_devicePath.isEmpty() && devices.contains(m_devicePath)) {
            fetchWireless(generation, m_devicePath);
        } else {
            m_devicePath.clear();
            discoverDevice(generation, devices);
        }
    });
}

void WifiNetworks::discoverDevice(int generation, const QStringList &devicePaths)
{
    if (devicePaths.isEmpty()) {
        applyNoDevice(true);
        return;
    }
    struct State
    {
        int generation = 0;
        int pending = 0;
        QString devicePath;
    };
    auto state = QSharedPointer<State>::create();
    state->generation = generation;
    state->pending = devicePaths.size();
    for (const QString &path : devicePaths) {
        auto msg = QDBusMessage::createMethodCall(kNm, path, kProps, QStringLiteral("GetAll"));
        msg << kDeviceIface;
        auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
        connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, state, path] {
            call->deleteLater();
            if (state->generation != m_generation)
                return;
            const QDBusPendingReply<QVariantMap> reply = *call;
            if (!reply.isError() && reply.value().value(QStringLiteral("DeviceType")).toUInt() == 2) {
                if (state->devicePath.isEmpty() || path < state->devicePath)
                    state->devicePath = path;
            }
            if (--state->pending == 0) {
                if (state->devicePath.isEmpty()) {
                    applyNoDevice(true);
                } else if (state->generation == m_generation) {
                    m_devicePath = state->devicePath;
                    fetchWireless(state->generation, m_devicePath);
                }
            }
        });
    }
}

void WifiNetworks::fetchWireless(int generation, const QString &devicePath)
{
    auto msg = QDBusMessage::createMethodCall(kNm, devicePath, kProps, QStringLiteral("GetAll"));
    msg << kWirelessIface;
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, generation, devicePath] {
        call->deleteLater();
        if (generation != m_generation)
            return;
        const QDBusPendingReply<QVariantMap> reply = *call;
        if (reply.isError()) {
            m_devicePath.clear();
            applyNoDevice(true);
            setError(describeError(reply.error()));
            return;
        }
        const QVariantMap wireless = reply.value();
        const QString activePath = objectPathFromVariant(wireless.value(QStringLiteral("ActiveAccessPoint")));
        const qlonglong scanTime = wireless.value(QStringLiteral("LastScan")).toLongLong();
        if (m_scanning && scanTime > m_scanBaseline) {
            setScanning(false);
            if (m_scanTimer)
                m_scanTimer->stop();
        }
        if (scanTime > 0)
            m_lastScan = scanTime;

        requestScanIfReady();

        const QStringList apPaths = pathsFromVariant(wireless.value(QStringLiteral("AccessPoints")));
        if (apPaths.isEmpty()) {
            applyNetworks({}, true);
            return;
        }
        struct ApState
        {
            int generation = 0;
            int pending = 0;
            QString devicePath;
            QString activePath;
            QList<WifiNetwork> raw;
        };
        auto state = QSharedPointer<ApState>::create();
        state->generation = generation;
        state->devicePath = devicePath;
        state->activePath = activePath;
        QStringList unique;
        for (const QString &path : apPaths) {
            if (!path.isEmpty() && !unique.contains(path))
                unique.append(path);
            if (unique.size() >= 96)
                break;
        }
        state->pending = unique.size();
        if (unique.isEmpty()) {
            applyNetworks({}, true);
            return;
        }
        for (const QString &path : unique) {
            auto apMsg = QDBusMessage::createMethodCall(kNm, path, kProps, QStringLiteral("GetAll"));
            apMsg << kAccessPointIface;
            auto *apCall = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(apMsg), this);
            connect(apCall, &QDBusPendingCallWatcher::finished, this, [this, apCall, state, path] {
                apCall->deleteLater();
                if (state->generation != m_generation)
                    return;
                const QDBusPendingReply<QVariantMap> apReply = *apCall;
                if (!apReply.isError()) {
                    const QVariantMap props = apReply.value();
                    WifiNetwork network;
                    network.path = path;
                    network.devicePath = state->devicePath;
                    network.ssid = bytesFromVariant(props.value(QStringLiteral("Ssid")));
                    network.strength = qBound(0, props.value(QStringLiteral("Strength")).toInt(), 100);
                    network.flags = props.value(QStringLiteral("Flags")).toUInt();
                    network.wpaFlags = props.value(QStringLiteral("WpaFlags")).toUInt();
                    network.rsnFlags = props.value(QStringLiteral("RsnFlags")).toUInt();
                    network.active = path == state->activePath;
                    if (!network.ssid.isEmpty() && network.ssid.size() <= 32)
                        state->raw.append(network);
                }
                if (--state->pending == 0 && state->generation == m_generation)
                    applyNetworks(state->raw, true);
            });
        }
    });
}

void WifiNetworks::refreshProfiles()
{
    const int request = ++m_profileRequest;
    m_profilesDirty = false;
    auto msg = QDBusMessage::createMethodCall(kNm, kSettingsPath, kSettingsIface, QStringLiteral("ListConnections"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, request] {
        call->deleteLater();
        if (request != m_profileRequest)
            return;
        const QDBusPendingReply<QList<QDBusObjectPath>> reply = *call;
        if (reply.isError()) {
            m_profilesDirty = true;
            return;
        }
        const QList<QDBusObjectPath> paths = reply.value();
        struct State
        {
            int request = 0;
            int pending = 0;
            QHash<QString, CachedProfile> profiles;
        };
        auto state = QSharedPointer<State>::create();
        state->request = request;
        state->pending = paths.size();
        if (paths.isEmpty()) {
            m_profiles.clear();
            rebuildNetworks();
            return;
        }
        for (const QDBusObjectPath &path : paths) {
            auto settingsMsg = QDBusMessage::createMethodCall(kNm, path.path(), kConnectionIface, QStringLiteral("GetSettings"));
            auto *settingsCall = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(settingsMsg), this);
            connect(settingsCall, &QDBusPendingCallWatcher::finished, this, [this, settingsCall, state, path] {
                settingsCall->deleteLater();
                if (state->request != m_profileRequest)
                    return;
                const QDBusPendingReply<NmSettings> settingsReply = *settingsCall;
                if (!settingsReply.isError()) {
                    const NmSettings settings = settingsReply.value();
                    QByteArray ssid;
                    qlonglong timestamp = 0;
                    if (parseProfile(settings, &ssid, &timestamp))
                        state->profiles.insert(path.path(), CachedProfile{ssid, timestamp});
                }
                if (--state->pending == 0 && state->request == m_profileRequest) {
                    m_profiles = state->profiles;
                    rebuildNetworks();
                }
            });
        }
    });
}

void WifiNetworks::rebuildNetworks()
{
    struct Saved
    {
        QString path;
        qlonglong timestamp = -1;
    };
    QHash<QByteArray, Saved> saved;
    for (auto it = m_profiles.cbegin(); it != m_profiles.cend(); ++it) {
        const CachedProfile &profile = it.value();
        auto current = saved.constFind(profile.ssid);
        if (current == saved.cend() || profile.timestamp > current->timestamp) {
            Saved entry;
            entry.path = it.key();
            entry.timestamp = profile.timestamp;
            saved.insert(profile.ssid, entry);
        }
    }
    QList<WifiNetwork> matched = m_rawNetworks;
    for (WifiNetwork &network : matched) {
        const auto it = saved.constFind(network.ssid);
        if (it != saved.cend()) {
            network.savedPath = it->path;
            network.timestamp = it->timestamp;
        }
    }
    QHash<QString, WifiNetwork> selected;
    const QVariantList list = summarized(matched, &selected);
    m_selected = selected;
    QString active;
    for (const WifiNetwork &network : matched) {
        if (network.active) {
            active = QString::fromUtf8(network.ssid);
            break;
        }
    }
    m_activeSsid = active;
    if (list != m_networks) {
        m_networks = list;
        Q_EMIT networksChanged();
    }
}

void WifiNetworks::applyNetworks(const QList<WifiNetwork> &raw, bool available)
{
    m_rawNetworks = raw;
    setAvailable(available);
    rebuildNetworks();
}

void WifiNetworks::applyNoDevice(bool networkManagerUp)
{
    Q_UNUSED(networkManagerUp);
    m_devicePath.clear();
    m_rawNetworks.clear();
    setAvailable(false);
    setScanning(false);
    if (m_scanTimer)
        m_scanTimer->stop();
    rebuildNetworks();
}

void WifiNetworks::setEnabledState(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    if (!enabled) {
        m_rawNetworks.clear();
        setScanning(false);
        if (m_scanTimer)
            m_scanTimer->stop();
        rebuildNetworks();
    }
    Q_EMIT enabledChanged();
}

void WifiNetworks::setAvailable(bool available)
{
    if (m_available == available)
        return;
    m_available = available;
    Q_EMIT availableChanged();
}

void WifiNetworks::setBusy(const QString &ssid)
{
    if (m_busySsid == ssid)
        return;
    m_busySsid = ssid;
    Q_EMIT busyChanged();
}

void WifiNetworks::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    Q_EMIT errorChanged();
}

void WifiNetworks::setScanning(bool scanning)
{
    if (m_scanning == scanning)
        return;
    m_scanning = scanning;
    Q_EMIT scanningChanged();
}

void WifiNetworks::scheduleRefresh(int delay)
{
    if (!m_active || !m_refreshTimer)
        return;
    m_refreshTimer->start(qMax(0, delay));
}

void WifiNetworks::startScan()
{
    if (!m_enabled)
        return;
    m_scanWanted = true;
    if (m_devicePath.isEmpty()) {
        if (m_active)
            scheduleRefresh(0);
        return;
    }
    requestScanIfReady();
}

void WifiNetworks::requestScanIfReady()
{
    if (!m_scanWanted || m_scanCallPending || !m_enabled || m_devicePath.isEmpty())
        return;
    m_scanWanted = false;
    m_scanCallPending = true;
    m_scanBaseline = m_lastScan;

    auto msg = QDBusMessage::createMethodCall(kNm, m_devicePath, kWirelessIface, QStringLiteral("RequestScan"));
    msg << QVariantMap();
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        m_scanCallPending = false;
        const QDBusPendingReply<> reply = *call;
        if (reply.isError()) {
            const QDBusError error = reply.error();
            if (error.name().contains(QLatin1String("Wifi.Disabled"))
                || error.name().contains(QLatin1String("NetworkManager.Disabled"))) {
                setEnabledState(false);
            } else if (!error.name().contains(QLatin1String("NotAllowed"))) {
                setError(describeError(error));
            }
            setScanning(false);
            scheduleRefresh(200);
            return;
        }
        if (m_active) {
            setScanning(true);
            if (m_scanTimer)
                m_scanTimer->start(10000);
            scheduleRefresh(1200);
        }
    });
}

void WifiNetworks::connectNetwork(const QString &ssid, const QString &path, const QString &password)
{
    if (busy())
        return;
    if (!m_selected.contains(ssid)) {
        setError(QStringLiteral("That network isn't available"));
        return;
    }
    WifiNetwork ap = m_selected.value(ssid);
    if (!path.isEmpty())
        ap.path = path;
    if (ap.active)
        return;
    if (!m_enabled) {
        setError(QStringLiteral("Wi-Fi is turned off"));
        return;
    }
    if (!m_available) {
        setError(QStringLiteral("Wi-Fi isn't available"));
        return;
    }
    if (isEnterprise(ap.flags, ap.wpaFlags, ap.rsnFlags) && ap.savedPath.isEmpty()) {
        setError(QStringLiteral("Enterprise networks need a saved profile"));
        return;
    }
    const bool needs = needsPassword(ap.flags, ap.wpaFlags, ap.rsnFlags);
    if (ap.savedPath.isEmpty()) {
        if (needs) {
            if (password.isEmpty()) {
                setError(QStringLiteral("Enter the password for ") + ssid);
                return;
            }
            if (!validPassword(ap.flags, ap.wpaFlags, ap.rsnFlags, password)) {
                setError(QStringLiteral("The password doesn't look right"));
                return;
            }
        }
    } else if (needs && !password.isEmpty() && !validPassword(ap.flags, ap.wpaFlags, ap.rsnFlags, password)) {
        setError(QStringLiteral("The password doesn't look right"));
        return;
    }

    const quint64 op = ++m_connectOp;
    m_connectTimer->stop();
    m_pendingActivePath.clear();
    m_pendingSsid.clear();
    setError(QString());
    setBusy(ssid);

    if (!ap.savedPath.isEmpty()) {
        if (needs && !password.isEmpty())
            updateSavedAndActivate(op, ap, ssid, password);
        else
            activateConnection(op, ap.savedPath, ap.devicePath, ap.path, ssid);
        return;
    }
    addAndActivate(op, ap, ssid, password);
}

void WifiNetworks::updateSavedAndActivate(quint64 op, const WifiNetwork &ap, const QString &ssid, const QString &password)
{
    auto msg = QDBusMessage::createMethodCall(kNm, ap.savedPath, kConnectionIface, QStringLiteral("GetSettings"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, op, ap, ssid, password] {
        call->deleteLater();
        if (op != m_connectOp)
            return;
        const QDBusPendingReply<NmSettings> reply = *call;
        if (reply.isError()) {
            failConnect(op, describeError(reply.error()));
            return;
        }
        const NmSettings updated = updateSettings(reply.value(), ap.flags, ap.wpaFlags, ap.rsnFlags, password);
        auto updateMsg = QDBusMessage::createMethodCall(kNm, ap.savedPath, kConnectionIface, QStringLiteral("Update2"));
        updateMsg << QVariant::fromValue(updated) << uint(0) << QVariantMap();
        auto *updateCall = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(updateMsg), this);
        connect(updateCall, &QDBusPendingCallWatcher::finished, this, [this, updateCall, op, ap, ssid] {
            updateCall->deleteLater();
            if (op != m_connectOp)
                return;
            const QDBusPendingReply<> updateReply = *updateCall;
            if (updateReply.isError()) {
                failConnect(op, describeError(updateReply.error()));
                return;
            }
            activateConnection(op, ap.savedPath, ap.devicePath, ap.path, ssid);
        });
    });
}

void WifiNetworks::addAndActivate(quint64 op, const WifiNetwork &ap, const QString &ssid, const QString &password)
{
    const NmSettings settings = buildSettings(ap.ssid, ap.flags, ap.wpaFlags, ap.rsnFlags, password);
    QVariantMap options;
    options.insert(QStringLiteral("persist"), QStringLiteral("disk"));
    auto msg = QDBusMessage::createMethodCall(kNm, kNmPath, kNm, QStringLiteral("AddAndActivateConnection2"));
    msg << QVariant::fromValue(settings) << QDBusObjectPath(ap.devicePath) << QDBusObjectPath(ap.path) << options;
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, op, ssid] {
        call->deleteLater();
        if (op != m_connectOp)
            return;
        const QDBusPendingReply<QDBusObjectPath, QDBusObjectPath, QVariantMap> reply = *call;
        if (reply.isError()) {
            failConnect(op, describeError(reply.error()));
            return;
        }
        const QString activePath = reply.argumentAt<0>().path();
        if (activePath.isEmpty()) {
            failConnect(op, QStringLiteral("Could not connect to ") + ssid);
            return;
        }
        watchActiveConnection(op, activePath, ssid);
    });
}

void WifiNetworks::activateConnection(quint64 op, const QString &connectionPath, const QString &devicePath, const QString &apPath, const QString &ssid)
{
    auto msg = QDBusMessage::createMethodCall(kNm, kNmPath, kNm, QStringLiteral("ActivateConnection"));
    msg << QDBusObjectPath(connectionPath) << QDBusObjectPath(devicePath) << QDBusObjectPath(apPath);
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, op, ssid] {
        call->deleteLater();
        if (op != m_connectOp)
            return;
        const QDBusPendingReply<QDBusObjectPath> reply = *call;
        if (reply.isError()) {
            failConnect(op, describeError(reply.error()));
            return;
        }
        const QString activePath = reply.value().path();
        if (activePath.isEmpty()) {
            failConnect(op, QStringLiteral("Could not connect to ") + ssid);
            return;
        }
        watchActiveConnection(op, activePath, ssid);
    });
}

void WifiNetworks::watchActiveConnection(quint64 op, const QString &activePath, const QString &ssid)
{
    m_pendingActivePath = activePath;
    m_pendingSsid = ssid;
    m_connectTimer->start(30000);

    auto msg = QDBusMessage::createMethodCall(kNm, activePath, kProps, QStringLiteral("Get"));
    msg << kActiveIface << QStringLiteral("State");
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, op, ssid] {
        call->deleteLater();
        if (op != m_connectOp)
            return;
        const QDBusPendingReply<QDBusVariant> reply = *call;
        if (reply.isError()) {
            failConnect(op, QStringLiteral("Could not connect to ") + ssid);
            return;
        }
        const uint state = reply.value().variant().toUInt();
        if (state == 2) {
            succeedConnect(op);
        } else if (state >= 3) {
            failConnect(op, QStringLiteral("Could not connect to ") + ssid);
        }
    });
}

void WifiNetworks::handleActiveState(quint64 op, uint state, const QString &ssid, uint reason)
{
    if (op != m_connectOp)
        return;
    if (state == 2) {
        succeedConnect(op);
        return;
    }
    if (state == 3 || state == 4)
        failConnect(op, activeFailureReason(reason, ssid));
}

void WifiNetworks::succeedConnect(quint64 op)
{
    if (op != m_connectOp)
        return;
    m_connectTimer->stop();
    m_pendingActivePath.clear();
    m_pendingSsid.clear();
    ++m_connectOp;
    setBusy(QString());
    setError(QString());
    if (m_active)
        scheduleRefresh(120);
    maybeUnsubscribe();
}

void WifiNetworks::failConnect(quint64 op, const QString &message)
{
    if (op != m_connectOp)
        return;
    m_connectTimer->stop();
    m_pendingActivePath.clear();
    m_pendingSsid.clear();
    ++m_connectOp;
    setBusy(QString());
    setError(message);
    if (m_active)
        scheduleRefresh(150);
    maybeUnsubscribe();
}

void WifiNetworks::disconnectNetwork()
{
    if (busy() || m_devicePath.isEmpty() || m_activeSsid.isEmpty())
        return;
    const QString ssid = m_activeSsid;
    const quint64 op = ++m_connectOp;
    m_connectTimer->stop();
    m_pendingActivePath.clear();
    m_pendingSsid.clear();
    setError(QString());
    setBusy(ssid);

    auto msg = QDBusMessage::createMethodCall(kNm, m_devicePath, kDeviceIface, QStringLiteral("Disconnect"));
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, op] {
        call->deleteLater();
        if (op != m_connectOp)
            return;
        const QDBusPendingReply<> reply = *call;
        if (reply.isError()) {
            failConnect(op, describeError(reply.error()));
            return;
        }
        ++m_connectOp;
        setBusy(QString());
        setError(QString());
        if (m_active)
            scheduleRefresh(200);
        maybeUnsubscribe();
    });
}

void WifiNetworks::onRootPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated)
{
    if (interface != QLatin1String("org.freedesktop.NetworkManager"))
        return;
    if (changed.contains(QStringLiteral("WirelessEnabled"))) {
        const bool enabled = changed.value(QStringLiteral("WirelessEnabled")).toBool();
        setEnabledState(enabled);
        if (enabled && m_active) {
            m_scanWanted = true;
            scheduleRefresh(150);
        }
    } else if (invalidated.contains(QStringLiteral("WirelessEnabled")) && m_active) {
        scheduleRefresh(150);
    }
    if ((changed.contains(QStringLiteral("Devices")) || invalidated.contains(QStringLiteral("Devices"))) && m_active)
        scheduleRefresh(150);
}

void WifiNetworks::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated, const QDBusMessage &message)
{
    const QString path = message.path();
    if (!m_pendingActivePath.isEmpty() && path == m_pendingActivePath
        && interface == QLatin1String("org.freedesktop.NetworkManager.Connection.Active")
        && changed.contains(QStringLiteral("State"))) {
        handleActiveState(m_connectOp, changed.value(QStringLiteral("State")).toUInt(), m_pendingSsid,
                          changed.value(QStringLiteral("StateReason")).toUInt());
    }
    if (!m_active)
        return;
    if (path == kNmPath)
        return;
    if (path == m_devicePath && interface == QLatin1String("org.freedesktop.NetworkManager.Device.Wireless")) {
        const bool relevant = changed.contains(QStringLiteral("AccessPoints"))
            || changed.contains(QStringLiteral("ActiveAccessPoint"))
            || changed.contains(QStringLiteral("LastScan"));
        const bool invalid = invalidated.contains(QStringLiteral("AccessPoints"))
            || invalidated.contains(QStringLiteral("ActiveAccessPoint"))
            || invalidated.contains(QStringLiteral("LastScan"));
        if (changed.contains(QStringLiteral("LastScan")) && m_scanning) {
            setScanning(false);
            if (m_scanTimer)
                m_scanTimer->stop();
        }
        if (relevant || invalid)
            scheduleRefresh(150);
        return;
    }
    if (interface == QLatin1String("org.freedesktop.NetworkManager.AccessPoint")) {
        const bool relevant = changed.contains(QStringLiteral("Strength"))
            || changed.contains(QStringLiteral("Flags"))
            || changed.contains(QStringLiteral("WpaFlags"))
            || changed.contains(QStringLiteral("RsnFlags"))
            || changed.contains(QStringLiteral("Ssid"));
        if (relevant)
            scheduleRefresh(250);
        return;
    }
    if (path == m_devicePath && interface == QLatin1String("org.freedesktop.NetworkManager.Device")) {
        if (changed.contains(QStringLiteral("State")) || changed.contains(QStringLiteral("ActiveConnection")))
            scheduleRefresh(200);
    }
}

void WifiNetworks::onConnectionsChanged()
{
    m_profilesDirty = true;
    if (m_active)
        refreshProfiles();
}

void WifiNetworks::onConnectionUpdated()
{
    m_profilesDirty = true;
    if (m_active)
        refreshProfiles();
}
