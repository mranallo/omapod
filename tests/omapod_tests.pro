QT += core gui qml quick quickcontrols2 testlib dbus concurrent
CONFIG += c++17 testcase link_pkgconfig
PKGCONFIG += libgpod-1.0 gdk-pixbuf-2.0 glib-2.0
TARGET = omapod_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/artprovider.h \
    ../src/backend.h \
    ../src/devices.h \
    ../src/filepicker.h \
    ../src/ipoddb.h \
    ../src/media.h \
    ../src/models.h \
    ../src/session.h \
    ../src/theme.h \
    ../src/track.h \
    ../src/translator.h

SOURCES += \
    omapod_tests.cpp \
    ../src/artprovider.cpp \
    ../src/backend.cpp \
    ../src/devices.cpp \
    ../src/ipoddb.cpp \
    ../src/media.cpp \
    ../src/models.cpp \
    ../src/session.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

RESOURCES += ../src/i18n.qrc
