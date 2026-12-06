#include <QApplication>
#include <QIcon>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include "searchresult.h"
#include "mainwindow.h"

namespace {
void selectLinuxPlatform(int argc, char *argv[]) {
    if (!qgetenv("QT_QPA_PLATFORM").isEmpty()) return;
    for (int i = 1; i < argc; ++i) {
        const QByteArray argument(argv[i]);
        if (argument == "-platform" || argument == "--platform" ||
            argument.startsWith("-platform=") || argument.startsWith("--platform=")) return;
    }

    const QString session = qEnvironmentVariable("XDG_SESSION_TYPE");
    const QString display = qEnvironmentVariable("WAYLAND_DISPLAY");
    const bool hasSocketFd = qEnvironmentVariableIsSet("WAYLAND_SOCKET");
    const bool checkWayland = hasSocketFd || (session != "x11" && (session == "wayland" || !display.isEmpty()));
    bool hasWayland = hasSocketFd;
    if (checkWayland && !hasSocketFd) {
        const QString socket = display.isEmpty() ? QStringLiteral("wayland-0") : display;
        const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        hasWayland = QDir::isAbsolutePath(socket) ? QFileInfo::exists(socket)
                     : !runtime.isEmpty() && QFileInfo::exists(QDir(runtime).filePath(socket));
    }
    const bool hasX11 = !qgetenv("DISPLAY").isEmpty();
    if (hasWayland) qputenv("QT_QPA_PLATFORM", hasX11 ? "wayland;xcb" : "wayland");
    else if (hasX11) qputenv("QT_QPA_PLATFORM", "xcb");
}
}

int main(int argc, char *argv[]) {
    selectLinuxPlatform(argc, argv);
    qRegisterMetaType<SearchResult>("SearchResult");
    QApplication app(argc, argv);
    QApplication::setStyle("Fusion");

    app.setApplicationName("Stellar Busqueda");
    app.setApplicationVersion("2.0.0");
    app.setOrganizationName("StellarBusqueda");
    app.setWindowIcon(QIcon(":/app-icon"));
    app.setDesktopFileName("StellarBusqueda");

    MainWindow window;
    window.show();

    return app.exec();
}
