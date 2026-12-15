#pragma once

#include <QLocalSocket>
#include <QString>

inline QString hyprRequest(const QString &cmd) {
    QByteArray sig = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty())
        return {};
    QLocalSocket s;
    s.connectToServer(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + sig + "/.socket.sock");
    if (!s.waitForConnected(50))
        return {};
    s.write(cmd.toUtf8());
    s.waitForBytesWritten(50);
    QByteArray out;
    while (s.waitForReadyRead(60))
        out += s.readAll();
    out += s.readAll();
    return QString::fromUtf8(out);
}

// Sends a command without waiting for the reply, for things done every frame.
inline void hyprSend(const QString &cmd) {
    QByteArray sig = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty())
        return;
    QLocalSocket s;
    s.connectToServer(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + sig + "/.socket.sock");
    if (!s.waitForConnected(50))
        return;
    s.write(cmd.toUtf8());
    s.waitForBytesWritten(50);
    s.waitForReadyRead(20); // Hyprland answers at once; closing before it reads drops the command.
    s.disconnectFromServer();
}
