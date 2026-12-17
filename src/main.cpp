#include "instanceguard.h"
#include "plasmasettings.h"

#include <LayerShellQt/Window>
#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>
#include <QSocketNotifier>

#include <csignal>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace
{
int signalFds[2] = {-1, -1};

void onQuitSignal(int signo)
{
    const char byte = static_cast<char>(signo);
    [[maybe_unused]] const auto written = ::write(signalFds[0], &byte, sizeof(byte));
}

// Turn SIGTERM/SIGINT/SIGHUP/SIGQUIT into a normal Qt quit, so aboutToQuit can restore Plasma's
// settings when the session logs out, systemd stops us, or the shell sends Ctrl-C.
void installQuitSignalHandlers(QCoreApplication &app)
{
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, signalFds) != 0) {
        qWarning("Dynamic Island: could not create the signal pipe");
        return;
    }
    // The signal handler must never block if several signals arrive before the loop wakes up.
    for (const int fd : signalFds)
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    auto *notifier = new QSocketNotifier(signalFds[1], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [notifier] {
        notifier->setEnabled(false);
        char byte = 0;
        [[maybe_unused]] const auto got = ::read(signalFds[1], &byte, sizeof(byte));
        QCoreApplication::quit();
    });

    struct sigaction action {};
    action.sa_handler = onQuitSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    for (const int signo : {SIGTERM, SIGINT, SIGHUP, SIGQUIT})
        ::sigaction(signo, &action, nullptr);
}
}

int main(int argc, char *argv[])
{
    // Recovery command that works without a display: put back Plasma's own OSD/popup settings
    // if an earlier run crashed or was killed before it could clean up.
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--restore-plasma") == 0) {
            QCoreApplication core(argc, argv);
            InstanceGuard guard;
            if (!guard.tryLock()) {
                qWarning("Dynamic Island is running; stop it before restoring Plasma settings.");
                return 1;
            }
            const bool restored = PlasmaSettings::restoreSavedState();
            if (!restored)
                qWarning("Dynamic Island: could not restore every Plasma setting");
            return restored ? 0 : 1;
        }
    }

    // A second copy would draw another island, load more KWin scripts and fight over Plasma's
    // settings. Take the lock before connecting to Wayland so a second launch is a cheap no-op.
    InstanceGuard instance;
    if (!instance.tryLock()) {
        qWarning("Dynamic Island is already running.");
        return 0;
    }

    // QApplication, not QGuiApplication: the settings window uses the desktop style, which needs QtWidgets.
    QApplication app(argc, argv);
    // KGlobalAccel files the shortcut under this app in System Settings → Shortcuts.
    app.setDesktopFileName(QStringLiteral("dynamic-island"));
    app.setApplicationName(QStringLiteral("dynamic-island"));
    app.setApplicationDisplayName(QStringLiteral("Dynamic Island"));

    installQuitSignalHandlers(app);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [] {
        if (!PlasmaSettings::restoreSavedState())
            qWarning("Dynamic Island: could not restore every Plasma setting on exit");
    });

    // Closing the settings window must not quit the island.
    app.setQuitOnLastWindowClosed(false);

    QQmlApplicationEngine engine;
    engine.loadFromModule("Island", "Main");
    if (engine.rootObjects().isEmpty()) {
        PlasmaSettings::restoreSavedState();
        return 1;
    }

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    auto *layer = LayerShellQt::Window::get(window);
    // KWin maps unknown scopes to a normal window, which Show Desktop hides.
    layer->setScope(QStringLiteral("dock"));
    layer->setLayer(LayerShellQt::Window::LayerTop);
    layer->setAnchors(LayerShellQt::Window::AnchorTop);
    // -1 ignores other docks' reserved space, so a top panel doesn't push the island below it.
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    layer->setMargins({0, 0, 0, 0});
    // On a multi-monitor desktop Qt's default window screen can be the one at (0, 0) instead of
    // KDE's primary display (e.g. an external monitor above the laptop), so the island would only
    // appear on that monitor. Pin both the Qt window and the layer surface to the primary screen
    // so the island and its full-screen watcher follow the main display.
    if (QScreen *primary = QGuiApplication::primaryScreen()) {
        window->setScreen(primary);
        layer->setScreen(primary);
    }
    window->show();

    return app.exec();
}
