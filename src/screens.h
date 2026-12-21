#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <qqmlintegration.h>

class QScreen;
class QWindow;

// Tracks the connected monitors and moves the island's layer-shell window between them.
// A layer-shell surface picks its output when it is created, so moving a visible window means
// hiding it, choosing the new screen, and showing it again to get a fresh surface.
class Screens : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Each monitor: name, model, width, height, primary. Updated on hotplug, primary or mode changes.
    Q_PROPERTY(QVariantList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(QString primary READ primary NOTIFY screensChanged)

Q_SIGNALS:
    void screensChanged();

public:
    explicit Screens(QObject *parent = nullptr);

    QVariantList screens() const { return m_screens; }
    QString primary() const { return m_primary; }

    Q_INVOKABLE bool apply(QWindow *window, const QString &preferred);
    // The screen name to use: the preferred one when present, else the primary, else the first.
    static QString resolve(const QString &preferred, const QStringList &available, const QString &primary);
    static bool applyToWindow(QWindow *window, const QString &preferred);
    static QVariantList describe(const QList<QScreen *> &screens, QScreen *primary);

private:
    void refresh();
    void scheduleRefresh();
    void watchScreen(QScreen *screen);

    QVariantList m_screens;
    QString m_primary;
    bool m_refreshPending = false;
};
