#include "instanceguard.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QStandardPaths>

#include <unistd.h>

namespace
{
QString lockPathIn(const QString &directory)
{
    if (!directory.isEmpty())
        return QDir(directory).filePath(QStringLiteral("dynamic-island.lock"));

    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath() + QStringLiteral("/dynamic-island-") + QString::number(::getuid());
    return QDir(dir).filePath(QStringLiteral("dynamic-island.lock"));
}
}

InstanceGuard::InstanceGuard(const QString &directory)
    : m_path(lockPathIn(directory))
{
}

InstanceGuard::~InstanceGuard()
{
    unlock();
}

bool InstanceGuard::tryLock()
{
    if (m_locked)
        return true;
    if (!QDir().mkpath(QFileInfo(m_path).absolutePath())) {
        qWarning("InstanceGuard: could not create %s", qPrintable(QFileInfo(m_path).absolutePath()));
        return false;
    }
    auto lock = std::make_unique<QLockFile>(m_path);
    if (!lock->tryLock(0)) {
        if (lock->error() == QLockFile::PermissionError)
            qWarning("InstanceGuard: could not open lock file %s", qPrintable(m_path));
        return false;
    }
    m_lock = std::move(lock);
    m_locked = true;
    return true;
}

void InstanceGuard::unlock()
{
    if (!m_locked)
        return;
    if (m_lock)
        m_lock->unlock();
    m_lock.reset();
    m_locked = false;
}
