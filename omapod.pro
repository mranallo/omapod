QT += core gui qml quick quickcontrols2 dbus concurrent

CONFIG += c++17 release link_pkgconfig
PKGCONFIG += libgpod-1.0 gdk-pixbuf-2.0 glib-2.0
TARGET = omapod
TEMPLATE = app

HEADERS += \
    src/artprovider.h \
    src/backend.h \
    src/devices.h \
    src/filepicker.h \
    src/ipoddb.h \
    src/media.h \
    src/models.h \
    src/portalfilepicker.h \
    src/session.h \
    src/theme.h \
    src/track.h \
    src/translator.h

SOURCES += \
    src/artprovider.cpp \
    src/backend.cpp \
    src/devices.cpp \
    src/ipoddb.cpp \
    src/main.cpp \
    src/media.cpp \
    src/models.cpp \
    src/portalfilepicker.cpp \
    src/session.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
