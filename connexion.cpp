#include "connexion.h"

Connexion::Connexion()
{
    db = QSqlDatabase::addDatabase("QODBC");
}

Connexion::~Connexion()
{
    if (db.isOpen())
        db.close();
}

Connexion& Connexion::createInstance()
{
    static Connexion instance;   // instance unique du Singleton
    return instance;
}

bool Connexion::createConnection()
{
    if (db.isOpen())
        return true;                         // deja ouverte (tous les modules partagent la meme)

    db.setDatabaseName("PetManager");        // source de donnees ODBC (commune au groupe)
    db.setUserName("petmanager");            // utilisateur Oracle commun
    db.setPassword("0000");                  // mot de passe Oracle commun

    if (db.open()) {
        qDebug() << "Connexion etablie";
        return true;
    }
    qDebug() << "Echec de la connexion :" << db.lastError().text();
    return false;
}

void Connexion::closeConnection()
{
    if (db.isOpen())
        db.close();
}

QString Connexion::derniereErreur() const
{
    return db.lastError().text();
}
