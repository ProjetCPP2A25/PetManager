#ifndef COMMANDE_H
#define COMMANDE_H

#include <QColor>
#include <QDate>
#include <QList>
#include <QMap>
#include <QPixmap>
#include <QSqlQueryModel>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

/* Un employé proposé dans la liste déroulante du formulaire :
 * « id » est enregistré en base, « libelle » est le texte affiché à l'écran. */
struct EmployeChoix
{
    int id = 0;
    QString libelle;          // ex. « E003 - Ben Ali Sami »
};

/* Un mois de l'histogramme de fréquence : « 11/2026 » -> 4 commandes. */
struct MoisCommande
{
    QString libelle;          // ex. « 11/2026 »
    int nombre = 0;
};

/* Résultat du traitement métier « statistiques des commandes ».
 * Deux indicateurs : la répartition par statut et la fréquence des commandes. */
struct StatistiquesCommande
{
    int total = 0;                      // nombre total de commandes
    double montantTotal = 0.0;          // somme des montants (TND)

    // ---- Statut ----
    QMap<QString, int> parStatut;       // « Livrée » -> 6
    QString statutDominant;             // statut le plus fréquent
    int nbStatutDominant = 0;

    // ---- Fréquence ----
    QDate premiere, derniere;           // période couverte par les commandes
    int nbMois = 0;                     // nombre de mois couverts (1 minimum)
    double parMois = 0.0;               // moyenne de commandes par mois
    QString moisLePlusActif;            // ex. « 11/2026 »
    int nbMoisLePlusActif = 0;
    QVector<MoisCommande> parMoisDetail;   // mois par mois, dans l'ordre : pour l'histogramme

    int nombre(const QString &statut) const { return parStatut.value(statut, 0); }
    int pourcentage(const QString &statut) const            // part du statut, en %
    { return total > 0 ? qRound(100.0 * nombre(statut) / total) : 0; }
};

// =====================================================================
//  MODÈLE : classe Commande (entité) + modèle d'affichage du tableau
// =====================================================================

/* Modèle d'affichage (lecture seule) : met en forme l'ID (C001) et les dates.
 * Colonnes : 0 ID | 1 Date commande | 2 Date livraison | 3 Statut | 4 Actions */
class CommandeTableModel : public QSqlQueryModel
{
    Q_OBJECT
public:
    using QSqlQueryModel::QSqlQueryModel;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
};

/* Classe purement C++ : entité COMMANDE (couche MODÈLE).
 * Elle contient les attributs et toutes les méthodes de la commande.
 * La fenêtre (GPetManager) n'a qu'à appeler ces méthodes, par l'instance « c ». */
class Commande
{
private:
    // ---- Attributs (privés : on y accède par les getters / setters) ----
    int id = 0;
    QDate dateCommande;
    QDate dateLivraison;          // facultative (date invalide = NULL en base)
    QString statut;
    double montantTotal = 0;      // 0 = non défini
    int idFournisseur = 0;
    int idEmploye = 0;            // employé qui a passé la commande (obligatoire à la saisie)
    int quantite = 0;
    QString nomFournisseur;       // saisi par l'utilisateur ; converti en idFournisseur
    QString nomEmploye;           // rempli par charger() (jointure sur EMPLOYE), pour l'affichage
    mutable QString m_erreur;

    // ---- Méthode interne (réservée à la classe) ----
    static QString messageSql(const QString &texteErreur);

public:
    // ---- Constructeurs ----
    Commande() {}
    Commande(int, QDate, QDate, QString, QString, int);
    // ---- Destructeur ----
    ~Commande();

    // ---- Getters ----
    int getId() const { return id; }
    QDate getDateCommande() const { return dateCommande; }
    QDate getDateLivraison() const { return dateLivraison; }
    QString getStatut() const { return statut; }
    double getMontantTotal() const { return montantTotal; }
    int getIdFournisseur() const { return idFournisseur; }
    int getIdEmploye() const { return idEmploye; }
    int getQuantite() const { return quantite; }
    QString getNomFournisseur() const { return nomFournisseur; }
    QString getNomEmploye() const { return nomEmploye; }         // rempli par charger()

    // ---- Setters ----
    void setId(int id) { this->id = id; }
    void setDateCommande(QDate d) { this->dateCommande = d; }
    void setDateLivraison(QDate d) { this->dateLivraison = d; }
    void setStatut(QString s) { this->statut = s; }
    void setMontantTotal(double m) { this->montantTotal = m; }
    void setIdFournisseur(int f) { this->idFournisseur = f; }
    void setIdEmploye(int e) { this->idEmploye = e; }
    void setQuantite(int q) { this->quantite = q; }
    void setNomFournisseur(QString n) { this->nomFournisseur = n; }

    // ---- Fonctionnalités de base relatives à l'entité Commande (CRUD) ----
    bool ajouter();                 // Create
    bool modifier();                // Update
    bool supprimer(int);            // Delete
    QSqlQueryModel *afficher() const;   // Read (liste) - l'appelant détruit le modèle
    bool charger(int);              // Read (une seule commande) : remplit l'objet courant

    // ---- Métiers : recherche par ID, filtre de statut et tri ----
    QSqlQueryModel *rechercher(const QString &recherche, const QString &statutFiltre, int tri) const;

    // ---- Contrôle de saisie (en C++) ----
    bool valider(bool creation);
    QString erreur() const { return m_erreur; }   // dernier message d'erreur

    // ---- Outils ----
    static int prochainId();
    static bool existe(int id);
    static QStringList statutsDisponibles();
    static QStringList criteresTri();              // libellés de la liste « Trier par »
    static QString formaterDate(const QDate &d);
    static QString formaterId(int id);                           // 1 -> « C001 »

    // ---- Métier : statistiques (répartition par statut + fréquence) ----
    static StatistiquesCommande statistiques();

    // ---- Employé qui a passé la commande (clé étrangère IDEMPLOYE) ----
    static QList<EmployeChoix> employesDisponibles();            // pour remplir la liste déroulante
    static bool employeExiste(int idEmploye);
    static QString formaterIdEmploye(int idEmploye);             // 3 -> « E003 »

};

// =====================================================================
//  AFFICHAGE DES STATISTIQUES SOUS FORME DE FIGURES (module Commandes)
//  Deux petits widgets dessinés à la main avec QPainter :
//   - CamembertCommande   : part de chaque statut (anneau + légende)
//   - HistogrammeCommande : nombre de commandes par mois (barres)
//  Pas de Q_OBJECT : ces widgets ne font que dessiner, ils n'ont ni
//  signal ni slot, donc aucun passage par moc n'est nécessaire.
// =====================================================================

/* Une part du camembert : un statut, son nombre de commandes, sa couleur. */
struct PartCamembert
{
    QString libelle;
    int valeur = 0;
    QColor couleur;
};

class CamembertCommande : public QWidget
{
public:
    explicit CamembertCommande(QWidget *parent = nullptr);

    void definirDonnees(const QVector<PartCamembert> &parts);
    QPixmap image(const QSize &taille) const;     // pour l'export PDF

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void dessiner(QPainter &p, const QRect &zone) const;
    int total() const;

    QVector<PartCamembert> m_parts;
};

class HistogrammeCommande : public QWidget
{
public:
    explicit HistogrammeCommande(QWidget *parent = nullptr);

    void definirDonnees(const QVector<MoisCommande> &mois);
    QPixmap image(const QSize &taille) const;     // pour l'export PDF

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void dessiner(QPainter &p, const QRect &zone) const;

    QVector<MoisCommande> m_mois;
};

#endif // COMMANDE_H