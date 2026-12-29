#ifndef RENDEZVOUS_H
#define RENDEZVOUS_H

#include <QColor>
#include <QDate>
#include <QList>
#include <QPixmap>
#include <QSqlQueryModel>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

/* Un employé proposé dans la liste déroulante du formulaire :
 * « id » est enregistré en base, « libelle » est le texte affiché à l'écran. */
struct EmployeChoixRdv
{
    int id = 0;
    QString libelle;          // ex. « E003 - Ben Ali Sami »
};

/* Une ligne de statistique : un libellé, son nombre de rendez-vous et sa part en %. */
struct LigneStatRdv
{
    QString libelle;
    int nombre = 0;
    int pourcentage = 0;
    QColor couleur;           // utilisée par le camembert
};

/* Résultat du traitement métier « statistiques des rendez-vous ».
 * Trois indicateurs : les jours les plus demandés, les heures les plus
 * demandées, et la répartition par motif. */
struct StatistiquesRendezvous
{
    int total = 0;
    QVector<LigneStatRdv> parJour;      // tri décroissant
    QVector<LigneStatRdv> parTranche;   // 09:00-11:00, 11:00-13:00, ...
    QVector<LigneStatRdv> parMotif;     // Consultation, Vaccination, Contrôle, Urgence
    QString jourLePlusDemande;
    QString trancheLaPlusDemandee;
    QString motifDominant;
};

/* Modèle d'affichage du tableau : met en forme l'ID (RDV001) et la date.
 * Colonnes : 0 ID | 1 Date | 2 Heure | 3 ID Animal | 4 Motif | 5 Statut | 6 Actions */

class RendezvousTableModel : public QSqlQueryModel
{
    Q_OBJECT
public:
    using QSqlQueryModel::QSqlQueryModel;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
};

//Classe (entité) : Rendezvous
class Rendezvous
{
private:

    int id = 0;
    QDate date;
    QString heure;
    QString statut;
    QString motif;
    int idAnimal = 0;
    int idEmploye = 0;
    QString nomAnimal;
    QString nomEmploye;           // rempli par charger() (jointure sur EMPLOYE), pour l'affichage
    mutable QString m_erreur;

    static QString messageSql(const QString &texteErreur);
    bool creneauOccupe() const;

public:
    // Constructeurs
    Rendezvous() {}
    Rendezvous(int, QDate, QString, QString, QString, int);

    //Destructeur
    ~Rendezvous();

    //Getters
    int getId() const { return id; }
    QDate getDate() const { return date; }
    QString getHeure() const { return heure; }
    QString getStatut() const { return statut; }
    QString getMotif() const { return motif; }
    int getIdAnimal() const { return idAnimal; }
    int getIdEmploye() const { return idEmploye; }
    QString getNomAnimal() const { return nomAnimal; }
    QString getNomEmploye() const { return nomEmploye; }        // rempli par charger()

    // ---- Setters ----
    void setId(int id) { this->id = id; }
    void setDate(QDate date) { this->date = date; }
    void setHeure(QString heure) { this->heure = heure; }
    void setStatut(QString statut) { this->statut = statut; }
    void setMotif(QString motif) { this->motif = motif; }
    void setIdAnimal(int idAnimal) { this->idAnimal = idAnimal; }
    void setIdEmploye(int idEmploye) { this->idEmploye = idEmploye; }

    //CRUD
    bool ajouter();                      // Create
    bool modifier();                     // Update
    bool supprimer(int);                 // Delete
    QSqlQueryModel *afficher() const;    // Read (liste)
    bool charger(int);                   // Read (un seul rendez-vous)

    //Métiers : recherche par ID et filtre de statut et tri
    QSqlQueryModel *rechercher(const QString &recherche, const QString &statutFiltre, int tri) const;

    //Contrôle de saisie (en C++)
    bool valider(bool creation);
    QString erreur() const { return m_erreur; }

    //Outils
    static int prochainId();
    static bool existe(int id);
    static bool animalExiste(int idAnimal);
    static QStringList motifsDisponibles();
    static QStringList statutsDisponibles();
    static QStringList criteresTri();                // libellés de la liste « Trier par »
    static QString formaterDate(const QDate &d);
    static QString formaterId(int id);               // 1 -> « RDV001 »

    // ---- Employé qui a pris le rendez-vous (clé étrangère IDEMPLOYE) ----
    static QList<EmployeChoixRdv> employesDisponibles();        // pour remplir la liste déroulante
    static bool employeExiste(int idEmploye);
    static QString formaterIdEmploye(int idEmploye);            // 3 -> « E003 »

    // ---- Métier : statistiques (jours, heures, motifs) ----
    static StatistiquesRendezvous statistiques();

    /* ==================================================================
     *  MÉTIER AVANCÉ : CALENDRIER DYNAMIQUE
     *
     *  Le calendrier n'est pas un affichage : c'est un outil de
     *  replanification. L'utilisateur attrape un rendez-vous et le dépose
     *  sur un autre jour ; l'application vérifie alors que le déplacement
     *  est licite avant de l'enregistrer.
     *
     *  Aucune nouvelle classe : les méthodes ne renvoient que des
     *  conteneurs Qt standard, et la fenêtre se contente d'afficher.
     * ================================================================== */
    // Un élément par rendez-vous du mois.
    // Clés : id, date, heure, statut, motif, animal, libelle
    static QVector<QVariantMap> calendrierDuMois(int annee, int mois);

    // « Novembre 2026 », sans dépendre de la langue de la session Oracle
    static QString libelleMois(int annee, int mois);
    static QStringList joursSemaine();           // Lun, Mar, ... Dim

    /* Déplace un rendez-vous vers un autre jour (l'heure ne change pas).
     * Renvoie false et renseigne erreur() si le déplacement est refusé :
     * date passée, rendez-vous clos, ou créneau déjà pris. */
    bool replanifier(int idRdv, const QDate &nouvelleDate);

    /* Vrai si ce rendez-vous peut être déplacé (ni annulé, ni terminé).
     * La fenêtre s'en sert pour interdire le glissement à la source. */
    static bool deplacable(const QString &statut);

    /* ==================================================================
     *  MÉTIER : CHANGEMENT DE STATUT DEPUIS LA CARTE ARDUINO
     *
     *  La carte ne décide de rien : elle compte les appuis sur son
     *  bouton et envoie leur nombre. Le statut obtenu dépend de ce
     *  nombre ET du motif du rendez-vous, car tous les motifs
     *  n'ouvrent pas les mêmes suites : une urgence ne repasse jamais
     *  « En attente ».
     * ================================================================== */
    // Statuts que le motif autorise, dans l'ordre où les clics les parcourent
    static QStringList statutsAutorises(const QString &motif);

    /* n clics -> le n-ième statut autorisé par ce motif (le comptage
     * reboucle au-delà du dernier). Chaîne vide si n <= 0. */
    static QString statutSelonClics(const QString &motif, int nbClics);

    /* Enregistre le nouveau statut. Refuse et renseigne erreur() si le
     * rendez-vous est déjà clos (terminé ou annulé). */
    bool changerStatut(int idRdv, const QString &nouveauStatut);
};

// =====================================================================
//  AFFICHAGE DES STATISTIQUES SOUS FORME DE FIGURES (module Rendez-vous)
//  Deux petits widgets dessinés à la main avec QPainter :
//   - BarresRdv    : classement en barres horizontales (jours, heures)
//   - CamembertRdv : répartition par motif (anneau + légende)
//  Pas de Q_OBJECT : ces widgets ne font que dessiner.
// =====================================================================

class BarresRdv : public QWidget
{
public:
    explicit BarresRdv(QWidget *parent = nullptr);

    void definirDonnees(const QVector<LigneStatRdv> &lignes);
    QPixmap image(const QSize &taille) const;     // pour l'export PDF

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void dessiner(QPainter &p, const QRect &zone) const;

    QVector<LigneStatRdv> m_lignes;
};

class CamembertRdv : public QWidget
{
public:
    explicit CamembertRdv(QWidget *parent = nullptr);

    void definirDonnees(const QVector<LigneStatRdv> &parts);
    QPixmap image(const QSize &taille) const;     // pour l'export PDF

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void dessiner(QPainter &p, const QRect &zone) const;
    int total() const;

    QVector<LigneStatRdv> m_parts;
};

#endif // RENDEZVOUS_H