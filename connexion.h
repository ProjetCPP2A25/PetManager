#ifndef CONNEXION_H
#define CONNEXION_H

#include <QString>
#include <QSqlDatabase>
#include <QSqlError>
#include <QDebug>

// Patron Singleton (Meyers) : une seule connexion a la BD pour toute l'application
class Connexion
{
public:
    static Connexion& createInstance();    // retourne l'instance unique
    bool createConnection();               // etablit la connexion a la base
    void closeConnection();
    QString derniereErreur() const;

private:
    QSqlDatabase db;                       // connexion persistante du Singleton

    Connexion();                           // constructeur prive
    ~Connexion();                          // destructeur prive
    Connexion(const Connexion&) = delete;            // interdire la copie
    Connexion& operator=(const Connexion&) = delete; // interdire l'affectation
};

#endif // CONNEXION_H
