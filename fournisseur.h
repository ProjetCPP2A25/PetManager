#ifndef FOURNISSEUR_H
#define FOURNISSEUR_H

#include <QString>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QStringList>

// Structure représentant une note / évaluation attribuée à un fournisseur
struct EvaluationFournisseur {
    int idEvaluation = 0;        // Identifiant aléatoire unique de l'évaluation
    int idFournisseur = 0;       // Référence au fournisseur
    double note = 0.0;           // Note de 0.5 à 5.0 (étoiles)
    QString commentaire;         // Avis facultatif
    QDateTime dateEvaluation;    // Date et heure de l'évaluation
};

// Structure représentant une ligne du classement Leaderboard
struct LeaderboardFournisseur {
    int rang = 0;
    int idFournisseur = 0;
    QString nom;
    QString typeProduit;
    double noteMoyenne = 0.0;
    int nombreAvis = 0;
};

class Fournisseur
{
    int idFournisseur;
    QString nom;
    QString contact;
    QString telephone;
    QString email;
    QString adresse;
    QString typeProduit;
    QString statut;
    QDate dateContrat;

public:
    // Constructeurs
    Fournisseur();
    Fournisseur(int id, const QString &nom, const QString &contact,
                const QString &tel, const QString &email, const QString &adr,
                const QString &type, const QString &statut = "Actif",
                const QDate &dateContrat = QDate::currentDate());

    // Getters
    int getIdFournisseur() const    { return idFournisseur; }
    QString getNom() const          { return nom; }
    QString getContact() const      { return contact; }
    QString getTelephone() const    { return telephone; }
    QString getEmail() const        { return email; }
    QString getAdresse() const      { return adresse; }
    QString getTypeProduit() const  { return typeProduit; }
    QString getStatut() const       { return statut; }
    QDate getDateContrat() const    { return dateContrat; }

    // Setters
    void setIdFournisseur(int id)           { idFournisseur = id; }
    void setNom(const QString &n)           { nom = n; }
    void setContact(const QString &c)       { contact = c; }
    void setTelephone(const QString &t)     { telephone = t; }
    void setEmail(const QString &e)         { email = e; }
    void setAdresse(const QString &a)       { adresse = a; }
    void setTypeProduit(const QString &tp)  { typeProduit = tp; }
    void setStatut(const QString &s)        { statut = s; }
    void setDateContrat(const QDate &d)     { dateContrat = d; }

    // ---------------- CRUD Fournisseur ----------------
    bool ajouter();
    QSqlQueryModel *afficher(const QString &recherche = QString(),
                             const QString &filtreType = QString(),
                             int tri = 0);
    bool modifier();
    bool supprimer(int id);
    bool chargerParId(int id);
    bool existe(int id);
    static int prochainId();
    QStringList controleSaisie(bool nouveau = true) const;
    QString derniereErreur() const { return m_derniereErreur; }

    // ---------------- Gestion dynamique des Types ----------------
    static QStringList typesDisponibles();
    static bool ajouterType(const QString &nouveauType, QString &erreur);
    static bool typeExiste(const QString &type);

    // ---------------- Système d'Évaluation & Étoiles ----------------
    static int genererIdEvaluation();
    static bool ajouterEvaluation(int idFournisseur, double note,
                                  const QString &commentaire, int idEval,
                                  QString &erreur);
    static double noteMoyenne(int idFournisseur);
    static int nombreEvaluations(int idFournisseur);
    static QList<EvaluationFournisseur> listeEvaluations(int idFournisseur);

    // ---------------- Leaderboard / Classement ----------------
    static QList<LeaderboardFournisseur> obtenirLeaderboard();

    // ---------------- Initialisation & migrations ----------------
    static void initialiserTables();

    // ---------------- Exports PDF & Excel ----------------
    static bool exporterPdf(const QString &chemin, const QString &recherche,
                            const QString &filtreType, int tri, QString &erreur);
    static bool exporterExcel(const QString &chemin, const QString &recherche,
                             const QString &filtreType, int tri, QString &erreur);

private:
    QString m_derniereErreur;
    static Fournisseur depuisRequete(const QSqlQuery &q);
};

#endif // FOURNISSEUR_H
