#include "appconfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace
{
// Desktop Entry Exec fields quote arguments with double quotes; these characters need a backslash
// inside them, and a literal percent sign is doubled so it is not mistaken for a field code.
QString quoteExec(const QString &program)
{
    QString quoted;
    quoted.reserve(program.size() + 2);
    quoted.append(QLatin1Char('"'));
    for (const QChar c : program) {
        if (c == QLatin1Char('\n') || c == QLatin1Char('\r'))
            continue;
        if (c == QLatin1Char('"') || c == QLatin1Char('\\') || c == QLatin1Char('`') || c == QLatin1Char('$'))
            quoted.append(QLatin1Char('\\'));
        if (c == QLatin1Char('%'))
            quoted.append(QLatin1Char('%'));
        quoted.append(c);
    }
    quoted.append(QLatin1Char('"'));
    // KConfig decodes backslash escapes in the value before the Exec quoting rules run,
    // so every backslash the quoting rules need must itself be written as a pair.
    return quoted.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
}
}

QString AppConfig::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/dynamic-island.conf");
}

QString AppConfig::autostartPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/dynamic-island.desktop");
}

AppConfig::AppConfig(QObject *parent)
    : AppConfig(defaultPath(), parent)
{
}

AppConfig::AppConfig(const QString &path, QObject *parent)
    : QObject(parent)
    , m_path(path)
{
    // Create it before the settings page can write to it, so it is never readable by others.
    QFile file(path);
    if (!file.exists() && file.open(QIODevice::WriteOnly))
        file.close();
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

bool AppConfig::autostart() const
{
    return QFile::exists(autostartPath());
}

void AppConfig::setAutostart(bool on)
{
    if (on == autostart())
        return;
    const QString entry = autostartPath();
    if (on) {
        QDir().mkpath(QFileInfo(entry).path());
        QSaveFile file(entry);
        if (!file.open(QIODevice::WriteOnly))
            return;
        file.write("[Desktop Entry]\nType=Application\nName=Dynamic Island\nComment=Song and controls at the top of the screen\nExec=");
        file.write(quoteExec(QCoreApplication::applicationFilePath()).toUtf8());
        file.write("\nIcon=media-playback-start\nTerminal=false\nX-KDE-autostart-after=panel\n");
        if (!file.commit())
            return;
    } else {
        QFile::remove(entry);
    }
    Q_EMIT autostartChanged();
}
