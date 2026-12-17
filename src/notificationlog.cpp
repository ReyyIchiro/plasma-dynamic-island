#include "notificationlog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

NotificationLog::NotificationLog(QObject *parent)
    : NotificationLog(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/dynamic-island/notifications.json"), parent)
{
}

NotificationLog::NotificationLog(const QString &file, QObject *parent)
    : QObject(parent)
    , m_file(file)
{
    QFile f(m_file);
    // A broken file reads as an empty array, and the next save replaces it. Non-object rows would throw in QML.
    if (f.open(QIODevice::ReadOnly)) {
        QFile::setPermissions(m_file, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        const QJsonArray rows = QJsonDocument::fromJson(f.readAll()).array();
        for (const QJsonValue &row : rows) {
            if (row.isObject())
                m_items.append(row.toObject().toVariantMap());
        }
    }
}

void NotificationLog::save(const QVariantList &items)
{
    m_items = items;
    const QString dir = QFileInfo(m_file).absolutePath();
    const bool existed = QFileInfo::exists(dir);
    QDir().mkpath(dir);
    if (!existed || QFileInfo(dir).fileName() == QLatin1String("dynamic-island"))
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QSaveFile f(m_file);
    // Bodies hold private messages, so only the owner may read the file.
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(QJsonDocument(QJsonArray::fromVariantList(m_items)).toJson(QJsonDocument::Compact));
        if (f.commit())
            QFile::setPermissions(m_file, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    Q_EMIT itemsChanged();
}
