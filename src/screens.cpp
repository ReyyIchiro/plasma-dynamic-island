#include "screens.h"

#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <algorithm>

Screens::Screens(QObject *parent)
    : QObject(parent)
{
    if (!qGuiApp)
        return;
    for (QScreen *screen : QGuiApplication::screens())
        watchScreen(screen);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
        watchScreen(screen);
        scheduleRefresh();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *) {
        // The screen object is deleted right after this signal; refresh once Qt has moved
        // affected windows to the new primary screen.
        scheduleRefresh();
    });
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, [this](QScreen *) {
        scheduleRefresh();
    });
    // Fill the initial list without emitting: the singleton is often created while a QML binding
    // is being evaluated, and a signal there would make QML report a binding loop.
    QScreen *primary = QGuiApplication::primaryScreen();
    m_screens = describe(QGuiApplication::screens(), primary);
    m_primary = primary ? primary->name() : QString();
}

QVariantList Screens::describe(const QList<QScreen *> &screens, QScreen *primary)
{
    QList<QScreen *> ordered;
    ordered.reserve(screens.size());
    for (QScreen *screen : screens) {
        if (screen)
            ordered.append(screen);
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](QScreen *a, QScreen *b) {
        const QString left = a->name();
        const QString right = b->name();
        if (left != right)
            return left < right;
        const QRect ga = a->geometry();
        const QRect gb = b->geometry();
        if (ga.x() != gb.x())
            return ga.x() < gb.x();
        return ga.y() < gb.y();
    });
    QVariantList list;
    list.reserve(ordered.size());
    for (QScreen *screen : ordered) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), screen->name());
        entry.insert(QStringLiteral("model"), screen->model());
        entry.insert(QStringLiteral("width"), screen->geometry().width());
        entry.insert(QStringLiteral("height"), screen->geometry().height());
        entry.insert(QStringLiteral("primary"), screen == primary);
        list.append(entry);
    }
    return list;
}

QString Screens::resolve(const QString &preferred, const QStringList &available, const QString &primary)
{
    if (!preferred.isEmpty() && available.contains(preferred))
        return preferred;
    if (!primary.isEmpty() && available.contains(primary))
        return primary;
    return available.isEmpty() ? QString() : available.first();
}

bool Screens::applyToWindow(QWindow *window, const QString &preferred)
{
    if (!window || !qGuiApp)
        return false;
    const QList<QScreen *> all = QGuiApplication::screens();
    QStringList names;
    names.reserve(all.size());
    for (QScreen *screen : all) {
        if (screen)
            names.append(screen->name());
    }
    QScreen *primary = QGuiApplication::primaryScreen();
    const QString targetName = resolve(preferred, names, primary ? primary->name() : QString());
    QScreen *target = nullptr;
    for (QScreen *screen : all) {
        if (screen && screen->name() == targetName) {
            target = screen;
            break;
        }
    }
    if (!target)
        target = primary;
    if (!target && !all.isEmpty())
        target = all.first();
    if (!target)
        return false;

    auto *layer = LayerShellQt::Window::get(window);
    if (window->screen() == target && (!layer || layer->screen() == target))
        return true;

    // LayerShellQt chooses the output when the layer surface is created, so a visible window
    // needs a fresh surface on the new screen.
    const bool wasVisible = window->isVisible();
    if (wasVisible)
        window->hide();
    window->setScreen(target);
    if (layer)
        layer->setScreen(target);
    if (wasVisible)
        window->show();
    return true;
}

bool Screens::apply(QWindow *window, const QString &preferred)
{
    return applyToWindow(window, preferred);
}

void Screens::scheduleRefresh()
{
    if (m_refreshPending)
        return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this] {
        m_refreshPending = false;
        refresh();
    });
}

void Screens::refresh()
{
    QScreen *primary = QGuiApplication::primaryScreen();
    QVariantList next = describe(QGuiApplication::screens(), primary);
    const QString primaryName = primary ? primary->name() : QString();
    if (next == m_screens && primaryName == m_primary)
        return;
    m_screens = next;
    m_primary = primaryName;
    Q_EMIT screensChanged();
}

void Screens::watchScreen(QScreen *screen)
{
    if (!screen)
        return;
    connect(screen, &QScreen::geometryChanged, this, &Screens::scheduleRefresh);
}
