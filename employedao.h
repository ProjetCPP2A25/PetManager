#ifndef EMPLOYEDAO_H
#define EMPLOYEDAO_H

#include "employe.h"
#include <QList>
#include <QString>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QDebug>

// Accès à la table EMPLOYE (Oracle, via la connexion ODBC par défaut ouverte par Connection)
class EmployeDAO {
public:
    // CRUD de base
    static bool ajouter(const Employe &employe);
    static bool modifier(const Employe &employe);
    static bool supprimer(int id);
    static Employe obtenirParId(int id);
    static QList<Employe> obtenirTous();

    // Métiers basiques
    static QList<Employe> rechercherParNom(const QString &texte);
    static QList<Employe> trierParPoste();
};

#endif // EMPLOYEDAO_H
