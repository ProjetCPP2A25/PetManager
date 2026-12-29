# Projet Pet Manager - modules Stock + Animaux + Commandes + Rendez-vous (qmake)
QT += core gui sql network
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

# Accents et emojis du code bien lus avec le compilateur MSVC
msvc: QMAKE_CXXFLAGS += /utf-8

SOURCES += \
    rendezvous.cpp \
    commande.cpp \
    fournisseur.cpp \
    connexion.cpp \
    main.cpp \
    gpetmanager.cpp \
    produit.cpp \
    animal.cpp

HEADERS += \
    rendezvous.h \
    commande.h \
    fournisseur.h \
    connexion.h \
    gpetmanager.h \
    produit.h \
    animal.h

FORMS += \
    gpetmanager.ui

RESOURCES += \
    ressources.qrc

DISTFILES += \
    sql/base_commune_petmanager.sql \
    sql/ajouts_modules.sql \
    sql/donnees_test.sql \
    sql/donnees_animaux.sql \
    sql/ajout_genealogie.sql \
    sql/donnees_rdv_commande.sql \
    sql/donnees_employes.sql \
    sql/ajout_responsable_stock.sql \
    sql/supprimer_tables_obsoletes.sql
