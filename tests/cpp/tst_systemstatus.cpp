#include "systemstatus.h"
#include "wallclock.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestSystemStatus : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testParseWpctl()
    {
        QCOMPARE(SystemStatus::parseWpctlVolume(QStringLiteral("Volume: 0.45\n")), std::make_optional(std::pair{45, false}));
        QCOMPARE(SystemStatus::parseWpctlVolume(QStringLiteral("Volume: 0.30 [MUTED]\n")), std::make_optional(std::pair{30, true}));
        QCOMPARE(SystemStatus::parseWpctlVolume(QStringLiteral("garbage")), std::nullopt);
    }

    void testChargerChangeIgnoresRoutineReadings()
    {
        // What a battery sends every few seconds, from a real laptop.
        QVERIFY(!SystemStatus::isChargerChange({{QStringLiteral("UpdateTime"), 1}, {QStringLiteral("EnergyRate"), 1.0}, {QStringLiteral("TimeToEmpty"), 1}, {QStringLiteral("Voltage"), 1.0}}));
        QVERIFY(SystemStatus::isChargerChange({{QStringLiteral("Online"), true}}));
        QVERIFY(SystemStatus::isChargerChange({{QStringLiteral("State"), 1}, {QStringLiteral("UpdateTime"), 1}}));
        QVERIFY(SystemStatus::isChargerChange({{QStringLiteral("OnBattery"), false}}));
    }

    void testParseMemoryUsed()
    {
        QCOMPARE(SystemStatus::parseMemoryUsed(QStringLiteral("MemTotal:       16000000 kB\nMemFree:  100 kB\nMemAvailable:    4000000 kB\n")), 75);
        QCOMPARE(SystemStatus::parseMemoryUsed(QString()), 0);
    }

    void testParseActiveVpns()
    {
        const auto out = QStringLiteral("Home Wi-Fi:802-11-wireless\ntailscale0:tun\nWork\\: Office:vpn\nlo:loopback\nwg0:wireguard\n");
        QCOMPARE(SystemStatus::parseActiveVpns(out), (QStringList{QStringLiteral("Work: Office"), QStringLiteral("tailscale0"), QStringLiteral("wg0")}));
        QVERIFY(SystemStatus::parseActiveVpns(QString()).isEmpty());
    }

    void testParseNmcli()
    {
        QCOMPARE(SystemStatus::parseNmcliRadio(QStringLiteral("enabled\n")), true);
        QCOMPARE(SystemStatus::parseNmcliRadio(QStringLiteral("disabled\n")), false);
    }

    void testParseBluetooth()
    {
        const auto on = QStringLiteral("Controller 00:11:22:33:44:55 (public)\n\tName: laptop\n\tPowered: yes\n\tDiscoverable: no\n");
        const auto off = QStringLiteral("Controller 00:11:22:33:44:55 (public)\n\tPowered: no\n");
        QCOMPARE(SystemStatus::parseBluetoothPowered(on), true);
        QCOMPARE(SystemStatus::parseBluetoothPowered(off), false);
        QCOMPARE(SystemStatus::parseBluetoothPowered(QString()), false);
    }

    void testBluetoothPowerLiftsRfkillBlock()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("bin")));
        const QString bin = dir.filePath(QStringLiteral("bin"));
        const QString logPath = dir.filePath(QStringLiteral("calls.log"));
        const QString poweredPath = dir.filePath(QStringLiteral("powered"));

        auto writeTool = [&bin](const QString &name, const QByteArray &body) {
            QFile file(bin + QLatin1Char('/') + name);
            return file.open(QIODevice::WriteOnly) && file.write(body) == body.size()
                && file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        };
        QVERIFY(writeTool(QStringLiteral("rfkill"),
                          "#!/bin/sh\nprintf 'rfkill %s\\n' \"$*\" >> \"$DYNAMIC_ISLAND_TEST_LOG\"\n"));
        QVERIFY(writeTool(QStringLiteral("bluetoothctl"),
                          "#!/bin/sh\n"
                          "printf 'bluetoothctl %s\\n' \"$*\" >> \"$DYNAMIC_ISLAND_TEST_LOG\"\n"
                          "if [ \"$1\" = show ]; then\n"
                          "  if [ -f \"$DYNAMIC_ISLAND_TEST_POWERED\" ]; then printf '\\tPowered: yes\\n'; else printf '\\tPowered: no\\n'; fi\n"
                          "elif [ \"$1\" = power ] && [ \"$2\" = on ]; then\n"
                          "  : > \"$DYNAMIC_ISLAND_TEST_POWERED\"\n"
                          "elif [ \"$1\" = power ] && [ \"$2\" = off ]; then\n"
                          "  rm -f \"$DYNAMIC_ISLAND_TEST_POWERED\"\n"
                          "fi\n"));
        QVERIFY(writeTool(QStringLiteral("wpctl"), "#!/bin/sh\nprintf 'Volume: 0.30\\n'\n"));
        QVERIFY(writeTool(QStringLiteral("nmcli"),
                          "#!/bin/sh\ncase \"$*\" in *radio*wifi*) printf 'disabled\\n';; esac\n"));

        struct EnvGuard {
            QByteArray path = qgetenv("PATH");
            QByteArray log = qgetenv("DYNAMIC_ISLAND_TEST_LOG");
            QByteArray powered = qgetenv("DYNAMIC_ISLAND_TEST_POWERED");
            bool hadLog = qEnvironmentVariableIsSet("DYNAMIC_ISLAND_TEST_LOG");
            bool hadPowered = qEnvironmentVariableIsSet("DYNAMIC_ISLAND_TEST_POWERED");
            ~EnvGuard()
            {
                qputenv("PATH", path);
                if (hadLog)
                    qputenv("DYNAMIC_ISLAND_TEST_LOG", log);
                else
                    qunsetenv("DYNAMIC_ISLAND_TEST_LOG");
                if (hadPowered)
                    qputenv("DYNAMIC_ISLAND_TEST_POWERED", powered);
                else
                    qunsetenv("DYNAMIC_ISLAND_TEST_POWERED");
            }
        } guard;
        qputenv("PATH", bin.toLocal8Bit() + ':' + guard.path);
        qputenv("DYNAMIC_ISLAND_TEST_LOG", logPath.toLocal8Bit());
        qputenv("DYNAMIC_ISLAND_TEST_POWERED", poweredPath.toLocal8Bit());

        auto calls = [&logPath]() {
            QFile file(logPath);
            if (!file.open(QIODevice::ReadOnly))
                return QStringList();
            return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        };
        auto powerCalls = [&calls]() {
            QStringList out;
            for (const QString &line : calls()) {
                if (line.startsWith(QLatin1String("rfkill "))
                    || line.startsWith(QLatin1String("bluetoothctl power ")))
                    out.append(line);
            }
            return out;
        };

        {
            SystemStatus status;
            QTRY_VERIFY_WITH_TIMEOUT(calls().contains(QStringLiteral("bluetoothctl show")), 5000);
            QFile::remove(logPath);

            status.setBluetooth(true);
            QTRY_COMPARE_WITH_TIMEOUT(powerCalls(), (QStringList{QStringLiteral("rfkill unblock bluetooth"),
                                                                 QStringLiteral("bluetoothctl power on")}), 5000);
            QVERIFY(QFile::exists(poweredPath));
            QTRY_VERIFY_WITH_TIMEOUT(calls().contains(QStringLiteral("bluetoothctl show")), 5000);

            QFile::remove(logPath);
            status.setBluetooth(false);
            QTRY_COMPARE_WITH_TIMEOUT(powerCalls(), QStringList{QStringLiteral("bluetoothctl power off")}, 5000);
            QVERIFY(!QFile::exists(poweredPath));
            QTRY_VERIFY_WITH_TIMEOUT(calls().contains(QStringLiteral("bluetoothctl show")), 5000);
        }
    }

    void testParseBattery()
    {
        QCOMPARE(SystemStatus::parseBattery(QStringLiteral("80\n"), QStringLiteral("Charging\n")), (std::pair{80, true}));
        QCOMPARE(SystemStatus::parseBattery(QStringLiteral("100\n"), QStringLiteral("Full\n")), (std::pair{100, true}));
        QCOMPARE(SystemStatus::parseBattery(QStringLiteral("37\n"), QStringLiteral("Discharging\n")), (std::pair{37, false}));
        QCOMPARE(SystemStatus::parseBattery(QStringLiteral("80\n"), QStringLiteral("Not charging\n")), (std::pair{80, true}));
    }

    void testMinutesLeft()
    {
        // 30 Wh left at 15 W: two hours.
        QCOMPARE(SystemStatus::minutesLeft(QStringLiteral("Discharging"), 30000000, 57000000, 15000000), 120);
        // 27 Wh to go at 54 W: half an hour.
        QCOMPARE(SystemStatus::minutesLeft(QStringLiteral("Charging\n"), 30000000, 57000000, 54000000), 30);
        // Some batteries report the current as negative while discharging.
        QCOMPARE(SystemStatus::minutesLeft(QStringLiteral("Discharging"), 4000000, 5000000, -2000000), 120);
        QCOMPARE(SystemStatus::minutesLeft(QStringLiteral("Full"), 57180000, 57180000, 0), -1);
        QCOMPARE(SystemStatus::minutesLeft(QStringLiteral("Not charging"), 50000000, 57000000, 1000000), -1);
        QCOMPARE(SystemStatus::minutesLeft(QStringLiteral("Discharging"), 30000000, 57000000, 0), -1);
        // A trickle that would take days isn't an estimate.
        QCOMPARE(SystemStatus::minutesLeft(QStringLiteral("Discharging"), 50000000, 57000000, 100000), -1);
    }

    void testPluggedIn()
    {
        using S = QList<std::pair<QString, bool>>;
        // Charger pulled while the battery still says "Charging": unplugged.
        QVERIFY(!SystemStatus::pluggedIn(S{{QStringLiteral("Mains"), false}, {QStringLiteral("Battery"), false}}, QStringLiteral("Charging")));
        // Plugged in while the battery still says "Discharging": plugged.
        QVERIFY(SystemStatus::pluggedIn(S{{QStringLiteral("Mains"), true}, {QStringLiteral("Battery"), false}}, QStringLiteral("Discharging")));
        // A USB-C charger counts.
        QVERIFY(SystemStatus::pluggedIn(S{{QStringLiteral("Mains"), false}, {QStringLiteral("USB"), true}}, QStringLiteral("Discharging")));
        // No charger listed at all: the battery's status decides.
        QVERIFY(SystemStatus::pluggedIn(S{{QStringLiteral("Battery"), false}}, QStringLiteral("Full")));
        QVERIFY(!SystemStatus::pluggedIn(S{}, QStringLiteral("Discharging\n")));
    }

    void testSilenced()
    {
        // Plasma holds notifications while a full-screen app is active; the island can look past
        // those holds, never past do not disturb the user switched on.
        QVERIFY(SystemStatus::silenced(false, false, true, false));
        QVERIFY(!SystemStatus::silenced(false, false, true, true));
        QVERIFY(SystemStatus::silenced(false, true, false, true));
        QVERIFY(SystemStatus::silenced(true, false, false, true));
        QVERIFY(!SystemStatus::silenced(false, false, false, false));
    }

    void testDndUntil()
    {
        const QDateTime now(QDate(2026, 10, 23), QTime(15, 0));
        QCOMPARE(SystemStatus::dndUntilActive(QStringLiteral("2026-10-23T16:00:00"), now), true);
        QCOMPARE(SystemStatus::dndUntilActive(QStringLiteral("2026-10-23T14:00:00"), now), false);
        QCOMPARE(SystemStatus::dndUntilActive(QString(), now), false);
    }

    void testWallClockResyncAndActivation()
    {
        WallClock clock;
        QCOMPARE(clock.intervalMs(), 15000);
        QVERIFY(!clock.isActive());
        QSignalSpy ticks(&clock, &WallClock::tick);
        QSignalSpy active(&clock, &WallClock::activeChanged);

        clock.resync();
        QCOMPARE(ticks.count(), 0);

        clock.setActive(true);
        QVERIFY(clock.isActive());
        QCOMPARE(active.count(), 1);
        QCOMPARE(ticks.count(), 1);

        clock.setActive(true);
        QCOMPARE(active.count(), 1);
        QCOMPARE(ticks.count(), 1);

        clock.resync();
        QCOMPARE(ticks.count(), 2);

        clock.setActive(false);
        QVERIFY(!clock.isActive());
        QCOMPARE(active.count(), 2);
        clock.resync();
        QCOMPARE(ticks.count(), 2);
    }

    void testWallClockTicksOnlyWhileActive()
    {
        WallClock clock;
        clock.setIntervalMs(20);
        QCOMPARE(clock.intervalMs(), 20);
        QSignalSpy ticks(&clock, &WallClock::tick);

        clock.setActive(true);
        QTRY_VERIFY_WITH_TIMEOUT(ticks.count() >= 3, 1000);

        clock.setActive(false);
        QTest::qWait(30);
        const int stopped = ticks.count();
        QTest::qWait(100);
        QCOMPARE(ticks.count(), stopped);
    }
};

QTEST_GUILESS_MAIN(TestSystemStatus)
#include "tst_systemstatus.moc"
