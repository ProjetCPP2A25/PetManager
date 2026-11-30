QT       += core gui widgets sql network

TARGET    = PetManager
TEMPLATE  = app

CONFIG   += c++17

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    connexion.cpp \
    animal.cpp \
    carnet.cpp

HEADERS += \
    mainwindow.h \
    connexion.h \
    animal.h \
    carnet.h

FORMS += \
    mainwindow.ui

# /utf-8 uniquement pour MSVC (Visual Studio)
msvc {
    QMAKE_CXXFLAGS += /utf-8
}
