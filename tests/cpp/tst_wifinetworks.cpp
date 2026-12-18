#include "wifinetworks.h"

#include <QDBusError>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVirtualObject>
#include <QTest>

namespace
{
constexpr uint kPrivacy = 0x1;
constexpr uint kPairWep40 = 0x1;
constexpr uint kKeyPsk = 0x100;
constexpr uint kKey8021x = 0x200;
constexpr uint kKeySae = 0x400;
constexpr uint kKeyOwe = 0x800;
constexpr uint kKeyOweTm = 0x1000;
constexpr uint kKeyEapSuiteB = 0x2000;

QDBusError dbusError(const QString &name, const QString &message = QString())
{
    return QDBusError(QDBusMessage::createError(name, message));
}

WifiNetwork ap(const char *ssid, const QString &path, int strength, uint flags = 0, uint wpa = 0, uint rsn = 0)
{
    WifiNetwork n;
    n.ssid = QByteArray(ssid);
    n.path = path;
    n.devicePath = QStringLiteral("/org/freedesktop/NetworkManager/Devices/3");
    n.strength = strength;
    n.flags = flags;
    n.wpaFlags = wpa;
    n.rsnFlags = rsn;
    return n;
}
} // namespace

class SettingsProbe : public QDBusVirtualObject
{
public:
    QString signature;
    NmSettings received;
    int count = 0;

    QString introspect(const QString &) const override { return QString(); }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        signature = message.signature();
        ++count;
        if (!message.arguments().isEmpty())
            received = qdbus_cast<NmSettings>(message.arguments().constFirst());
        connection.send(message.createReply());
        return true;
    }
};

class TestWifiNetworks : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void securityLabels()
    {
        QCOMPARE(WifiNetworks::securityLabel(0, 0, 0), QStringLiteral("Open"));
        QVERIFY(!WifiNetworks::isSecured(0, 0, 0));
        QVERIFY(!WifiNetworks::needsPassword(0, 0, 0));
        QVERIFY(!WifiNetworks::isEnterprise(0, 0, 0));

        QCOMPARE(WifiNetworks::securityLabel(kPrivacy, 0, 0), QStringLiteral("WEP"));
        QCOMPARE(WifiNetworks::securityLabel(0, kPairWep40, 0), QStringLiteral("WEP"));
        QVERIFY(WifiNetworks::isSecured(kPrivacy, 0, 0));
        QVERIFY(WifiNetworks::needsPassword(kPrivacy, 0, 0));
        QVERIFY(WifiNetworks::needsPassword(0, kPairWep40, 0));

        QCOMPARE(WifiNetworks::securityLabel(0, kKeyPsk, 0), QStringLiteral("WPA"));
        QCOMPARE(WifiNetworks::securityLabel(0, 0, kKeyPsk), QStringLiteral("WPA2"));
        QCOMPARE(WifiNetworks::securityLabel(0, kKeyPsk, kKeyPsk), QStringLiteral("WPA/WPA2"));
        QVERIFY(WifiNetworks::isSecured(0, kKeyPsk, 0));
        QVERIFY(WifiNetworks::needsPassword(0, 0, kKeyPsk));

        QCOMPARE(WifiNetworks::securityLabel(0, 0, kKeySae), QStringLiteral("WPA3"));
        QCOMPARE(WifiNetworks::securityLabel(0, 0, kKeySae | kKeyPsk), QStringLiteral("WPA2/WPA3"));
        QVERIFY(WifiNetworks::needsPassword(0, 0, kKeySae));
        QVERIFY(!WifiNetworks::isEnterprise(0, 0, kKeySae));

        QCOMPARE(WifiNetworks::securityLabel(0, 0, kKey8021x), QStringLiteral("WPA2 Enterprise"));
        QVERIFY(WifiNetworks::isEnterprise(0, 0, kKey8021x));
        QVERIFY(!WifiNetworks::needsPassword(0, 0, kKey8021x));
        QCOMPARE(WifiNetworks::securityLabel(0, 0, kKey8021x | kKeyEapSuiteB), QStringLiteral("WPA3 Enterprise"));
        QVERIFY(WifiNetworks::isEnterprise(0, 0, kKey8021x | kKeyEapSuiteB));

        QCOMPARE(WifiNetworks::securityLabel(0, 0, kKeyOwe), QStringLiteral("Enhanced Open"));
        QCOMPARE(WifiNetworks::securityLabel(0, 0, kKeyOwe | kKeyOweTm), QStringLiteral("Enhanced Open"));
        QVERIFY(WifiNetworks::isSecured(0, 0, kKeyOwe));
        QVERIFY(!WifiNetworks::needsPassword(0, 0, kKeyOwe));
        QVERIFY(!WifiNetworks::isEnterprise(0, 0, kKeyOwe));
    }

    void passwordValidation()
    {
        // Open and enterprise networks never need a local secret.
        QVERIFY(WifiNetworks::validPassword(0, 0, 0, QString()));
        QVERIFY(WifiNetworks::validPassword(0, 0, 0, QStringLiteral("anything")));
        QVERIFY(WifiNetworks::validPassword(0, 0, kKey8021x, QString()));
        QVERIFY(WifiNetworks::validPassword(0, 0, kKeyOwe, QString()));

        // WPA/WPA3 passphrases are 8..63 characters, or 64 hex digits.
        QVERIFY(!WifiNetworks::validPassword(0, 0, kKeyPsk, QString()));
        QVERIFY(!WifiNetworks::validPassword(0, 0, kKeyPsk, QStringLiteral("1234567")));
        QVERIFY(WifiNetworks::validPassword(0, 0, kKeyPsk, QStringLiteral("12345678")));
        QVERIFY(WifiNetworks::validPassword(0, 0, kKeySae, QStringLiteral("a").repeated(63)));
        QVERIFY(!WifiNetworks::validPassword(0, 0, kKeyPsk, QStringLiteral("z").repeated(64)));
        QVERIFY(WifiNetworks::validPassword(0, 0, kKeyPsk, QStringLiteral("0123456789abcdef").repeated(4)));
        QVERIFY(!WifiNetworks::validPassword(0, 0, kKeyPsk, QStringLiteral("g").repeated(64)));
        QVERIFY(!WifiNetworks::validPassword(0, 0, kKeyPsk, QStringLiteral("a").repeated(65)));

        // WEP accepts 5/13 character keys, 10/26 hex keys, and 8..63 character passphrases.
        QVERIFY(!WifiNetworks::validPassword(kPrivacy, 0, 0, QString()));
        QVERIFY(!WifiNetworks::validPassword(kPrivacy, 0, 0, QStringLiteral("1234567")));
        QVERIFY(WifiNetworks::validPassword(kPrivacy, 0, 0, QStringLiteral("abcde")));
        QVERIFY(WifiNetworks::validPassword(kPrivacy, 0, 0, QStringLiteral("0123456789")));
        QVERIFY(WifiNetworks::validPassword(kPrivacy, 0, 0, QStringLiteral("a").repeated(13)));
        QVERIFY(WifiNetworks::validPassword(kPrivacy, 0, 0, QStringLiteral("pass phrase")));
        QVERIFY(WifiNetworks::validPassword(kPrivacy, 0, 0, QStringLiteral("0123456789abcdef0123456789")));
        QVERIFY(!WifiNetworks::validPassword(kPrivacy, 0, 0, QStringLiteral("a").repeated(64)));
    }

    void buildSettings()
    {
        const NmSettings open = WifiNetworks::buildSettings("Cafe", 0, 0, 0, QString());
        QCOMPARE(open.value(QStringLiteral("connection")).value(QStringLiteral("id")).toString(), QStringLiteral("Cafe"));
        QCOMPARE(open.value(QStringLiteral("connection")).value(QStringLiteral("type")).toString(), QStringLiteral("802-11-wireless"));
        QVERIFY(!open.value(QStringLiteral("connection")).value(QStringLiteral("uuid")).toString().isEmpty());
        QCOMPARE(open.value(QStringLiteral("802-11-wireless")).value(QStringLiteral("ssid")).toByteArray(), QByteArray("Cafe"));
        QVERIFY(!open.contains(QStringLiteral("802-11-wireless-security")));
        QVERIFY(!open.value(QStringLiteral("802-11-wireless")).contains(QStringLiteral("security")));

        const NmSettings psk = WifiNetworks::buildSettings("Home", 0, 0, kKeyPsk, QStringLiteral("secretpass"));
        QCOMPARE(psk.value(QStringLiteral("802-11-wireless")).value(QStringLiteral("security")).toString(),
                 QStringLiteral("802-11-wireless-security"));
        const QVariantMap pskSec = psk.value(QStringLiteral("802-11-wireless-security"));
        QCOMPARE(pskSec.value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("wpa-psk"));
        QCOMPARE(pskSec.value(QStringLiteral("psk")).toString(), QStringLiteral("secretpass"));

        const NmSettings sae = WifiNetworks::buildSettings("Modern", 0, 0, kKeySae, QStringLiteral("secretpass"));
        QCOMPARE(sae.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("sae"));
        const NmSettings transition = WifiNetworks::buildSettings("Both", 0, 0, kKeySae | kKeyPsk, QStringLiteral("secretpass"));
        QCOMPARE(transition.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("wpa-psk"));

        const NmSettings owe = WifiNetworks::buildSettings("Public", 0, 0, kKeyOwe, QString());
        const QVariantMap oweSec = owe.value(QStringLiteral("802-11-wireless-security"));
        QCOMPARE(oweSec.value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("owe"));
        QVERIFY(!oweSec.contains(QStringLiteral("psk")));

        const NmSettings ent = WifiNetworks::buildSettings("Work", 0, 0, kKey8021x, QString());
        QCOMPARE(ent.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("wpa-eap"));
        QVERIFY(!ent.value(QStringLiteral("802-11-wireless-security")).contains(QStringLiteral("psk")));

        const NmSettings wep = WifiNetworks::buildSettings("Old", kPrivacy, 0, 0, QStringLiteral("abcde"));
        const QVariantMap wepSec = wep.value(QStringLiteral("802-11-wireless-security"));
        QCOMPARE(wepSec.value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("none"));
        QCOMPARE(wepSec.value(QStringLiteral("wep-key0")).toString(), QStringLiteral("abcde"));
        QCOMPARE(wepSec.value(QStringLiteral("wep-key-type")).toUInt(), uint(1));
        const NmSettings wepHex = WifiNetworks::buildSettings("Old", kPrivacy, 0, 0, QStringLiteral("0123456789"));
        QCOMPARE(wepHex.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("wep-key-type")).toUInt(), uint(1));
        const NmSettings wepPhrase = WifiNetworks::buildSettings("Old", kPrivacy, 0, 0, QStringLiteral("pass phrase"));
        QCOMPARE(wepPhrase.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("wep-key-type")).toUInt(), uint(2));
    }

    void updateSettingsKeepsOtherSections()
    {
        NmSettings existing;
        existing.insert(QStringLiteral("connection"), {{QStringLiteral("id"), QStringLiteral("Home")},
                                                         {QStringLiteral("type"), QStringLiteral("802-11-wireless")}});
        existing.insert(QStringLiteral("ipv4"), {{QStringLiteral("method"), QStringLiteral("auto")}});
        existing.insert(QStringLiteral("802-11-wireless"), {{QStringLiteral("ssid"), QByteArray("Home")}});
        existing.insert(QStringLiteral("802-11-wireless-security"), {{QStringLiteral("key-mgmt"), QStringLiteral("wpa-psk")},
                                                                      {QStringLiteral("psk"), QStringLiteral("oldpassword")}});

        // A new password updates the existing profile and nothing else.
        const NmSettings updated = WifiNetworks::updateSettings(existing, 0, 0, kKeyPsk, QStringLiteral("newpassword"));
        QCOMPARE(updated.value(QStringLiteral("connection")).value(QStringLiteral("id")).toString(), QStringLiteral("Home"));
        QCOMPARE(updated.value(QStringLiteral("ipv4")).value(QStringLiteral("method")).toString(), QStringLiteral("auto"));
        QCOMPARE(updated.value(QStringLiteral("802-11-wireless")).value(QStringLiteral("security")).toString(),
                 QStringLiteral("802-11-wireless-security"));
        QCOMPARE(updated.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("psk")).toString(),
                 QStringLiteral("newpassword"));
        QCOMPARE(updated.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("key-mgmt")).toString(),
                 QStringLiteral("wpa-psk"));

        // Without a password the saved secret is left in place.
        const NmSettings kept = WifiNetworks::updateSettings(existing, 0, 0, kKeyPsk, QString());
        QCOMPARE(kept.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("psk")).toString(),
                 QStringLiteral("oldpassword"));

        // Enterprise and OWE profiles drop any personal-key leftovers.
        const NmSettings eap = WifiNetworks::updateSettings(existing, 0, 0, kKey8021x, QString());
        const QVariantMap eapSec = eap.value(QStringLiteral("802-11-wireless-security"));
        QCOMPARE(eapSec.value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("wpa-eap"));
        QVERIFY(!eapSec.contains(QStringLiteral("psk")));
        QVERIFY(!eapSec.contains(QStringLiteral("psk-flags")));
        const NmSettings owe = WifiNetworks::updateSettings(existing, 0, 0, kKeyOwe, QString());
        QCOMPARE(owe.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("key-mgmt")).toString(), QStringLiteral("owe"));
        QVERIFY(!owe.value(QStringLiteral("802-11-wireless-security")).contains(QStringLiteral("psk")));

        // Switching a profile to an open network removes its security section.
        const NmSettings open = WifiNetworks::updateSettings(existing, 0, 0, 0, QString());
        QVERIFY(!open.contains(QStringLiteral("802-11-wireless-security")));
        QVERIFY(!open.value(QStringLiteral("802-11-wireless")).contains(QStringLiteral("security")));
    }

    void parseProfile()
    {
        NmSettings settings;
        settings.insert(QStringLiteral("connection"), {{QStringLiteral("id"), QStringLiteral("Home")},
                                                         {QStringLiteral("type"), QStringLiteral("802-11-wireless")},
                                                         {QStringLiteral("timestamp"), qlonglong(1700000000)}});
        settings.insert(QStringLiteral("802-11-wireless"), {{QStringLiteral("ssid"), QByteArray("Home")}});
        QByteArray ssid;
        qlonglong timestamp = 0;
        QVERIFY(WifiNetworks::parseProfile(settings, &ssid, &timestamp));
        QCOMPARE(ssid, QByteArray("Home"));
        QCOMPARE(timestamp, qlonglong(1700000000));

        // Non-Wi-Fi profiles, missing SSIDs and oversized SSIDs are ignored.
        NmSettings ethernet = settings;
        ethernet[QStringLiteral("connection")][QStringLiteral("type")] = QStringLiteral("802-3-ethernet");
        QVERIFY(!WifiNetworks::parseProfile(ethernet, nullptr, nullptr));
        NmSettings empty = settings;
        empty[QStringLiteral("802-11-wireless")][QStringLiteral("ssid")] = QByteArray();
        QVERIFY(!WifiNetworks::parseProfile(empty, nullptr, nullptr));
        NmSettings huge = settings;
        huge[QStringLiteral("802-11-wireless")][QStringLiteral("ssid")] = QByteArray(33, 'x');
        QVERIFY(!WifiNetworks::parseProfile(huge, nullptr, nullptr));
    }

    void summarizeOrdersDeduplicatesAndKeepsSavedProfiles()
    {
        QList<WifiNetwork> found;
        WifiNetwork cafeWeak = ap("Cafe", QStringLiteral("/ap/1"), 30, 0, 0, kKeyPsk);
        cafeWeak.savedPath = QStringLiteral("/settings/1");
        cafeWeak.timestamp = 100;
        WifiNetwork cafeStrong = ap("Cafe", QStringLiteral("/ap/2"), 75, 0, 0, kKeyPsk);
        WifiNetwork cafeActive = ap("Cafe", QStringLiteral("/ap/3"), 20, 0, 0, kKeyPsk);
        cafeActive.active = true;
        WifiNetwork home = ap("Home", QStringLiteral("/ap/4"), 55, 0, 0, kKeyPsk);
        WifiNetwork alpha = ap("Alpha", QStringLiteral("/ap/5"), 55, 0, 0, kKeyPsk);
        WifiNetwork hidden = ap("", QStringLiteral("/ap/6"), 100);
        WifiNetwork oversized = ap("123456789012345678901234567890123", QStringLiteral("/ap/7"), 99);
        WifiNetwork open = ap("Park", QStringLiteral("/ap/8"), 40);

        found << cafeWeak << cafeStrong << cafeActive << home << alpha << hidden << oversized << open;

        const QVariantList list = WifiNetworks::summarize(found);
        QCOMPARE(list.size(), 4);
        // Connected first, then strongest, then by name.
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("ssid")).toString(), QStringLiteral("Cafe"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("connected")).toBool(), true);
        // The active access point is kept, but the saved profile from the other AP is merged in.
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("path")).toString(), QStringLiteral("/ap/3"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("saved")).toBool(), true);
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("savedPath")).toString(), QStringLiteral("/settings/1"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("security")).toString(), QStringLiteral("WPA2"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("needsPassword")).toBool(), true);
        QCOMPARE(list.at(1).toMap().value(QStringLiteral("ssid")).toString(), QStringLiteral("Alpha"));
        QCOMPARE(list.at(2).toMap().value(QStringLiteral("ssid")).toString(), QStringLiteral("Home"));
        QCOMPARE(list.at(3).toMap().value(QStringLiteral("ssid")).toString(), QStringLiteral("Park"));
        QCOMPARE(list.at(3).toMap().value(QStringLiteral("secured")).toBool(), false);
        QCOMPARE(list.at(3).toMap().value(QStringLiteral("security")).toString(), QStringLiteral("Open"));
        QCOMPARE(list.at(3).toMap().value(QStringLiteral("strength")).toInt(), 40);
        QCOMPARE(list.at(3).toMap().value(QStringLiteral("devicePath")).toString(),
                 QStringLiteral("/org/freedesktop/NetworkManager/Devices/3"));
    }

    void summarizePicksStrongestApAndLatestSavedProfile()
    {
        WifiNetwork weakSaved = ap("Cafe", QStringLiteral("/ap/1"), 25, 0, 0, kKeyPsk);
        weakSaved.savedPath = QStringLiteral("/settings/old");
        weakSaved.timestamp = 100;
        WifiNetwork strong = ap("Cafe", QStringLiteral("/ap/2"), 90, 0, 0, kKeyPsk);
        strong.savedPath = QStringLiteral("/settings/new");
        strong.timestamp = 200;
        QList<WifiNetwork> found;
        found << weakSaved << strong;
        const QVariantList list = WifiNetworks::summarize(found);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("path")).toString(), QStringLiteral("/ap/2"));
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("savedPath")).toString(), QStringLiteral("/settings/new"));
        // Out-of-range signal strengths are clamped.
        WifiNetwork extreme = ap("Strong", QStringLiteral("/ap/3"), 250);
        QCOMPARE(WifiNetworks::summarize({extreme}).at(0).toMap().value(QStringLiteral("strength")).toInt(), 100);
    }

    void nmSettingsWireFormat()
    {
        qRegisterMetaType<NmSettings>();
        qDBusRegisterMetaType<NmSettings>();
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            QSKIP("No session bus");
        SettingsProbe probe;
        QVERIFY(bus.registerVirtualObject(QStringLiteral("/probe"), &probe));

        const NmSettings settings = WifiNetworks::buildSettings("Home", 0, 0, kKeyPsk, QStringLiteral("secretpass"));
        QDBusMessage add = QDBusMessage::createMethodCall(bus.baseService(), QStringLiteral("/probe"),
                                                          QStringLiteral("test.Probe"), QStringLiteral("Add"));
        add << QVariant::fromValue(settings) << QDBusObjectPath(QStringLiteral("/org/freedesktop/NetworkManager/Devices/3"))
            << QDBusObjectPath(QStringLiteral("/org/freedesktop/NetworkManager/AccessPoint/9")) << QVariantMap();
        QVERIFY(bus.send(add));
        QTRY_COMPARE(probe.count, 1);
        QCOMPARE(probe.signature, QStringLiteral("a{sa{sv}}ooa{sv}"));
        QCOMPARE(probe.received.value(QStringLiteral("connection")).value(QStringLiteral("id")).toString(),
                 QStringLiteral("Home"));
        QCOMPARE(probe.received.value(QStringLiteral("802-11-wireless")).value(QStringLiteral("ssid")).toByteArray(),
                 QByteArray("Home"));
        QCOMPARE(probe.received.value(QStringLiteral("802-11-wireless-security")).value(QStringLiteral("psk")).toString(),
                 QStringLiteral("secretpass"));

        QDBusMessage update = QDBusMessage::createMethodCall(bus.baseService(), QStringLiteral("/probe"),
                                                             QStringLiteral("test.Probe"), QStringLiteral("Update"));
        update << QVariant::fromValue(settings) << uint(0) << QVariantMap();
        QVERIFY(bus.send(update));
        QTRY_COMPARE(probe.count, 2);
        QCOMPARE(probe.signature, QStringLiteral("a{sa{sv}}ua{sv}"));
        bus.unregisterObject(QStringLiteral("/probe"));
    }

    void describeErrors()
    {
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.DBus.Error.ServiceUnknown"), QString())),
                 QStringLiteral("NetworkManager isn't available"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.NotAuthorized"), QString())),
                 QStringLiteral("Not allowed to change Wi-Fi"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.SecretAgent.NoSecrets"), QString())),
                 QStringLiteral("The network needs its password"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.Wifi.AuthFailed"), QString())),
                 QStringLiteral("Could not connect: check the password"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.Disabled"), QString())),
                 QStringLiteral("Wi-Fi is turned off"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.Wifi.NotAllowed"), QString())),
                 QStringLiteral("A scan was just started; try again"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.InvalidProperty"), QString())),
                 QStringLiteral("Those Wi-Fi settings aren't valid"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.UnknownConnection"), QString())),
                 QStringLiteral("That network isn't available"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.NetworkManager.AccessPointNotFound"), QString())),
                 QStringLiteral("The network went out of range"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.freedesktop.DBus.Error.Timeout"), QString())),
                 QStringLiteral("The connection timed out"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.example.Fail"), QStringLiteral("Bad password supplied"))),
                 QStringLiteral("Could not connect: check the password"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.example.Fail"), QStringLiteral("  Something odd  "))),
                 QStringLiteral("Something odd"));
        QCOMPARE(WifiNetworks::describeError(dbusError(QStringLiteral("org.example.Fail"), QString())),
                 QStringLiteral("NetworkManager didn't answer"));
    }
};

QTEST_GUILESS_MAIN(TestWifiNetworks)
#include "tst_wifinetworks.moc"
