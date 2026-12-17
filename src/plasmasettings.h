#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <optional>
#include <qqmlintegration.h>

// Switches off Plasma's own volume/brightness box and notification popups while the island shows them.
// Every changed key is snapshotted into a private recovery file first, so a clean exit, a crash
// followed by the next start, or `dynamic-island --restore-plasma` restores the user's own values
// (including keys that were absent and apps the user had already muted).
class PlasmaSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit PlasmaSettings(QObject *parent = nullptr);
    // Custom config directory (used by tests): keeps its recovery file beside the fake configs.
    explicit PlasmaSettings(const QString &configDir, QObject *parent = nullptr);
    PlasmaSettings(const QString &configDir, const QString &stateFile, QObject *parent = nullptr);

    Q_INVOKABLE void setOsdEnabled(bool on);
    bool osdEnabled() const;

    // Plasma only has a per-app popup switch, so it is set for every eligible app it has seen.
    Q_INVOKABLE void setPopupsEnabled(bool on);
    // For an app notifying for the first time; its first popup may still show.
    Q_INVOKABLE void hidePopupsFor(const QString &desktopEntry);
    bool popupsEnabled(const QString &desktopEntry) const;

    // Puts back every Plasma setting this app changed and removes the recovery state.
    Q_INVOKABLE bool restoreAll();
    bool hasSavedState() const;

    // Restores the real user config from the default recovery file (shutdown / --restore-plasma).
    static bool restoreSavedState();
    static QString defaultStatePath();

private:
    struct Original {
        bool present = false;
        bool value = true;
    };

    QString file(const QString &name) const;
    bool loadState();
    bool writeState();
    void suppressOsd();
    void restoreOsd();
    void suppressPopups();
    void restorePopups();

    QString m_dir;
    QString m_stateFile;
    std::optional<Original> m_osd;
    bool m_popupsActive = false;
    QHash<QString, Original> m_popupApps;
};
