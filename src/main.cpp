// omapod — put music on a classic iPod and make playlists, the Omarchy way.

#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "artprovider.h"
#include "backend.h"
#include "portalfilepicker.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("omapod");
    app.setApplicationVersion("0.1.0");

    // Matches the window to omapod.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("omapod");
    app.setWindowIcon(QIcon::fromTheme("omapod"));

    // Omarchy's font, the one `omarchy font set` points the monospace alias at.
    QFont font = app.font();
    font.setFamily("monospace");
    app.setFont(font);

    QQuickStyle::setStyle("Material");

    qRegisterMetaType<Track>();
    qRegisterMetaType<QVector<Track>>();
    qRegisterMetaType<QVector<Playlist>>();
    qRegisterMetaType<DeviceInfo>();
    qRegisterMetaType<QList<quint64>>();

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    // What QML doesn't size itself (tooltips, the like) at the body size, which
    // follows the desktop's text size as Style.qml's does.
    auto followTextSize = [&app, &theme] {
        QFont font = app.font();
        font.setPixelSize(qRound(13 * theme.textScale()));
        app.setFont(font);
    };
    followTextSize();
    QObject::connect(&theme, &Theme::textScaleChanged, &app, followTextSize);
    PortalFilePicker picker;
    auto *art = new ArtProvider();
    Backend backend(&picker, art);

    // Music named on the command line goes on once the iPod is open.
    QStringList pending;
    for (const QString &arg : app.arguments().mid(1))
        if (QFileInfo::exists(arg))
            pending.append(QFileInfo(arg).absoluteFilePath());
    if (!pending.isEmpty()) {
        QObject::connect(&backend, &Backend::stateChanged, &backend, [&backend, &pending] {
            if (backend.state() == "ready" && !pending.isEmpty()) {
                backend.addPaths(pending);
                pending.clear();
            }
        });
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    // The engine takes ownership of the image provider.
    engine.addImageProvider("art", art);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    const int code = app.exec();
    // Whatever isn't written yet goes to the iPod before the window's gone.
    backend.finish();
    return code;
}
