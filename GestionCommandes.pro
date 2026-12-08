# =====================================================================
#  Module Commandes — projet autonome (branche GestionCommandes)
#
#  serialport : atelier 4, liaison avec la carte Arduino
#  sql        : connexion Oracle via QODBC
# =====================================================================

QT       += core gui sql serialport
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

SOURCES += \
    main.cpp \
    connexion.cpp \
    gpetmanager.cpp \
    commande.cpp \
    arduino.cpp

HEADERS += \
    connexion.h \
    gpetmanager.h \
    commande.h \
    arduino.h

FORMS += \
    gpetmanager.ui

# Les icônes de l'interface. Reprendre le nom exact du fichier de
# ressources du projet complet, il peut s'appeler autrement.
RESOURCES += \
    ressources.qrc
