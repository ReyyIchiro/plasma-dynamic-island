#pragma once

#include <QByteArray>
#include <QDBusArgument>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

// NetworkManager's nested settings map (a{sa{sv}}): section -> setting -> value.
using NmSettings = QMap<QString, QVariantMap>;
Q_DECLARE_METATYPE(NmSettings)
QDBusArgument &operator<<(QDBusArgument &arg, const NmSettings &settings);
const QDBusArgument &operator>>(const QDBusArgument &arg, NmSettings &settings);

// One access point as NetworkManager reports it, plus the saved profile it matches.
struct WifiNetwork
{
    QString path;
    QString devicePath;
    QByteArray ssid;
    int strength = 0;
    uint flags = 0;
    uint wpaFlags = 0;
    uint rsnFlags = 0;
    bool active = false;
    QString savedPath;
    qlonglong timestamp = 0;
};

// Lists and controls Wi-Fi through NetworkManager's system D-Bus API, without putting a password
// into any process argument. List updates only run while the popup asks for them (setActive).
class WifiNetworks : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // [{ssid, path, devicePath, strength, security, secured, needsPassword, enterprise, saved,
    //   savedPath, connected}], connected first then strongest first.
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(bool enabled READ enabled NOTIFY enabledChanged)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busySsid READ busySsid NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit WifiNetworks(QObject *parent = nullptr);
    ~WifiNetworks() override;

    static QString securityLabel(uint flags, uint wpaFlags, uint rsnFlags);
    static bool isSecured(uint flags, uint wpaFlags, uint rsnFlags);
    static bool needsPassword(uint flags, uint wpaFlags, uint rsnFlags);
    static bool isEnterprise(uint flags, uint wpaFlags, uint rsnFlags);
    // Whether the entered secret has a valid shape for the access point's security.
    static bool validPassword(uint flags, uint wpaFlags, uint rsnFlags, const QString &password);
    // Profile for a new connection, with the security section matching the access point.
    static NmSettings buildSettings(const QByteArray &ssid, uint flags, uint wpaFlags, uint rsnFlags, const QString &password);
    // An existing profile with its security section and password brought up to date, other sections kept.
    static NmSettings updateSettings(const NmSettings &existing, uint flags, uint wpaFlags, uint rsnFlags, const QString &password);
    // A saved NetworkManager profile's Wi-Fi SSID and last-used timestamp.
    static bool parseProfile(const NmSettings &settings, QByteArray *ssid, qlonglong *timestamp);
    // Deduplicated networks for QML, connected first, then strongest first.
    static QVariantList summarize(const QList<WifiNetwork> &found);
    // NetworkManager or D-Bus errors as a short line a person can act on.
    static QString describeError(const QDBusError &error);

    QVariantList networks() const { return m_networks; }
    bool enabled() const { return m_enabled; }
    bool available() const { return m_available; }
    bool scanning() const { return m_scanning; }
    bool busy() const { return !m_busySsid.isEmpty(); }
    QString busySsid() const { return m_busySsid; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    // Turns live list updates on while the popup is open, and drops them once it closes.
    Q_INVOKABLE void setActive(bool active);
    Q_INVOKABLE void startScan();
    Q_INVOKABLE void setEnabled(bool on);
    Q_INVOKABLE void connectNetwork(const QString &ssid, const QString &path, const QString &password);
    Q_INVOKABLE void disconnectNetwork();
    Q_INVOKABLE void clearError();

Q_SIGNALS:
    void networksChanged();
    void enabledChanged();
    void availableChanged();
    void scanningChanged();
    void busyChanged();
    void errorChanged();

private Q_SLOTS:
    void onRootPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated, const QDBusMessage &message);
    void onConnectionsChanged();
    void onConnectionUpdated();

private:
    struct CachedProfile
    {
        QByteArray ssid;
        qlonglong timestamp = 0;
    };

    void subscribe(bool on);
    void maybeUnsubscribe();
    void readEnabled();
    void discoverDevice(int generation, const QStringList &devicePaths);
    void fetchWireless(int generation, const QString &devicePath);
    void refreshProfiles();
    void rebuildNetworks();
    void applyNetworks(const QList<WifiNetwork> &raw, bool available);
    void applyNoDevice(bool networkManagerUp);
    void setEnabledState(bool enabled);
    void setAvailable(bool available);
    void setBusy(const QString &ssid);
    void setError(const QString &error);
    void setScanning(bool scanning);
    void scheduleRefresh(int delay);
    void requestScanIfReady();
    void updateSavedAndActivate(quint64 op, const WifiNetwork &ap, const QString &ssid, const QString &password);
    void activateConnection(quint64 op, const QString &connectionPath, const QString &devicePath, const QString &apPath, const QString &ssid);
    void addAndActivate(quint64 op, const WifiNetwork &ap, const QString &ssid, const QString &password);
    void watchActiveConnection(quint64 op, const QString &activePath, const QString &ssid);
    void handleActiveState(quint64 op, uint state, const QString &ssid, uint reason);
    void succeedConnect(quint64 op);
    void failConnect(quint64 op, const QString &message);

    QVariantList m_networks;
    QList<WifiNetwork> m_rawNetworks;
    // The chosen access point for each SSID in m_networks, for connectNetwork and disconnectNetwork.
    QHash<QString, WifiNetwork> m_selected;
    // Saved 802-11-wireless profiles by connection path, cached until settings announce a change.
    QHash<QString, CachedProfile> m_profiles;
    QString m_devicePath;
    QString m_activeSsid;
    bool m_enabled = false;
    bool m_available = false;
    bool m_scanning = false;
    bool m_scanWanted = false;
    bool m_scanCallPending = false;
    bool m_active = false;
    bool m_subscribed = false;
    QString m_busySsid;
    QString m_pendingSsid;
    QString m_pendingActivePath;
    QString m_error;
    bool m_profilesDirty = true;
    qlonglong m_lastScan = 0;
    qlonglong m_scanBaseline = 0;
    int m_generation = 0;
    int m_profileRequest = 0;
    quint64 m_connectOp = 0;
    class QTimer *m_refreshTimer = nullptr;
    class QTimer *m_scanTimer = nullptr;
    class QTimer *m_connectTimer = nullptr;
};
