#pragma once

#include <QString>
#include <memory>

class QLockFile;

// One island per user session. QLockFile reclaims a lock left behind by a crashed process,
// and the destructor releases it on a normal exit.
class InstanceGuard
{
public:
    // An empty directory uses XDG_RUNTIME_DIR (falling back to the temp directory).
    explicit InstanceGuard(const QString &directory = QString());
    ~InstanceGuard();

    InstanceGuard(const InstanceGuard &) = delete;
    InstanceGuard &operator=(const InstanceGuard &) = delete;

    bool tryLock();
    void unlock();
    bool isLocked() const { return m_locked; }
    QString lockPath() const { return m_path; }

private:
    QString m_path;
    std::unique_ptr<QLockFile> m_lock;
    bool m_locked = false;
};
