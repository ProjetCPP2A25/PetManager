QT += widgets sql charts printsupport network
CONFIG += c++17

# Lecture de l'Arduino : activée seulement si le module Qt Serial Port est installé
qtHaveModule(serialport) {
    QT += serialport
    DEFINES += HAS_SERIALPORT
}

# Accents et emojis du code bien lus avec le compilateur MSVC
msvc: QMAKE_CXXFLAGS += /utf-8

SOURCES += \
    main.cpp \
    connexionpage.cpp \
    authmanager.cpp \
    dialogsauth.cpp \
    customdialog.cpp \
    langue.cpp \
    smssender.cpp \
    connection.cpp \
    employe.cpp \
    employedao.cpp \
    pointagedao.cpp \
    arduinopointage.cpp \
    employespage.cpp

HEADERS += \
    connexionpage.h \
    authmanager.h \
    dialogsauth.h \
    customdialog.h \
    langue.h \
    smssender.h \
    connection.h \
    employe.h \
    employedao.h \
    pointagedao.h \
    arduinopointage.h \
    employespage.h

FORMS += \
    employespage.ui

RESOURCES += \
    employes.qrc
