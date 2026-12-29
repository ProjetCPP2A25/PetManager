# Projet Pet Manager - modules Stock + Animaux + Commandes + Rendez-vous (qmake)
QT += core gui sql network serialport charts printsupport
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

# Accents et emojis du code bien lus avec le compilateur MSVC
msvc: QMAKE_CXXFLAGS += /utf-8

SOURCES += \
    arduino.cpp \
    rendezvous.cpp \
    commande.cpp \
    fournisseur.cpp \
    connexion.cpp \
    main.cpp \
    gpetmanager.cpp \
    produit.cpp \
    animal.cpp \
    employe.cpp \
    employedao.cpp \
    pointagedao.cpp \
    employespage.cpp

HEADERS += \
    arduino.h \
    rendezvous.h \
    commande.h \
    fournisseur.h \
    connexion.h \
    gpetmanager.h \
    produit.h \
    animal.h \
    employe.h \
    employedao.h \
    pointagedao.h \
    employespage.h

FORMS += \
    gpetmanager.ui \
    employespage.ui

RESOURCES += \
    ressources.qrc \
    employes.qrc

DISTFILES += \
    sql/base_commune_petmanager.sql \
    sql/ajouts_modules.sql \
    sql/donnees_test.sql \
    sql/donnees_animaux.sql \
    sql/donnees_rdv_commande.sql \
    sql/donnees_employes.sql \
    sql/ajout_responsable_stock.sql \
    sql/supprimer_tables_obsoletes.sql \
    sql/creer_table_pointage.sql
