#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>
#include <unistd.h>

#include "Party.h"
#include "Shortcut.h"

static QString findResources() {
    const QStringList candidates = {
        qEnvironmentVariable("DELTAPET_RESOURCES"),
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
            "/deltapet/Resources",
        QCoreApplication::applicationDirPath() + "/Resources",
    };
    for (const QString &dir : candidates) {
        if (!dir.isEmpty() && QFile::exists(dir + "/manifest.json"))
            return dir;
    }
    return {};
}

// The monitor with focus under Hyprland, otherwise the primary screen.
static QScreen *chooseScreen() {
    QString wanted = qEnvironmentVariable("DELTAPET_SCREEN");
    if (wanted.isEmpty()) {
        const auto monitors =
            QJsonDocument::fromJson(hyprRequest("j/monitors").toUtf8()).array();
        for (const auto &monitor : monitors) {
            if (monitor.toObject()["focused"].toBool())
                wanted = monitor.toObject()["name"].toString();
        }
    }
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->name() == wanted)
            return screen;
    }
    return QGuiApplication::primaryScreen();
}

int main(int argc, char **argv) {
    // Compositors with layer-shell (Hyprland, sway, KDE) get a real overlay. GNOME has none, so
    // there the app runs through XWayland where stay-on-top and click-through work.
    const bool wayland = !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
    bool layerShell = false;
#ifdef HAVE_LAYERSHELL
    layerShell = wayland &&
                 !qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower().contains("gnome") &&
                 qEnvironmentVariableIsEmpty("DELTAPET_NO_LAYER");
    if (layerShell)
        LayerShellQt::Shell::useLayerShell();
#endif
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && wayland && !layerShell)
        qputenv("QT_QPA_PLATFORM", "xcb");

    QApplication app(argc, argv);
    app.setApplicationName("deltapet");
    app.setQuitOnLastWindowClosed(false);

    QString command = "show";
    for (int i = 1; i < argc; i++) {
        const QString arg = argv[i];
        if (arg.startsWith("--"))
            command = arg.mid(2);
    }

    // A running instance receives the command; a bare launch just shows it again.
    const QString socketName = "deltapet-" + QString::number(getuid());
    QLocalSocket client;
    client.connectToServer(socketName);
    if (client.waitForConnected(200)) {
        client.write(command.toUtf8());
        client.waitForBytesWritten(500);
        return 0;
    }
    if (command != "show")
        return 0;

    const QString resources = findResources();
    if (resources.isEmpty()) {
        qCritical("DeltaPet resources not found. Run Linux/install.sh first.");
        return 1;
    }

    Party party(chooseScreen(), resources, layerShell);
    GlobalShortcut shortcut;
    QObject::connect(&shortcut, &GlobalShortcut::triggered, &party,
                     [&] { party.toggleVisible(); });

    QLocalServer::removeServer(socketName);
    QLocalServer server;
    server.listen(socketName);
    QObject::connect(&server, &QLocalServer::newConnection, [&] {
        while (QLocalSocket *peer = server.nextPendingConnection()) {
            QObject::connect(peer, &QLocalSocket::readyRead, peer, [&party, peer] {
                party.command(QString::fromUtf8(peer->readAll()).trimmed());
                peer->disconnectFromServer();
            });
        }
    });
    QObject::connect(&app, &QApplication::aboutToQuit, [&] { party.save(); });
    return app.exec();
}
