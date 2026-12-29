#ifndef COMMANDE_H
#define COMMANDE_H

#include <QColor>
#include <QDate>
#include <QMap>
#include <QSize>
#include <QVariantMap>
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

/* Fournisseur retrouvé à partir du nom saisi dans le formulaire.
 * id vaut 0 quand la saisie ne désigne pas un seul fournisseur. */
struct FournisseurTrouve
{
    int id = 0;
    QString nom;              // nom complet tel qu'il est enregistré en base
    QString typeProduit;      // catégorie vendue : Alimentation | Médicament | Équipement
};

/* Un produit proposé dans la liste déroulante « Produit » du formulaire.
 *
 * La liste vient du CATALOGUE du fournisseur (table PRODUIT_FOURNISSEUR) et non
 * du stock : c'est le fournisseur qui décide de ce qu'il vend et à quel prix.
 *
 * Deux prix, à ne surtout pas confondre :
 *   prixAchat : prix de gros du fournisseur, ce que la clinique PAIE.
 *               C'est lui, et lui seul, qui part dans LIGNE_CMD.PRIXUNITAIRE.
 *   prixVente : STOCK.PRIXUNITAIRE, ce que la clinique FAIT PAYER au client.
 *               Indicatif seulement : une commande ne l'utilise jamais. */
struct ProduitChoix
{
    int id = 0;               // IDPRODUIT : le produit, dans STOCK comme dans la ligne
    int idCatalogue = 0;      // PRODUIT_FOURNISSEUR.IDPRODFOURN : la ligne du catalogue
    QString libelle;          // ex. « P003 - Vaccin CHPP »
    QString libelleAvecPrix;  // ex. « P003 - Vaccin CHPP — 32.400 TND »
    QString nom;              // nom seul, pour l'affichage des détails
    QString categorie;        // Alimentation | Médicament | Équipement
    double prixAchat = 0.0;   // prix de gros : celui de la commande
    double prixVente = 0.0;   // prix de vente au client : indicatif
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

    /* ---- Ligne de commande (table LIGNE_CMD) ----
     * Une commande = une ligne : le produit commandé, sa quantité et son prix.
     * Le prix est une PHOTOGRAPHIE du prix du produit au moment de la commande :
     * il est recopié depuis STOCK à l'enregistrement, puis ne bouge plus. C'est ce
     * qui permet de rééditer le PDF d'une vieille commande avec le bon montant,
     * même si le produit a changé de prix depuis. */
    int idProduit = 0;            // LIGNE_CMD.IDPRODUIT
    double prixUnitaire = 0.0;    // LIGNE_CMD.PRIXUNITAIRE : PRIX D'ACHAT, pas le prix de vente
    double prixTotal = 0.0;       // LIGNE_CMD.PRIXTOTAL : colonne virtuelle, calculée par Oracle
    QString nomProduit;           // rempli par charger() (jointure sur STOCK), pour l'affichage

    mutable QString m_erreur;

    // ---- Méthodes internes (réservées à la classe) ----
    static QString messageSql(const QString &texteErreur);
    /* Retrouve le fournisseur à partir du nom saisi : correspondance exacte d'abord,
     * puis début de nom lorsqu'il ne désigne qu'un seul fournisseur
     * (« PharmaVet » -> « PharmaVet Tunisie »). « nbTrouves » vaut 0, 1, ou le
     * nombre de fournisseurs correspondants quand la saisie est ambiguë. */
    static FournisseurTrouve chercherFournisseur(const QString &nom, int &nbTrouves);
    // Écrit (ou réécrit) la ligne LIGNE_CMD de cette commande
    bool enregistrerLigne();
    // MONTANTTOTAL = SUM(PRIXTOTAL) des lignes de la commande
    static bool majMontantTotal(int idCommande);

    /* ==============================================================
     *  MÉTIER AVANCÉ : PRÉDICTION — calcul interne
     *  Ces méthodes ne servent qu'au métier public déclaré plus bas :
     *  la fenêtre n'en appelle aucune.
     * ============================================================== */
    static QDate debutPeriode(int nbMois);        // 1er jour du mois, nbMois en arrière
    // Une ligne par commande. Clés : id, idFournisseur, fournisseur, statut,
    // dateCommande, dateLivraison, montant, quantite
    static QVector<QVariantMap> historique(int nbMois);

    // --- k plus proches voisins ---
    static int nombreVoisins();                   // la valeur de k
    /* Distance entre la commande à venir et une commande passée.
     * Chaque axe a son poids ; un poids à 0 retire l'axe du calcul.
     * C'est ainsi qu'on n'utilise JAMAIS la grandeur que l'on cherche à
     * prédire pour choisir les voisins : ce serait circulaire. */
    static double distanceCommande(const QVariantMap &ligne,
                                   int idFournisseur, int quantite,
                                   int delaiJours, const QDate &date,
                                   double poidsFournisseur, double poidsQuantite,
                                   double poidsMois, double poidsDelai);
    /* Tri des voisins, commun aux deux recherches : seuls les poids et les
     * conditions d'exclusion changent d'un appel à l'autre. */
    static QVector<QVariantMap> voisinsTries(const QVector<QVariantMap> &lignes,
                                             int idFournisseur, int quantite,
                                             int delaiJours, const QDate &date,
                                             int k, bool exigerQuantite, bool exigerDelai,
                                             double poidsFournisseur, double poidsQuantite,
                                             double poidsMois, double poidsDelai);

    // --- Régression logistique ---
    static double sigmoide(double x);
    static QVector<double> variablesCommande(const QVariantMap &ligne,
                                             const QMap<int, QVariantMap> &profils);
    static QMap<int, QVariantMap> profilsFournisseurs(const QVector<QVariantMap> &lignes);

    // --- Attributs appris (et non écrits à la main) ---
    QVector<double> m_coefficients;       // poids de la régression logistique (biais en 0)
    bool m_modeleEntraine = false;        // le modèle a-t-il pu apprendre ?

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
    // ---- Ligne de commande ----
    int getIdProduit() const { return idProduit; }
    double getPrixUnitaire() const { return prixUnitaire; }      // prix d'achat de la ligne
    double getPrixTotal() const { return prixTotal; }            // quantité × prix d'achat
    QString getNomProduit() const { return nomProduit; }         // rempli par charger()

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
    void setIdProduit(int p) { this->idProduit = p; }
    void setPrixUnitaire(double p) { this->prixUnitaire = p; }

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

    /* ==================================================================
     *  LIGNE DE COMMANDE : le produit commandé et son prix (table LIGNE_CMD)
     *
     *  Commander, c'est ACHETER au fournisseur. Le prix d'une ligne est donc le
     *  prix de gros que ce fournisseur pratique pour ce produit, lu dans son
     *  catalogue (PRODUIT_FOURNISSEUR), et non le prix auquel la clinique revend
     *  ensuite le produit au client (STOCK.PRIXUNITAIRE).
     *
     *  Le même produit peut être proposé par plusieurs fournisseurs à des prix
     *  différents : le prix appartient au couple (fournisseur, produit).
     *
     *  STOCK et PRODUIT_FOURNISSEUR appartiennent aux autres modules :
     *  on les lit, on ne les modifie jamais.
     * ================================================================== */
    // Catégorie vendue par le fournisseur ; chaîne vide si le fournisseur est inconnu
    static QString typeProduitFournisseur(const QString &nomFournisseur);
    // Noms des fournisseurs, pour la complétion du champ de saisie
    static QStringList nomsFournisseurs();
    /* Catalogue du fournisseur : ce qu'il vend, et à quel prix de gros.
     * Liste vide si le nom ne désigne pas un fournisseur, ou s'il n'a rien au catalogue. */
    static QList<ProduitChoix> produitsDuFournisseur(const QString &nomFournisseur);
    /* Prix de gros pratiqué par ce fournisseur pour ce produit.
     * -1 signifie « ce produit n'est pas au catalogue de ce fournisseur ». */
    static double prixAchatFournisseur(int idFournisseur, int idProduit);
    static QString nomProduitStock(int idProduit);               // libellé seul, vide si inconnu
    static QString formaterIdProduit(int idProduit);             // 3 -> « P003 »

    /* ==================================================================
     *  ARDUINO : l'écran LCD du module Commandes (HD44780, 16 x 2)
     *
     *  L'écran n'appartient à la page Commandes que tant qu'elle est ouverte :
     *    - à l'ouverture, il affiche le nombre total de commandes livrées,
     *      compté par la base de données ;
     *    - à chaque clic sur une commande LIVRÉE, il montre ses informations,
     *      deux par page, trois secondes par page, puis revient au total ;
     *    - en quittant la page, il repasse la main aux autres modules.
     *
     *  L'afficheur ne connaît ni les accents ni les lignes de plus de seize
     *  caractères : les lignes sont donc préparées ici, où elles peuvent être
     *  vérifiées, et le programme de la carte n'a plus qu'à les afficher.
     * ================================================================== */
    static int nombreLivrees();                        // -1 si la requête échoue
    static QString ligneLcd(const QString &texte);     // sans accent ni « ; », 16 caractères max
    static QString messageArduinoTotal();              // « CMD;TOT;ligne1;ligne2 »
    // « CMD;DET;l1;…;l6 » ; chaîne vide si la commande n'existe pas ou n'est pas livrée
    static QString messageArduinoDetail(int idCommande);

    /* ==================================================================
     *  MÉTIER AVANCÉ : PRÉDICTION
     *
     *  Pour une commande qui n'existe pas encore, le programme annonce :
     *    - la quantité à commander et le délai habituel du fournisseur,
     *      par les k plus proches voisins ;
     *    - son risque d'annulation, par une régression logistique
     *      entraînée sur l'historique.
     *
     *  Les méthodes ne renvoient que des conteneurs Qt standard : aucune
     *  nouvelle classe, aucune nouvelle structure n'est créée.
     * ================================================================== */
    /* Clés renvoyées : suffisant, quantite, delai,
     *                  voisinsQuantite, voisinsDelai
     * quantite vaut -1 et delai vaut -1 quand l'historique ne suffit pas.
     * quantiteConnue <= 0 ou delaiJours < 0 : l'information n'est pas encore
     * saisie dans le formulaire, l'axe correspondant est simplement ignoré. */
    static QVariantMap predire(int idFournisseur, int quantiteConnue,
                               int delaiJours, const QDate &date);
    // Même prédiction, le fournisseur étant désigné par son nom (formulaire)
    static QVariantMap predire(const QString &nomFournisseur, int quantiteConnue,
                               int delaiJours, const QDate &date);

    /* Les k commandes passées les plus ressemblantes, pour justifier le chiffre.
     * Deux recherches distinctes, car les deux cibles n'ont pas la même
     * distance : on ne compare jamais sur ce que l'on prédit. */
    static QVector<QVariantMap> voisinsPourQuantite(int idFournisseur, int delaiJours,
                                                    const QDate &date, int k = 5);
    static QVector<QVariantMap> voisinsPourDelai(int idFournisseur, int quantite,
                                                 const QDate &date, int k = 5);

    static double erreurPredictionQuantite();  // validation « laisser-un-de-côté », en %

    bool entrainerModele();                    // apprend les coefficients sur l'historique
    bool modeleEntraine() const { return m_modeleEntraine; }
    // Probabilité d'annulation, en % ; -1 si le modèle n'a pas pu apprendre
    double risqueAnnulation(int idFournisseur, int quantite, int delaiJours, const QDate &date);
    double risqueAnnulation(const QString &nomFournisseur, int quantite,
                            int delaiJours, const QDate &date);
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