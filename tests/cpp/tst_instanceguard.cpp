#include "instanceguard.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

class TestInstanceGuard : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void onlyOneGuardCanHoldTheLock()
    {
        QTemporaryDir dir;
        InstanceGuard first(dir.path());
        QCOMPARE(first.lockPath(), QDir(dir.path()).filePath(QStringLiteral("dynamic-island.lock")));
        QVERIFY(first.tryLock());
        QVERIFY(first.isLocked());
        QVERIFY(QFile::exists(first.lockPath()));

        InstanceGuard second(dir.path());
        QVERIFY(!second.tryLock());
        QVERIFY(!second.isLocked());

        first.unlock();
        QVERIFY(!first.isLocked());
        QVERIFY(second.tryLock());
        QVERIFY(second.isLocked());
        second.unlock();
        QVERIFY(!QFile::exists(first.lockPath()));
    }

    void tryLockIsIdempotent()
    {
        QTemporaryDir dir;
        InstanceGuard guard(dir.path());
        QVERIFY(guard.tryLock());
        QVERIFY(guard.tryLock());
        guard.unlock();
        guard.unlock();
        QVERIFY(!guard.isLocked());
    }
};

QTEST_GUILESS_MAIN(TestInstanceGuard)
#include "tst_instanceguard.moc"
