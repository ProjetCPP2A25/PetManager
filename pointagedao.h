#ifndef POINTAGEDAO_H
#define POINTAGEDAO_H

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>

class QWidget;

struct Pointage {
    int id = 0;
    int idEmploye = 0;
    QString nom;
    QString prenom;
    QString poste;
    QString type;            // "ENTREE" ou "SORTIE"
    QDateTime dateHeure;
};

class PointageDAO {
public:
    static bool employeExiste(int idEmploye);

    // Enregistre le pointage suivant : alterne ENTREE / SORTIE selon le dernier pointage du jour.
    // Renvoie le type enregistré ("ENTREE" / "SORTIE"), ou "" en cas d'erreur.
    static QString enregistrer(int idEmploye, const QDateTime &quand = QDateTime::currentDateTime());

    static QList<Pointage> obtenirDuJour(const QDate &jour);

    // ---- Cartes RFID (table CARTE_RFID : UID de la carte -> employé) ----
    static bool employeAUneCarte(int idEmploye);
    static int employeParUid(const QString &uid);                  // 0 si la carte est inconnue
    static bool associerCarte(const QString &uid, int idEmploye);
    static QString nomEmploye(int idEmploye);                      // "Prénom Nom"

    // Bouton « Carte RFID » de la page Employés : la PROCHAINE carte lue est associée à cet employé
    static void attendreCarte(int idEmploye);
    static bool associationEnAttente();
    static bool associationTerminee();
    static bool associationReussie();
    static void annulerAttente();
    static QString dernierMessage();

    // Point d'entrée unique quand l'Arduino envoie l'UID d'une carte :
    // identifie l'employé (ou propose d'associer une carte inconnue), enregistre l'entrée / sortie
    // et renvoie le message à afficher ("" si rien à dire).
    static QString traiterCarte(const QString &uid, QWidget *parent = nullptr);
};

#endif // POINTAGEDAO_H
