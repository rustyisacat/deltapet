#pragma once

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// Registers a "hide / show" shortcut through the xdg-desktop-portal GlobalShortcuts interface
// (KDE, GNOME 48+, Hyprland). Where the portal is missing this silently does nothing.
class GlobalShortcut : public QObject {
    Q_OBJECT
  public:
    explicit GlobalShortcut(QObject *parent = nullptr) : QObject(parent) {
        struct Registered {
            Registered() {
                qDBusRegisterMetaType<Shortcut>();
                qDBusRegisterMetaType<QList<Shortcut>>();
            }
        };
        static Registered once;

        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected())
            return;
        const QString service = "org.freedesktop.portal.Desktop";
        const QString path = "/org/freedesktop/portal/desktop";
        const QString iface = "org.freedesktop.portal.GlobalShortcuts";
        const QString session =
            path + "/session/" + bus.baseService().mid(1).replace('.', '_') + "/deltapet";
        bus.connect(service, path, iface, "Activated", this,
                    SLOT(activated(QDBusObjectPath, QString, qulonglong, QVariantMap)));

        QDBusMessage create = QDBusMessage::createMethodCall(service, path, iface, "CreateSession");
        create << QVariantMap{{"handle_token", "deltapet_req"},
                              {"session_handle_token", "deltapet"}};
        bus.call(create, QDBus::NoBlock);

        QTimer::singleShot(1500, this, [=] {
            QDBusMessage bind =
                QDBusMessage::createMethodCall(service, path, iface, "BindShortcuts");
            QList<Shortcut> list{
                {"toggle",
                 {{"description", "Hide / show DeltaPet"}, {"preferred_trigger", "LOGO+ALT+d"}}}};
            bind << QVariant::fromValue(QDBusObjectPath(session)) << QVariant::fromValue(list)
                 << QString() << QVariantMap{{"handle_token", "deltapet_bind"}};
            QDBusConnection::sessionBus().call(bind, QDBus::NoBlock);
        });
    }

    struct Shortcut {
        QString id;
        QVariantMap props;
    };

  signals:
    void triggered();

  private slots:
    void activated(QDBusObjectPath, QString id, qulonglong, QVariantMap) {
        if (id == "toggle")
            emit triggered();
    }
};

Q_DECLARE_METATYPE(GlobalShortcut::Shortcut)
Q_DECLARE_METATYPE(QList<GlobalShortcut::Shortcut>)

inline QDBusArgument &operator<<(QDBusArgument &a, const GlobalShortcut::Shortcut &s) {
    a.beginStructure();
    a << s.id << s.props;
    a.endStructure();
    return a;
}

inline const QDBusArgument &operator>>(const QDBusArgument &a, GlobalShortcut::Shortcut &s) {
    a.beginStructure();
    a >> s.id >> s.props;
    a.endStructure();
    return a;
}
