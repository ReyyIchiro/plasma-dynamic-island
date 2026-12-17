#include "plasmasettings.h"

#include <KConfig>
#include <KConfigGroup>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>

namespace
{
const QFileDevice::Permissions kPrivateDir = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
const QFileDevice::Permissions kPrivateFile = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
}

PlasmaSettings::PlasmaSettings(QObject *parent)
    : PlasmaSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), defaultStatePath(), parent)
{
}

PlasmaSettings::PlasmaSettings(const QString &configDir, QObject *parent)
    : PlasmaSettings(configDir, configDir + QStringLiteral("/dynamic-island-plasma-state.json"), parent)
{
}

PlasmaSettings::PlasmaSettings(const QString &configDir, const QString &stateFile, QObject *parent)
    : QObject(parent)
    , m_dir(configDir)
    , m_stateFile(stateFile)
{
    // A previous run may have been killed before it could put Plasma back. Heal that first,
    // then the caller can apply a fresh suppression based on the user's real current settings.
    if (loadState()) {
        if (hasSavedState())
            restoreAll();
        else
            writeState(); // Drop an empty/default recovery file left behind.
    }
}

QString PlasmaSettings::defaultStatePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/dynamic-island/plasma-state.json");
}

bool PlasmaSettings::restoreSavedState()
{
    const QString state = defaultStatePath();
    if (!QFile::exists(state))
        return true;
    PlasmaSettings settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), state, nullptr);
    return !settings.hasSavedState() && !QFile::exists(state);
}

// Plasma only notices changes announced for a config opened by its plain name.
QString PlasmaSettings::file(const QString &name) const
{
    return m_dir == QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) ? name : m_dir + QLatin1Char('/') + name;
}

bool PlasmaSettings::hasSavedState() const
{
    return m_osd.has_value() || m_popupsActive || !m_popupApps.isEmpty();
}

bool PlasmaSettings::loadState()
{
    QFile file(m_stateFile);
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("PlasmaSettings: could not read recovery file %s", qPrintable(m_stateFile));
        return false;
    }
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning("PlasmaSettings: recovery file %s is unreadable; leaving Plasma settings alone", qPrintable(m_stateFile));
        QFile::remove(m_stateFile);
        return false;
    }

    m_osd.reset();
    m_popupsActive = false;
    m_popupApps.clear();

    const QJsonObject root = doc.object();
    const QJsonValue osdValue = root.value(QStringLiteral("osd"));
    if (osdValue.isObject()) {
        const QJsonObject osd = osdValue.toObject();
        m_osd = Original{osd.value(QStringLiteral("present")).toBool(false),
                         osd.value(QStringLiteral("value")).toBool(true)};
    }

    const QJsonObject popups = root.value(QStringLiteral("popups")).toObject();
    m_popupsActive = popups.value(QStringLiteral("active")).toBool(false);
    const QJsonObject apps = popups.value(QStringLiteral("apps")).toObject();
    for (auto it = apps.constBegin(); it != apps.constEnd(); ++it) {
        if (!it.value().isObject())
            continue;
        const QJsonObject app = it.value().toObject();
        m_popupApps.insert(it.key(), Original{app.value(QStringLiteral("present")).toBool(false),
                                              app.value(QStringLiteral("value")).toBool(true)});
    }
    if (!m_popupApps.isEmpty())
        m_popupsActive = true;
    return true;
}

bool PlasmaSettings::writeState()
{
    if (!hasSavedState()) {
        if (!QFile::exists(m_stateFile) || QFile::remove(m_stateFile))
            return true;
        qWarning("PlasmaSettings: could not remove recovery file %s", qPrintable(m_stateFile));
        return false;
    }

    const QString dir = QFileInfo(m_stateFile).absolutePath();
    if (!QDir().mkpath(dir)) {
        qWarning("PlasmaSettings: could not create %s", qPrintable(dir));
        return false;
    }
    QFile::setPermissions(dir, kPrivateDir);

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    if (m_osd) {
        root.insert(QStringLiteral("osd"), QJsonObject{{QStringLiteral("present"), m_osd->present},
                                                       {QStringLiteral("value"), m_osd->value}});
    }
    QJsonObject apps;
    for (auto it = m_popupApps.constBegin(); it != m_popupApps.constEnd(); ++it) {
        apps.insert(it.key(), QJsonObject{{QStringLiteral("present"), it.value().present},
                                          {QStringLiteral("value"), it.value().value}});
    }
    root.insert(QStringLiteral("popups"), QJsonObject{{QStringLiteral("active"), m_popupsActive},
                                                      {QStringLiteral("apps"), apps}});

    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning("PlasmaSettings: could not write recovery file %s", qPrintable(m_stateFile));
        return false;
    }
    file.setPermissions(kPrivateFile);
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        qWarning("PlasmaSettings: could not save recovery file %s", qPrintable(m_stateFile));
        return false;
    }
    QFile::setPermissions(m_stateFile, kPrivateFile);
    return true;
}

void PlasmaSettings::setOsdEnabled(bool on)
{
    if (on)
        restoreOsd();
    else
        suppressOsd();
}

void PlasmaSettings::suppressOsd()
{
    if (m_osd)
        return;
    KConfig rc(file(QStringLiteral("plasmarc")), KConfig::NoGlobals);
    KConfigGroup group(&rc, QStringLiteral("OSD"));
    const Original original{group.hasKey(QStringLiteral("Enabled")), group.readEntry(QStringLiteral("Enabled"), true)};
    // Already switched off by the user: nothing to take over.
    if (!original.value)
        return;

    m_osd = original;
    if (!writeState()) {
        m_osd.reset();
        qWarning("PlasmaSettings: leaving Plasma OSD alone because recovery state could not be saved");
        return;
    }
    group.writeEntry(QStringLiteral("Enabled"), false, KConfig::Notify);
    if (!rc.syncNow())
        qWarning("PlasmaSettings: could not write plasmarc");
}

void PlasmaSettings::restoreOsd()
{
    if (!m_osd)
        return;
    const Original original = *m_osd;
    KConfig rc(file(QStringLiteral("plasmarc")), KConfig::NoGlobals);
    KConfigGroup group(&rc, QStringLiteral("OSD"));
    if (original.present)
        group.writeEntry(QStringLiteral("Enabled"), original.value, KConfig::Notify);
    else
        group.deleteEntry(QStringLiteral("Enabled"), KConfig::Notify);
    if (!rc.syncNow()) {
        qWarning("PlasmaSettings: could not restore plasmarc; keeping recovery state");
        return;
    }
    m_osd.reset();
    writeState();
}

void PlasmaSettings::setPopupsEnabled(bool on)
{
    if (on)
        restorePopups();
    else
        suppressPopups();
}

void PlasmaSettings::suppressPopups()
{
    if (m_popupsActive)
        return;
    KConfig rc(file(QStringLiteral("plasmanotifyrc")), KConfig::NoGlobals);
    KConfigGroup apps(&rc, QStringLiteral("Applications"));
    QHash<QString, Original> snapshot;
    for (const QString &name : apps.groupList()) {
        KConfigGroup app(&apps, name);
        const bool present = app.hasKey(QStringLiteral("ShowPopups"));
        const bool value = app.readEntry(QStringLiteral("ShowPopups"), true);
        // The user already muted this app; leave their own setting out of our snapshot.
        if (!value)
            continue;
        snapshot.insert(name, Original{present, value});
    }

    m_popupsActive = true;
    for (auto it = snapshot.constBegin(); it != snapshot.constEnd(); ++it)
        m_popupApps.insert(it.key(), it.value());
    if (!writeState()) {
        m_popupsActive = false;
        m_popupApps.clear();
        qWarning("PlasmaSettings: leaving Plasma popups alone because recovery state could not be saved");
        return;
    }
    if (snapshot.isEmpty())
        return;

    for (auto it = snapshot.constBegin(); it != snapshot.constEnd(); ++it)
        apps.group(it.key()).writeEntry(QStringLiteral("ShowPopups"), false, KConfig::Notify);
    if (!rc.syncNow())
        qWarning("PlasmaSettings: could not write plasmanotifyrc");
}

void PlasmaSettings::restorePopups()
{
    if (!m_popupsActive && m_popupApps.isEmpty())
        return;
    KConfig rc(file(QStringLiteral("plasmanotifyrc")), KConfig::NoGlobals);
    KConfigGroup apps(&rc, QStringLiteral("Applications"));
    for (auto it = m_popupApps.constBegin(); it != m_popupApps.constEnd(); ++it) {
        KConfigGroup app(&apps, it.key());
        if (it.value().present) {
            app.writeEntry(QStringLiteral("ShowPopups"), it.value().value, KConfig::Notify);
        } else {
            app.deleteEntry(QStringLiteral("ShowPopups"), KConfig::Notify);
            // Do not leave an empty group behind for an app that had never been seen before.
            if (app.keyList().isEmpty())
                app.deleteGroup(KConfig::Notify);
        }
    }
    if (!rc.syncNow()) {
        qWarning("PlasmaSettings: could not restore plasmanotifyrc; keeping recovery state");
        return;
    }
    m_popupApps.clear();
    m_popupsActive = false;
    writeState();
}

void PlasmaSettings::hidePopupsFor(const QString &desktopEntry)
{
    if (!m_popupsActive || desktopEntry.isEmpty())
        return;
    KConfig rc(file(QStringLiteral("plasmanotifyrc")), KConfig::NoGlobals);
    KConfigGroup apps(&rc, QStringLiteral("Applications"));
    KConfigGroup app(&apps, desktopEntry);
    const bool present = app.hasKey(QStringLiteral("ShowPopups"));
    const bool value = app.readEntry(QStringLiteral("ShowPopups"), true);
    if (!value || m_popupApps.contains(desktopEntry))
        return;

    m_popupApps.insert(desktopEntry, Original{present, value});
    if (!writeState()) {
        m_popupApps.remove(desktopEntry);
        qWarning("PlasmaSettings: leaving popup setting for %s alone because recovery state could not be saved", qPrintable(desktopEntry));
        return;
    }
    app.writeEntry(QStringLiteral("ShowPopups"), false, KConfig::Notify);
    if (!rc.syncNow())
        qWarning("PlasmaSettings: could not write plasmanotifyrc");
}

bool PlasmaSettings::restoreAll()
{
    restoreOsd();
    restorePopups();
    if (!hasSavedState())
        writeState();
    return !hasSavedState() && !QFile::exists(m_stateFile);
}

bool PlasmaSettings::osdEnabled() const
{
    KConfig rc(file(QStringLiteral("plasmarc")), KConfig::NoGlobals);
    return KConfigGroup(&rc, QStringLiteral("OSD")).readEntry(QStringLiteral("Enabled"), true);
}

bool PlasmaSettings::popupsEnabled(const QString &desktopEntry) const
{
    KConfig rc(file(QStringLiteral("plasmanotifyrc")), KConfig::NoGlobals);
    return KConfigGroup(&rc, QStringLiteral("Applications")).group(desktopEntry).readEntry(QStringLiteral("ShowPopups"), true);
}
