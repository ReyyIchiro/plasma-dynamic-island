#pragma once

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

class QProcess;
class QTimer;

// BlueZ's GetManagedObjects reply: object path -> interface -> properties.
using BluezInterfaces = QMap<QString, QVariantMap>;
using BluezObjects = QMap<QDBusObjectPath, BluezInterfaces>;

// Reports BlueZ devices connecting and disconnecting, with their battery when they share it,
// and keeps the list of connected devices for the panel and the idle pill. While the device
// list is open, it also lists paired and discovered devices and runs discovery only then.
class BluetoothWatcher : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Connected devices: [{path, name, icon, battery (-1 when unknown)}], by name.
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    // Devices for the list: [{path, name, address, icon, connected, paired, bonded, trusted,
    // battery (-1 when unknown), rssi (0 when unknown), hasRssi}], connected first, then paired,
    // then discovered.
    Q_PROPERTY(QVariantList allDevices READ allDevices NOTIFY allDevicesChanged)
    Q_PROPERTY(bool present READ present NOTIFY adapterChanged)
    Q_PROPERTY(bool powered READ powered NOTIFY adapterChanged)
    Q_PROPERTY(bool discovering READ discovering NOTIFY discoveringChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyPath READ busyPath NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit BluetoothWatcher(QObject *parent = nullptr);
    ~BluetoothWatcher() override;

    // {name, icon, connected, battery (-1 when unknown)} from org.bluez.Device1 and Battery1 properties.
    static QVariantMap describe(const QVariantMap &device, const QVariantMap &battery, bool connected);
    // A failed connect/disconnect alert, always disconnected so no success badge can be shown.
    static QVariantMap actionFailure(const QVariantMap &device, const QVariantMap &battery,
                                     const QString &path, const QString &error);
    // The connected devices among BlueZ's objects.
    static QVariantList connectedDevices(const BluezObjects &objects);
    // Every device worth showing in the list: paired/trusted always, unpaired ones only while
    // the adapter is powered and they have a name.
    static QVariantList deviceList(const BluezObjects &objects, bool powered);
    // BlueZ or D-Bus error names as a short line a person can act on.
    static QString describeError(const QString &name, const QString &message = QString());
    static bool validAddress(const QString &address);

    QVariantList devices() const { return m_devices; }
    QVariantList allDevices() const { return m_allDevices; }
    bool present() const { return m_present; }
    bool powered() const { return m_powered; }
    bool discovering() const { return m_discovering; }
    bool busy() const { return !m_busyPath.isEmpty(); }
    QString busyPath() const { return m_busyPath; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    // Turns live updates and discovery on while the popup is open, and drops them once it closes.
    Q_INVOKABLE void setActive(bool active);
    Q_INVOKABLE void setPowered(bool on);
    Q_INVOKABLE void startDiscovery();
    Q_INVOKABLE void stopDiscovery();
    // Connects a paired device, or pairs an unpaired one first and then connects it.
    Q_INVOKABLE void connectDevice(const QString &path);
    Q_INVOKABLE void disconnectDevice(const QString &path);
    Q_INVOKABLE void clearError();

Q_SIGNALS:
    // Actual connection state changes: {status: "connected"|"disconnected", path, ...}.
    void deviceChanged(const QVariantMap &device);
    // A user-requested connect/disconnect did not succeed.
    void deviceActionFailed(const QVariantMap &device, const QString &error);
    void devicesChanged();
    void allDevicesChanged();
    void adapterChanged();
    void discoveringChanged();
    void busyChanged();
    void errorChanged();

private Q_SLOTS:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated, const QDBusMessage &message);
    void onObjectsChanged();

private:
    void scheduleRefresh();
    void scheduleReport(const QString &path, bool connected);
    void report(const QString &path, quint64 token);
    void publishDevice(const QString &path, quint64 token, const QVariantMap &device, const QVariantMap &battery);
    void reportActionFailure(const QString &path, const QString &error);
    void applyObjects(const BluezObjects &objects);
    void applyAdapter(bool present, bool powered, bool discovering);
    void rebuildAllDevices();
    void maybeStartDiscovery();
    void stopDiscoveryNow();
    void pairThenConnect(quint64 op, const QString &path, const QString &address);
    void connectNow(quint64 op, const QString &path);
    void finishAction(quint64 op, const QString &failure = QString(), const QString &path = QString());
    void setBusy(const QString &path);
    void setError(const QString &message);
    bool deviceInfo(const QString &path, QVariantMap *device = nullptr, QVariantMap *battery = nullptr) const;
    QString labelFor(const QString &path) const;

    BluezObjects m_objects;
    QVariantList m_devices;
    QVariantList m_allDevices;
    QHash<QString, quint64> m_reportSeq;
    QHash<QString, bool> m_lastConnected;
    QString m_adapterPath;
    QString m_busyPath;
    QString m_error;
    bool m_present = false;
    bool m_powered = false;
    bool m_discovering = false;
    bool m_active = false;
    bool m_startedDiscovery = false;
    bool m_discoveryCallPending = false;
    bool m_seeded = false;
    int m_generation = 0;
    quint64 m_actionOp = 0;
    QTimer *m_refreshTimer = nullptr;
    QTimer *m_discoveryTimer = nullptr;
    QProcess *m_pairProcess = nullptr;
};
