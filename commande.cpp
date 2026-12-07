#include "commande.h"

#include <QFont>
#include <QPainter>
#include <QPaintEvent>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QtMath>

#include <algorithm>

/* ##################################################################
 *  PARTIE 1 : MODÈLE (classe purement C++ : entité COMMANDE)
 *  Toutes les requêtes SQL sont ici ; aucune requête dans l'interface.
 * ################################################################## */

/* ==================================================================
 *  CommandeTableModel : mise en forme de l'affichage
 * ================================================================== */
QVariant CommandeTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    if (role == Qt::DisplayRole) {
        const QVariant brut = QSqlQueryModel::data(index, role);
        switch (index.column()) {
        case 0:
            return Commande::formaterId(brut.toInt());
        case 1:
            return Commande::formaterDate(brut.toDate());
        case 2:
            return brut.toDate().isValid() ? Commande::formaterDate(brut.toDate()) : QString("—");
        case 4:
            return QVariant();                    // colonne « Actions » : dessinée par un delegate
        default:
            break;
        }
    }
    return QSqlQueryModel::data(index, role);
}

/* ==================================================================
 *  Commande
 * ================================================================== */
// Constructeur avec paramètres
Commande::Commande(int id, QDate dateCommande, QDate dateLivraison, QString statut,
                   QString nomFournisseur, int quantite)
{
    this->id = id;
    this->dateCommande = dateCommande;
    this->dateLivraison = dateLivraison;
    this->statut = statut;
    this->nomFournisseur = nomFournisseur;
    this->quantite = quantite;
}

// Destructeur : aucune ressource dynamique à libérer (la connexion BD est gérée par le Singleton Connexion)
Commande::~Commande() {}

QStringList Commande::statutsDisponibles()
{
    return {"Commandée", "Livrée", "Annulée"};
}

// L'ordre doit correspondre au tableau ORDRES de rechercher()
QStringList Commande::criteresTri()
{
    return {"Aucun tri", "Livraison la plus proche", "Livraison la plus lointaine", "Commande la plus récente"};
}

QString Commande::formaterId(int id)
{
    return QString("C%1").arg(id, 3, 10, QChar('0'));
}

QString Commande::formaterDate(const QDate &d)
{
    return d.toString("dd/MM/yyyy");
}

// Traduit les erreurs Oracle courantes en messages compréhensibles
QString Commande::messageSql(const QString &texteErreur)
{
    if (texteErreur.contains("ORA-00001"))
        return "Une commande avec cet identifiant existe déjà.";
    if (texteErreur.contains("ORA-02291"))
        return "Le fournisseur ou le produit choisi n'existe pas dans la base.";
    if (texteErreur.contains("ORA-00942"))
        return "Table introuvable : vérifiez que les tables COMMANDE, LIGNE_CMD, STOCK et "
               "PRODUIT_FOURNISSEUR existent bien dans la base (scripts sql/1 et sql/2).";
    if (texteErreur.contains("ORA-02290"))
        return "Une valeur saisie ne respecte pas les contraintes de la base (statut, dates ou quantité).";
    if (texteErreur.contains("ORA-01400"))
        return "La base exige encore un employé : exécutez sql/commande_modifications.sql "
               "(IDEMPLOYE doit accepter NULL).";
    if (texteErreur.contains("ORA-00904"))
        return "Colonne introuvable (QUANTITE ?) : exécutez sql/commande_modifications.sql.";
    return "Erreur base de données : " + texteErreur;
}

/* ------------------------------------------------------------------
 *  Contrôle de saisie
 * ------------------------------------------------------------------ */
bool Commande::valider(bool creation)
{
    m_erreur.clear();

    if (!dateCommande.isValid()) {
        m_erreur = "La date de commande est invalide (format jj/mm/aaaa).";
        return false;
    }
    if (dateLivraison.isValid() && dateLivraison < dateCommande) {
        m_erreur = "La date de livraison ne peut pas être avant la date de commande.";
        return false;
    }

    if (nomFournisseur.trimmed().isEmpty()) {
        m_erreur = "Le nom du fournisseur est obligatoire.";
        return false;
    }
    if (quantite <= 0) {
        m_erreur = "La quantité doit être un nombre entier positif.";
        return false;
    }
    if (statut.isEmpty())
        statut = "Commandée";
    if (!statutsDisponibles().contains(statut)) {
        m_erreur = "Le statut est invalide.";
        return false;
    }

    /* Le fournisseur est saisi par son nom : on retrouve son identifiant (clé étrangère).
     * Un début de nom suffit tant qu'il ne désigne qu'un seul fournisseur, afin que
     * « PharmaVet » soit accepté pour « PharmaVet Tunisie ». */
    int nbFournisseurs = 0;
    const FournisseurTrouve fournisseur = chercherFournisseur(nomFournisseur, nbFournisseurs);
    if (nbFournisseurs == 0) {
        m_erreur = QString("Aucun fournisseur nommé « %1 » dans la base. "
                           "Ajoutez-le d'abord (module Fournisseurs).").arg(nomFournisseur.trimmed());
        return false;
    }
    if (nbFournisseurs > 1) {
        m_erreur = QString("Plusieurs fournisseurs correspondent à « %1 » : "
                           "complétez le nom.").arg(nomFournisseur.trimmed());
        return false;
    }
    idFournisseur = fournisseur.id;
    nomFournisseur = fournisseur.nom;      // on enregistre le nom complet de la base

    /* ---- Ligne de commande : le produit et son prix d'achat ----
     * Le produit est choisi dans le catalogue du fournisseur. On revérifie ici
     * qu'il y figure toujours : on ne peut pas acheter à quelqu'un un produit
     * qu'il ne vend pas. Le prix retenu est son PRIX DE GROS, jamais le prix de
     * vente au client (STOCK.PRIXUNITAIRE). */
    if (idProduit <= 0) {
        m_erreur = "Veuillez choisir un produit.";
        return false;
    }
    const double prixCatalogue = prixAchatFournisseur(idFournisseur, idProduit);
    if (prixCatalogue < 0.0) {
        m_erreur = QString("Le produit %1 ne figure pas au catalogue de « %2 ». "
                           "Choisissez un produit proposé par ce fournisseur.")
                       .arg(formaterIdProduit(idProduit), fournisseur.nom);
        return false;
    }
    /* À la création, le prix de la ligne est le prix de gros actuel.
     * À la modification, on conserve le prix déjà enregistré tant que le produit
     * ne change pas : une commande garde le prix auquel elle a été passée, même
     * si le fournisseur a revu son tarif depuis. */
    if (creation) {
        prixUnitaire = prixCatalogue;
    } else {
        QSqlQuery ancienne;
        ancienne.prepare("SELECT PRIXUNITAIRE FROM LIGNE_CMD "
                         "WHERE IDCOMMANDE = :cmd AND IDPRODUIT = :produit");
        ancienne.bindValue(":cmd", id);
        ancienne.bindValue(":produit", idProduit);
        prixUnitaire = (ancienne.exec() && ancienne.next()) ? ancienne.value(0).toDouble()
                                                            : prixCatalogue;
    }
    if (prixUnitaire <= 0.0) {
        m_erreur = QString("Le prix d'achat du produit %1 chez « %2 » est nul : "
                           "corrigez le catalogue du fournisseur.")
                       .arg(formaterIdProduit(idProduit), fournisseur.nom);
        return false;
    }
    prixTotal = quantite * prixUnitaire;

    // L'employé qui passe la commande est obligatoire
    if (idEmploye <= 0) {
        m_erreur = "Veuillez choisir un employé.";
        return false;
    }
    if (!employeExiste(idEmploye)) {
        m_erreur = QString("L'employé %1 n'existe pas dans la base.").arg(formaterIdEmploye(idEmploye));
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------
 *  MÉTIER : statistiques des commandes
 *  1) répartition par statut  2) fréquence (commandes par mois)
 *  Les regroupements sont faits par Oracle (GROUP BY), pas en C++.
 * ------------------------------------------------------------------ */
StatistiquesCommande Commande::statistiques()
{
    StatistiquesCommande s;

    // --- 1) Répartition par statut + totaux ---
    QSqlQuery q;
    if (q.exec("SELECT STATUT, COUNT(*), NVL(SUM(MONTANTTOTAL), 0) FROM COMMANDE GROUP BY STATUT")) {
        while (q.next()) {
            const QString statut = q.value(0).toString();
            const int nb = q.value(1).toInt();
            s.parStatut[statut] = nb;
            s.total += nb;
            s.montantTotal += q.value(2).toDouble();
            if (nb > s.nbStatutDominant) {          // statut le plus fréquent
                s.nbStatutDominant = nb;
                s.statutDominant = statut;
            }
        }
    }
    if (s.total == 0)
        return s;                                   // aucune commande : rien à calculer

    // --- 2) Période couverte ---
    if (q.exec("SELECT MIN(DATECOMMANDE), MAX(DATECOMMANDE) FROM COMMANDE") && q.next()) {
        s.premiere = q.value(0).toDate();
        s.derniere = q.value(1).toDate();
    }

    // --- 3) Fréquence : nombre de commandes par mois ---
    if (q.exec("SELECT TO_CHAR(DATECOMMANDE, 'MM/YYYY'), COUNT(*) FROM COMMANDE "
               "GROUP BY TO_CHAR(DATECOMMANDE, 'MM/YYYY') ORDER BY COUNT(*) DESC")) {
        if (q.next()) {                             // la première ligne est le mois le plus actif
            s.moisLePlusActif = q.value(0).toString();
            s.nbMoisLePlusActif = q.value(1).toInt();
        }
    }

    // Les mêmes chiffres, mais dans l'ordre chronologique : ils servent à dessiner l'histogramme
    if (q.exec("SELECT TO_CHAR(DATECOMMANDE, 'MM/YYYY'), COUNT(*) FROM COMMANDE "
               "GROUP BY TO_CHAR(DATECOMMANDE, 'MM/YYYY') "
               "ORDER BY MIN(DATECOMMANDE)")) {
        while (q.next()) {
            MoisCommande m;
            m.libelle = q.value(0).toString();
            m.nombre = q.value(1).toInt();
            s.parMoisDetail.append(m);
        }
    }

    // Nombre de mois entre la première et la dernière commande (1 minimum)
    if (s.premiere.isValid() && s.derniere.isValid()) {
        s.nbMois = (s.derniere.year() - s.premiere.year()) * 12
                   + s.derniere.month() - s.premiere.month() + 1;
    }
    s.nbMois = qMax(1, s.nbMois);
    s.parMois = double(s.total) / s.nbMois;
    return s;
}

/* ------------------------------------------------------------------
 *  Employé qui a passé la commande
 * ------------------------------------------------------------------ */
QString Commande::formaterIdEmploye(int idEmploye)
{
    return idEmploye > 0 ? QString("E%1").arg(idEmploye, 3, 10, QChar('0')) : QString("—");
}

QList<EmployeChoix> Commande::employesDisponibles()
{
    QList<EmployeChoix> liste;
    QSqlQuery q;
    if (!q.exec("SELECT IDEMPLOYE, NOM, PRENOM FROM EMPLOYE ORDER BY NOM, PRENOM"))
        return liste;                                  // table vide ou absente : liste vide

    while (q.next()) {
        EmployeChoix e;
        e.id = q.value(0).toInt();
        const QString nom = q.value(1).toString().trimmed();
        const QString prenom = q.value(2).toString().trimmed();
        e.libelle = QString("%1 - %2 %3").arg(formaterIdEmploye(e.id), nom, prenom).trimmed();
        liste.append(e);
    }
    return liste;
}

bool Commande::employeExiste(int idEmploye)
{
    if (idEmploye <= 0)
        return false;
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM EMPLOYE WHERE IDEMPLOYE = :id");
    q.bindValue(":id", idEmploye);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

/* ------------------------------------------------------------------
 *  LIGNE DE COMMANDE : le produit commandé (table LIGNE_CMD)
 *
 *  Le produit vient de la table STOCK, qui appartient au module Stock :
 *  elle est lue, jamais modifiée. Le lien avec le fournisseur se fait par
 *  la catégorie : FOURNISSEUR.TYPEPRODUIT == STOCK.CATEGORIE (les deux
 *  utilisent les mêmes libellés : Alimentation, Médicament, Équipement).
 * ------------------------------------------------------------------ */
QString Commande::formaterIdProduit(int idProduit)
{
    return idProduit > 0 ? QString("P%1").arg(idProduit, 3, 10, QChar('0')) : QString("—");
}

/* Colonnes attendues :
 * 0 IDPRODUIT | 1 NOM | 2 CATEGORIE | 3 PRIXACHAT | 4 PRIXUNITAIRE (vente) | 5 IDPRODFOURN */
static ProduitChoix produitDepuisRequete(const QSqlQuery &q)
{
    ProduitChoix p;
    p.id = q.value(0).toInt();
    p.nom = q.value(1).toString().trimmed();
    p.categorie = q.value(2).toString().trimmed();
    p.prixAchat = q.value(3).toDouble();
    p.prixVente = q.value(4).toDouble();
    p.idCatalogue = q.value(5).toInt();
    p.libelle = QString("%1 - %2").arg(Commande::formaterIdProduit(p.id), p.nom);
    // Le prix de gros est affiché dans la liste : l'utilisateur choisit en connaissance de cause
    p.libelleAvecPrix = QString("%1 — %2 TND").arg(p.libelle, QString::number(p.prixAchat, 'f', 3));
    return p;
}

/* Retrouve le fournisseur à partir de ce que l'utilisateur a tapé.
 * Deux essais : le nom exact, puis le début du nom. Le deuxième essai n'est retenu
 * que s'il ne désigne qu'un seul fournisseur — sinon on ne devine pas. C'est ce qui
 * permet à la liste des produits de se remplir avant que le nom soit tapé en entier. */
FournisseurTrouve Commande::chercherFournisseur(const QString &nom, int &nbTrouves)
{
    FournisseurTrouve f;
    nbTrouves = 0;

    const QString saisi = nom.trimmed();
    if (saisi.isEmpty())
        return f;

    // --- 1) Nom exact ---
    QSqlQuery q;
    q.prepare("SELECT IDFOURNISSEUR, NOM, TYPEPRODUIT FROM FOURNISSEUR "
              "WHERE UPPER(NOM) = UPPER(:nom)");
    q.bindValue(":nom", saisi);
    if (q.exec()) {
        while (q.next()) {
            ++nbTrouves;
            if (nbTrouves == 1) {
                f.id = q.value(0).toInt();
                f.nom = q.value(1).toString().trimmed();
                f.typeProduit = q.value(2).toString().trimmed();
            }
        }
    }
    if (nbTrouves == 1)
        return f;
    if (nbTrouves > 1)
        return FournisseurTrouve();              // homonymes : l'appelant lit nbTrouves

    // --- 2) Début de nom ---
    // Les caractères spéciaux du LIKE sont neutralisés : « 100% » ne doit pas tout remonter
    QString motif = saisi;
    motif.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");

    QSqlQuery q2;
    q2.prepare("SELECT IDFOURNISSEUR, NOM, TYPEPRODUIT FROM FOURNISSEUR "
               "WHERE UPPER(NOM) LIKE UPPER(:debut) || '%' ESCAPE '\\'");
    q2.bindValue(":debut", motif);
    if (q2.exec()) {
        while (q2.next()) {
            ++nbTrouves;
            if (nbTrouves == 1) {
                f.id = q2.value(0).toInt();
                f.nom = q2.value(1).toString().trimmed();
                f.typeProduit = q2.value(2).toString().trimmed();
            }
        }
    }
    return (nbTrouves == 1) ? f : FournisseurTrouve();
}

QString Commande::typeProduitFournisseur(const QString &nomFournisseur)
{
    int nbTrouves = 0;
    return chercherFournisseur(nomFournisseur, nbTrouves).typeProduit;
}

QStringList Commande::nomsFournisseurs()
{
    QStringList noms;
    QSqlQuery q;
    if (q.exec("SELECT NOM FROM FOURNISSEUR ORDER BY NOM"))
        while (q.next())
            noms << q.value(0).toString().trimmed();
    return noms;
}

/* Catalogue du fournisseur : la jointure PRODUIT_FOURNISSEUR -> STOCK donne d'un coup
 * ce que le fournisseur vend (son catalogue), à quel prix de gros (PRIXACHAT) et sous
 * quel nom (STOCK.NOM). Plus besoin de filtrer sur la catégorie : le catalogue EST
 * la liste de ce fournisseur. */
QList<ProduitChoix> Commande::produitsDuFournisseur(const QString &nomFournisseur)
{
    QList<ProduitChoix> liste;

    int nbTrouves = 0;
    const FournisseurTrouve f = chercherFournisseur(nomFournisseur, nbTrouves);
    if (f.id <= 0)
        return liste;                            // pas de fournisseur identifié : pas de liste

    QSqlQuery q;
    q.prepare("SELECT pf.IDPRODUIT, s.NOM, s.CATEGORIE, pf.PRIXACHAT, "
              "       NVL(s.PRIXUNITAIRE, 0), pf.IDPRODFOURN "
              "FROM   PRODUIT_FOURNISSEUR pf "
              "JOIN   STOCK s ON s.IDPRODUIT = pf.IDPRODUIT "
              "WHERE  pf.IDFOURNISSEUR = :idf "
              "ORDER  BY s.NOM");
    q.bindValue(":idf", f.id);
    if (q.exec()) {
        while (q.next())
            liste.append(produitDepuisRequete(q));
    }
    return liste;
}

/* Prix de gros pratiqué par CE fournisseur pour CE produit.
 * -1 veut dire « pas à son catalogue » : la commande sera refusée, car on ne peut
 * pas acheter à quelqu'un un produit qu'il ne vend pas. */
double Commande::prixAchatFournisseur(int idFournisseur, int idProduit)
{
    if (idFournisseur <= 0 || idProduit <= 0)
        return -1.0;
    QSqlQuery q;
    q.prepare("SELECT PRIXACHAT FROM PRODUIT_FOURNISSEUR "
              "WHERE IDFOURNISSEUR = :idf AND IDPRODUIT = :idp");
    q.bindValue(":idf", idFournisseur);
    q.bindValue(":idp", idProduit);
    if (!q.exec() || !q.next())
        return -1.0;
    return q.value(0).toDouble();
}

QString Commande::nomProduitStock(int idProduit)
{
    if (idProduit <= 0)
        return QString();
    QSqlQuery q;
    q.prepare("SELECT NOM FROM STOCK WHERE IDPRODUIT = :id");
    q.bindValue(":id", idProduit);
    if (!q.exec() || !q.next())
        return QString();
    return q.value(0).toString().trimmed();
}

/* ------------------------------------------------------------------
 *  ARDUINO : préparation des lignes de l'écran LCD
 *
 *  Tout le travail de mise en forme est fait ici plutôt que sur la carte :
 *  la mémoire d'un Arduino est comptée, et surtout ce code-ci est vérifiable.
 * ------------------------------------------------------------------ */

/* Rend un texte affichable sur un HD44780 : l'écran ne connaît que l'ASCII,
 * « Désinfectant » doit donc devenir « Desinfectant », sinon il affiche des
 * caractères japonais à la place des lettres accentuées. On décompose chaque
 * lettre accentuée (forme NFD : « é » devient « e » + accent) puis on jette
 * tout ce qui n'est pas ASCII. Le point-virgule part aussi : c'est le
 * séparateur du protocole. Enfin on coupe à seize caractères, la largeur
 * physique d'une ligne. */
QString Commande::ligneLcd(const QString &texte)
{
    QString sortie;
    const QString decompose = texte.normalized(QString::NormalizationForm_D);
    for (const QChar &c : decompose) {
        if (c == QChar(';') || c == QChar('\n') || c == QChar('\r'))
            sortie += QChar(' ');            // séparateur : remplacé, pas supprimé
        else if (c.unicode() < 128)
            sortie += c;
    }
    return sortie.simplified().left(16);
}

/* Coupe un texte en DEUX lignes de seize caractères, sans couper un mot quand
 * c'est possible. Les noms de produits dépassent souvent une ligne
 * (« Pipette antiparasitaire chat » fait vingt-huit caractères) : plutôt que de
 * les tronquer, on leur donne une page entière, soit trente-deux caractères. */
static QPair<QString, QString> couperEnDeuxLignes(const QString &texte)
{
    /* On applique le même nettoyage que ligneLcd, mais SANS couper à seize :
     * la coupure, ici, c'est justement ce qu'on cherche à placer intelligemment. */
    QString complet;
    const QString decompose = texte.normalized(QString::NormalizationForm_D);
    for (const QChar &c : decompose) {
        if (c == QChar(';') || c == QChar('\n') || c == QChar('\r'))
            complet += QChar(' ');
        else if (c.unicode() < 128)
            complet += c;
    }
    complet = complet.simplified();

    if (complet.size() <= 16)
        return qMakePair(complet, QString());

    // D'abord une coupure propre, sur le dernier espace avant la dix-septième colonne
    const int coupure = complet.lastIndexOf(QChar(' '), 16);
    if (coupure > 0) {
        const QString reste = complet.mid(coupure).trimmed();
        if (reste.size() <= 16)
            return qMakePair(complet.left(coupure).trimmed(), reste);
    }
    /* La coupure par mot ne tient pas sur deux lignes (« Pipette antiparasitaire
     * chat » : le deuxième morceau ferait vingt caractères). On coupe alors net à
     * seize : c'est moins joli, mais rien n'est perdu. */
    return qMakePair(complet.left(16), complet.mid(16).left(16));
}

// Nombre total de commandes livrées : c'est Oracle qui compte, pas le C++
int Commande::nombreLivrees()
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM COMMANDE WHERE STATUT = :statut");
    q.bindValue(":statut", QString::fromUtf8("Livrée"));
    if (!q.exec() || !q.next())
        return -1;
    return q.value(0).toInt();
}

QString Commande::messageArduinoTotal()
{
    const int livrees = nombreLivrees();
    if (livrees < 0)
        return QString();                   // base injoignable : on n'envoie rien
    return QString("CMD;TOT;%1;%2")
        .arg(ligneLcd("Module Commandes"),
             ligneLcd(QString("Livrees : %1").arg(livrees)));
}

/* Huit lignes, soit quatre pages de deux informations :
 *   page 1 : l'identifiant et son statut  |  la quantité commandée
 *   page 2 : le nom du produit, sur les deux lignes (jusqu'à 32 caractères)
 *   page 3 : la date de commande          |  la date de livraison
 *   page 4 : le prix unitaire d'achat     |  le montant payé au fournisseur
 *
 * Le produit occupe une page entière : les noms dépassent souvent seize
 * caractères et les tronquer donnerait « Pipette antipara ».
 *
 * Seule une commande LIVRÉE est envoyée : c'est le scénario validé. Pour toutes
 * les autres, la méthode renvoie une chaîne vide et l'écran ne bouge pas. */
QString Commande::messageArduinoDetail(int idCommande)
{
    Commande cmd;
    if (!cmd.charger(idCommande))
        return QString();
    if (cmd.getStatut() != QString::fromUtf8("Livrée"))
        return QString();

    const QPair<QString, QString> produit =
        couperEnDeuxLignes(cmd.getNomProduit().isEmpty() ? QString("Produit inconnu")
                                                         : cmd.getNomProduit());
    const QString livraison = cmd.getDateLivraison().isValid()
                                  ? formaterDate(cmd.getDateLivraison())
                                  : QString("--/--/----");

    return QString("CMD;DET;%1;%2;%3;%4;%5;%6;%7;%8")
        .arg(ligneLcd(QString("CMD %1 LIVREE").arg(formaterId(cmd.getId()))),
             ligneLcd(QString("Qte : %1").arg(cmd.getQuantite())),
             produit.first,
             produit.second,
             ligneLcd("Cmd : " + formaterDate(cmd.getDateCommande())),
             ligneLcd("Liv : " + livraison),
             ligneLcd(QString("PU : %1 TND").arg(cmd.getPrixUnitaire(), 0, 'f', 2)),
             ligneLcd(QString("Total : %1").arg(cmd.getPrixTotal(), 0, 'f', 2)));
}

/* Écrit la ligne de la commande. Une commande = une ligne : on efface l'ancienne
 * puis on écrit la nouvelle, ce qui rend la méthode utilisable aussi bien à
 * l'ajout qu'à la modification. */
bool Commande::enregistrerLigne()
{
    QSqlQuery suppression;
    suppression.prepare("DELETE FROM LIGNE_CMD WHERE IDCOMMANDE = :id");
    suppression.bindValue(":id", id);
    if (!suppression.exec()) {
        m_erreur = messageSql(suppression.lastError().text());
        return false;
    }

    /* PRIXTOTAL n'apparaît pas dans l'INSERT : c'est une colonne virtuelle,
     * Oracle la calcule seul et refuserait qu'on lui donne une valeur. */
    QSqlQuery q;
    q.prepare("INSERT INTO LIGNE_CMD (IDCOMMANDE, IDPRODUIT, QUANTITE, PRIXUNITAIRE) "
              "VALUES (:cmd, :produit, :quantite, :prix)");
    q.bindValue(":cmd", id);
    q.bindValue(":produit", idProduit);
    q.bindValue(":quantite", quantite);
    q.bindValue(":prix", prixUnitaire);
    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    return true;
}

/* Le montant total n'est plus saisi : il est CALCULÉ à partir des lignes.
 * C'est la base de données qui fait la somme (SUM) des PRIXTOTAL, pas le C++ —
 * et PRIXTOTAL est lui-même une colonne virtuelle calculée par Oracle. */
bool Commande::majMontantTotal(int idCommande)
{
    QSqlQuery q;
    q.prepare("UPDATE COMMANDE SET MONTANTTOTAL = "
              "       (SELECT NVL(SUM(l.PRIXTOTAL), 0) "
              "        FROM LIGNE_CMD l WHERE l.IDCOMMANDE = :idLigne) "
              "WHERE IDCOMMANDE = :idCmd");
    q.bindValue(":idLigne", idCommande);
    q.bindValue(":idCmd", idCommande);
    return q.exec();
}


/* ------------------------------------------------------------------
 *  CREATE
 * ------------------------------------------------------------------ */
int Commande::prochainId()
{
    QSqlQuery q;
    if (q.exec("SELECT COALESCE(MAX(IDCOMMANDE), 0) + 1 FROM COMMANDE") && q.next())
        return q.value(0).toInt();
    return 1;
}

bool Commande::existe(int id)
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM COMMANDE WHERE IDCOMMANDE = :id");
    q.bindValue(":id", id);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

bool Commande::ajouter()
{
    if (!valider(true))
        return false;

    if (id <= 0)
        id = prochainId();                 // l'ID est attribué automatiquement

    QSqlQuery q;
    q.prepare("INSERT INTO COMMANDE (IDCOMMANDE, DATECOMMANDE, DATELIVRAISON, STATUT, IDFOURNISSEUR, IDEMPLOYE, QUANTITE) "
              "VALUES (:id, :dc, :dl, :statut, :fournisseur, :employe, :quantite)");
    q.bindValue(":id", id);
    q.bindValue(":dc", dateCommande);
    q.bindValue(":dl", dateLivraison.isValid() ? QVariant(dateLivraison)
                                               : QVariant(QMetaType::fromType<QDate>()));   // NULL si vide
    q.bindValue(":statut", statut);
    q.bindValue(":fournisseur", idFournisseur);
    q.bindValue(":employe", idEmploye > 0 ? QVariant(idEmploye)
                                          : QVariant(QMetaType::fromType<int>()));           // NULL si aucun employé
    q.bindValue(":quantite", quantite);

    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }

    /* Ligne de commande : le produit et son prix. Si elle échoue, on retire la
     * commande que l'on vient de créer — on ne laisse pas une commande sans ligne. */
    if (!enregistrerLigne()) {
        QSqlQuery nettoyage;
        nettoyage.prepare("DELETE FROM COMMANDE WHERE IDCOMMANDE = :id");
        nettoyage.bindValue(":id", id);
        nettoyage.exec();
        return false;
    }
    majMontantTotal(id);                      // MONTANTTOTAL = quantité × prix unitaire
    montantTotal = quantite * prixUnitaire;   // l'objet reflète ce qui est en base
    return true;
}

/* ------------------------------------------------------------------
 *  UPDATE
 * ------------------------------------------------------------------ */
bool Commande::modifier()
{
    if (id <= 0) {
        m_erreur = "Aucune commande sélectionnée.";
        return false;
    }
    if (!valider(false))
        return false;

    QSqlQuery q;
    q.prepare("UPDATE COMMANDE SET DATECOMMANDE = :dc, DATELIVRAISON = :dl, STATUT = :statut, "
              "IDFOURNISSEUR = :fournisseur, IDEMPLOYE = :employe, QUANTITE = :quantite "
              "WHERE IDCOMMANDE = :id");
    q.bindValue(":dc", dateCommande);
    q.bindValue(":dl", dateLivraison.isValid() ? QVariant(dateLivraison)
                                               : QVariant(QMetaType::fromType<QDate>()));
    q.bindValue(":statut", statut);
    q.bindValue(":fournisseur", idFournisseur);
    q.bindValue(":employe", idEmploye > 0 ? QVariant(idEmploye)
                                          : QVariant(QMetaType::fromType<int>()));
    q.bindValue(":quantite", quantite);
    q.bindValue(":id", id);

    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    if (q.numRowsAffected() == 0) {
        m_erreur = "Commande introuvable (elle a peut-être été supprimée).";
        return false;
    }

    // La ligne suit la commande : produit, quantité et prix sont réécrits
    if (!enregistrerLigne())
        return false;
    majMontantTotal(id);
    montantTotal = quantite * prixUnitaire;
    return true;
}

/* ------------------------------------------------------------------
 *  DELETE
 * ------------------------------------------------------------------ */
bool Commande::supprimer(int id)
{
    m_erreur.clear();

    /* La ligne de commande référence la commande par une clé étrangère : elle doit
     * partir en premier. Sans effet si la contrainte est ON DELETE CASCADE,
     * indispensable sinon. */
    QSqlQuery ligne;
    ligne.prepare("DELETE FROM LIGNE_CMD WHERE IDCOMMANDE = :id");
    ligne.bindValue(":id", id);
    if (!ligne.exec()) {
        m_erreur = messageSql(ligne.lastError().text());
        return false;
    }

    QSqlQuery q;
    q.prepare("DELETE FROM COMMANDE WHERE IDCOMMANDE = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    if (q.numRowsAffected() == 0) {
        m_erreur = "Commande introuvable (elle a peut-être déjà été supprimée).";
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------
 *  READ : liste
 * ------------------------------------------------------------------ */
QSqlQueryModel *Commande::afficher() const
{
    return rechercher(QString(), QString(), 0);         // liste complète
}

/* ------------------------------------------------------------------
 *  MÉTIERS : recherche par ID, filtre de statut, tri
 * ------------------------------------------------------------------ */
QSqlQueryModel *Commande::rechercher(const QString &recherche, const QString &statutFiltre, int tri) const
{
    m_erreur.clear();
    // Le tri est choisi dans une liste fixe (jamais dans le texte saisi) : pas d'injection SQL
    static const char *ORDRES[] = {
        "c.IDCOMMANDE ASC",
        "c.DATELIVRAISON ASC NULLS LAST, c.IDCOMMANDE ASC",
        "c.DATELIVRAISON DESC NULLS LAST, c.IDCOMMANDE ASC",
        "c.DATECOMMANDE DESC, c.IDCOMMANDE DESC"
    };
    const int nbOrdres = int(sizeof(ORDRES) / sizeof(ORDRES[0]));
    const int ordre = (tri >= 0 && tri < nbOrdres) ? tri : 0;

    // « C001 » ou « 1 » : on garde les chiffres
    const QString texte = recherche.trimmed();
    QString chiffres;
    for (const QChar &ch : texte)
        if (ch.isDigit())
            chiffres += ch;

    QStringList conditions;
    if (!texte.isEmpty())
        conditions << (chiffres.isEmpty() ? QString("1 = 0")
                                          : QString("CAST(c.IDCOMMANDE AS VARCHAR2(20)) LIKE :idc"));
    const bool filtreStatut = !statutFiltre.isEmpty() && statutFiltre != "Tous";
    if (filtreStatut)
        conditions << "c.STATUT = :statut";

    QString sql = "SELECT c.IDCOMMANDE, c.DATECOMMANDE, c.DATELIVRAISON, c.STATUT, 0 AS ACTIONS FROM COMMANDE c";
    if (!conditions.isEmpty())
        sql += " WHERE " + conditions.join(" AND ");
    sql += QString(" ORDER BY %1").arg(ORDRES[ordre]);

    QSqlQuery q;
    q.prepare(sql);
    if (!chiffres.isEmpty())
        q.bindValue(":idc", "%" + QString::number(chiffres.toInt()) + "%");
    if (filtreStatut)
        q.bindValue(":statut", statutFiltre);
    q.exec();

    auto *model = new CommandeTableModel;
    model->setQuery(std::move(q));
    if (model->lastError().isValid())
        m_erreur = "Erreur base de données : " + model->lastError().text();

    model->setHeaderData(0, Qt::Horizontal, "ID");
    model->setHeaderData(1, Qt::Horizontal, "Date commande");
    model->setHeaderData(2, Qt::Horizontal, "Date livraison");
    model->setHeaderData(3, Qt::Horizontal, "Statut");
    model->setHeaderData(4, Qt::Horizontal, "Actions");
    return model;
}

/* ------------------------------------------------------------------
 *  READ : une seule commande (détails, formulaire de modification)
 * ------------------------------------------------------------------ */
bool Commande::charger(int idCommande)
{
    QSqlQuery q;
    /* La ligne de commande (produit, prix) et le nom du produit sont ramenés par la
     * même requête : LEFT JOIN, pour que les commandes antérieures à LIGNE_CMD
     * restent lisibles (produit et prix simplement vides). */
    q.prepare("SELECT c.IDCOMMANDE, c.DATECOMMANDE, c.DATELIVRAISON, c.STATUT, c.MONTANTTOTAL, "
              "c.IDFOURNISSEUR, c.IDEMPLOYE, c.QUANTITE, f.NOM, e.NOM, e.PRENOM, "
              "NVL(l.IDPRODUIT, 0), NVL(l.PRIXUNITAIRE, 0), s.NOM, NVL(l.PRIXTOTAL, 0) "
              "FROM COMMANDE c LEFT JOIN FOURNISSEUR f ON f.IDFOURNISSEUR = c.IDFOURNISSEUR "
              "                LEFT JOIN EMPLOYE e     ON e.IDEMPLOYE     = c.IDEMPLOYE "
              "                LEFT JOIN LIGNE_CMD l    ON l.IDCOMMANDE    = c.IDCOMMANDE "
              "                LEFT JOIN STOCK s       ON s.IDPRODUIT     = l.IDPRODUIT "
              "WHERE c.IDCOMMANDE = :id");
    q.bindValue(":id", idCommande);
    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    if (!q.next()) {
        m_erreur = "Commande introuvable.";
        return false;
    }
    this->id = q.value(0).toInt();
    this->dateCommande = q.value(1).toDate();
    this->dateLivraison = q.value(2).toDate();
    this->statut = q.value(3).toString();
    this->montantTotal = q.value(4).toDouble();
    this->idFournisseur = q.value(5).toInt();
    this->idEmploye = q.value(6).toInt();
    this->quantite = q.value(7).toInt();
    this->nomFournisseur = q.value(8).toString();
    // nom complet de l'employé qui a passé la commande (vide si aucun employé enregistré)
    this->nomEmploye = QString("%1 %2").arg(q.value(9).toString().trimmed(),
                                            q.value(10).toString().trimmed()).trimmed();
    // ligne de commande : produit, prix d'achat et total (0 si la ligne n'existe pas)
    this->idProduit = q.value(11).toInt();
    this->prixUnitaire = q.value(12).toDouble();
    this->nomProduit = q.value(13).toString().trimmed();
    this->prixTotal = q.value(14).toDouble();
    return true;
}
/* ##################################################################
 *  PARTIE 3 : LES STATISTIQUES DESSINÉES (camembert + histogramme)
 *  Tout est dessiné à la main avec QPainter : aucune bibliothèque
 *  externe n'est nécessaire.
 * ################################################################## */


/* ##################################################################
 *  PARTIE 2 : MÉTIER AVANCÉ — PRÉDICTION
 *
 *  Deux algorithmes, pour deux questions de nature différente :
 *    - le montant et le délai sont des valeurs à estimer
 *      -> k plus proches voisins ;
 *    - l'annulation est un événement à classer
 *      -> régression logistique.
 *
 *  Tout est ici, dans la classe Commande. La fenêtre n'exécute aucune
 *  requête et ne fait aucun calcul : elle appelle, puis elle affiche.
 * ################################################################## */

/* ------------------------------------------------------------------
 *  Outils communs
 * ------------------------------------------------------------------ */
QDate Commande::debutPeriode(int nbMois)
{
    const QDate aujourdhui = QDate::currentDate();
    const QDate d = aujourdhui.addMonths(-(qMax(1, nbMois) - 1));
    return QDate(d.year(), d.month(), 1);        // premier jour du mois le plus ancien
}

/* Une seule requête préparée ramène l'historique ; tous les indicateurs en
 * découlent. Les regroupements sont ensuite faits en C++ : cela évite de
 * dépendre du paramétrage de langue d'Oracle (TO_CHAR(date, 'MONTH')) et
 * cela évite surtout de multiplier les allers-retours vers la base. */
QVector<QVariantMap> Commande::historique(int nbMois)
{
    QVector<QVariantMap> lignes;

    QSqlQuery q;
    q.prepare("SELECT c.IDCOMMANDE, NVL(c.IDFOURNISSEUR, 0), NVL(f.NOM, 'Inconnu'), c.STATUT, "
              "       c.DATECOMMANDE, c.DATELIVRAISON, NVL(c.MONTANTTOTAL, 0), NVL(c.QUANTITE, 0) "
              "FROM COMMANDE c LEFT JOIN FOURNISSEUR f ON f.IDFOURNISSEUR = c.IDFOURNISSEUR "
              "WHERE c.DATECOMMANDE >= :debut "
              "ORDER BY c.DATECOMMANDE");
    q.bindValue(":debut", debutPeriode(nbMois));
    if (!q.exec())
        return lignes;

    while (q.next()) {
        QVariantMap ligne;
        ligne["id"] = q.value(0).toInt();
        ligne["idFournisseur"] = q.value(1).toInt();
        ligne["fournisseur"] = q.value(2).toString();
        ligne["statut"] = q.value(3).toString();
        ligne["dateCommande"] = q.value(4).toDate();
        ligne["dateLivraison"] = q.value(5).toDate();
        ligne["montant"] = q.value(6).toDouble();
        ligne["quantite"] = q.value(7).toInt();
        lignes.append(ligne);
    }
    return lignes;
}

int Commande::nombreVoisins()
{
    return 5;      // k : assez pour lisser, assez peu pour rester explicable
}

/* Distance entre la commande à venir et une commande passée.
 * Quatre écarts possibles, chacun ramené entre 0 et 1 puis pondéré :
 * le fournisseur, la quantité, la proximité dans l'année et le délai
 * demandé. Un poids à 0 retire purement et simplement l'axe du calcul.
 *
 * C'est le mécanisme qui garantit qu'on ne triche pas : pour prédire la
 * quantité on met son poids à 0, pour prédire le délai on met le sien à
 * 0. On ne cherche jamais les voisins avec la grandeur recherchée. */
double Commande::distanceCommande(const QVariantMap &ligne,
                                  int idFournisseur, int quantite,
                                  int delaiJours, const QDate &date,
                                  double poidsFournisseur, double poidsQuantite,
                                  double poidsMois, double poidsDelai)
{
    double total = 0.0;

    if (poidsFournisseur > 0.0) {
        const double memeFournisseur =
            (ligne.value("idFournisseur").toInt() == idFournisseur) ? 0.0 : 1.0;
        total += poidsFournisseur * memeFournisseur;
    }

    if (poidsQuantite > 0.0 && quantite > 0) {
        const double q1 = qMax(1.0, double(quantite));
        const double q2 = qMax(1.0, ligne.value("quantite").toDouble());
        total += poidsQuantite * (qAbs(q1 - q2) / qMax(q1, q2));        // 0 .. 1
    }

    const QDate d = ligne.value("dateCommande").toDate();

    if (poidsMois > 0.0 && d.isValid() && date.isValid()) {
        const int diff = qAbs(d.month() - date.month());
        total += poidsMois * (qMin(diff, 12 - diff) / 6.0);             // 0 .. 1, cyclique
    }

    if (poidsDelai > 0.0 && delaiJours >= 0) {
        const QDate dl = ligne.value("dateLivraison").toDate();
        if (d.isValid() && dl.isValid()) {
            const double e1 = qMax(1.0, double(delaiJours));
            const double e2 = qMax(1.0, double(d.daysTo(dl)));
            total += poidsDelai * (qAbs(e1 - e2) / qMax(e1, e2));       // 0 .. 1
        }
    }

    return total;
}

/* Fabrique commune aux deux recherches : on écarte les commandes
 * inutilisables, on calcule la distance avec les poids reçus, puis on trie.
 * Seuls les poids changent d'un appel à l'autre. */
QVector<QVariantMap> Commande::voisinsTries(const QVector<QVariantMap> &lignes,
                                            int idFournisseur, int quantite,
                                            int delaiJours, const QDate &date,
                                            int k, bool exigerQuantite, bool exigerDelai,
                                            double pFournisseur, double pQuantite,
                                            double pMois, double pDelai)
{
    QVector<QVariantMap> candidats;

    for (const QVariantMap &l : lignes) {
        // Une commande annulée n'a jamais été honorée : elle n'apprend rien
        if (l.value("statut").toString() == QString::fromUtf8("Annulée"))
            continue;

        const QDate dc = l.value("dateCommande").toDate();
        const QDate dl = l.value("dateLivraison").toDate();
        const int delai = (dc.isValid() && dl.isValid()) ? int(dc.daysTo(dl)) : -1;

        // On n'apprend que sur les commandes où la grandeur cherchée existe
        if (exigerQuantite && l.value("quantite").toInt() <= 0)
            continue;
        if (exigerDelai && delai < 0)
            continue;

        QVariantMap v = l;
        v["delai"] = delai;
        v["distance"] = distanceCommande(l, idFournisseur, quantite,
                                         delaiJours, date,
                                         pFournisseur, pQuantite, pMois, pDelai);
        candidats.append(v);
    }

    std::sort(candidats.begin(), candidats.end(),
              [](const QVariantMap &a, const QVariantMap &b) {
                  return a.value("distance").toDouble() < b.value("distance").toDouble();
              });

    return candidats.mid(0, qMax(1, k));
}

/* Voisins servant à prédire la QUANTITÉ.
 * Poids : fournisseur 3, mois 2, délai demandé 1. La quantité est à 0,
 * puisque c'est elle que l'on cherche. */
QVector<QVariantMap> Commande::voisinsPourQuantite(int idFournisseur, int delaiJours,
                                                   const QDate &date, int k)
{
    return voisinsTries(historique(36), idFournisseur, 0, delaiJours, date, k,
                        /*exigerQuantite*/ true, /*exigerDelai*/ false,
                        3.0, 0.0, 2.0, 1.0);
}

/* Voisins servant à prédire le DÉLAI.
 * Poids : fournisseur 3, quantité 2, mois 1. Le délai est à 0. */
QVector<QVariantMap> Commande::voisinsPourDelai(int idFournisseur, int quantite,
                                                const QDate &date, int k)
{
    return voisinsTries(historique(36), idFournisseur, quantite, -1, date, k,
                        /*exigerQuantite*/ false, /*exigerDelai*/ true,
                        3.0, 2.0, 1.0, 0.0);
}

QVariantMap Commande::predire(int idFournisseur, int quantiteConnue,
                              int delaiJours, const QDate &date)
{
    QVariantMap resultat;
    resultat["suffisant"] = false;
    resultat["quantite"] = -1.0;
    resultat["delai"] = -1.0;
    resultat["voisinsQuantite"] = 0;
    resultat["voisinsDelai"] = 0;

    const QVector<QVariantMap> pourQuantite =
        voisinsPourQuantite(idFournisseur, delaiJours, date, nombreVoisins());
    const QVector<QVariantMap> pourDelai =
        voisinsPourDelai(idFournisseur, quantiteConnue, date, nombreVoisins());

    /* ---- Quantité : moyenne des quantités voisines, pondérée par
     * l'inverse de la distance. Un voisin très ressemblant pèse plus qu'un
     * voisin lointain ; le 0,3 empêche un voisin identique de peser
     * l'infini. ---- */
    int utilisesQuantite = 0;
    double sommeQuantite = 0.0, poidsQuantite = 0.0;
    for (const QVariantMap &v : pourQuantite) {
        const double q = v.value("quantite").toDouble();
        if (q <= 0.0)
            continue;
        const double poids = 1.0 / (0.3 + v.value("distance").toDouble());
        sommeQuantite += poids * q;
        poidsQuantite += poids;
        utilisesQuantite += 1;
    }
    resultat["voisinsQuantite"] = utilisesQuantite;
    // En dessous de trois voisins exploitables, on préfère ne rien annoncer
    if (utilisesQuantite >= 3 && poidsQuantite > 0.0)
        resultat["quantite"] = sommeQuantite / poidsQuantite;

    // ---- Délai : même principe, sur les commandes dont les deux dates existent ----
    int utilisesDelai = 0;
    double sommeDelai = 0.0, poidsDelai = 0.0;
    for (const QVariantMap &v : pourDelai) {
        const double d = v.value("delai").toDouble();
        if (d < 0.0)
            continue;
        const double poids = 1.0 / (0.3 + v.value("distance").toDouble());
        sommeDelai += poids * d;
        poidsDelai += poids;
        utilisesDelai += 1;
    }
    resultat["voisinsDelai"] = utilisesDelai;
    if (utilisesDelai >= 3 && poidsDelai > 0.0)
        resultat["delai"] = sommeDelai / poidsDelai;

    // Une seule des deux prédictions suffit à rendre le panneau utile
    resultat["suffisant"] = (resultat["quantite"].toDouble() >= 0.0
                             || resultat["delai"].toDouble() >= 0.0);
    return resultat;
}

QVariantMap Commande::predire(const QString &nomFournisseur, int quantiteConnue,
                              int delaiJours, const QDate &date)
{
    // Même tolérance que le formulaire : un début de nom non ambigu suffit
    int nbTrouves = 0;
    const FournisseurTrouve f = chercherFournisseur(nomFournisseur, nbTrouves);
    if (f.id <= 0) {
        QVariantMap vide;
        vide["suffisant"] = false;
        vide["quantite"] = -1.0;
        vide["delai"] = -1.0;
        vide["voisinsQuantite"] = 0;
        vide["voisinsDelai"] = 0;
        return vide;
    }
    return predire(f.id, quantiteConnue, delaiJours, date);
}

double Commande::erreurPredictionQuantite()
{
    /* Validation : chaque commande connue est prédite à partir de TOUTES LES
     * AUTRES, elle-même retirée du jeu (méthode dite « laisser-un-de-côté »,
     * ou leave-one-out). On mesure l'écart moyen en pourcentage entre la
     * quantité prévue et la quantité réellement commandée.
     *
     * C'est ce chiffre qui dit si le modèle vaut quelque chose : il est
     * calculé sur des commandes que le modèle n'a pas vues. */
    const QVector<QVariantMap> lignes = historique(36);
    if (lignes.size() < 10)
        return -1.0;

    double somme = 0.0;
    int comptees = 0;
    for (const QVariantMap &cible : lignes) {
        const double reel = cible.value("quantite").toDouble();
        if (reel <= 0.0 || cible.value("statut").toString() == QString::fromUtf8("Annulée"))
            continue;

        const QDate dc = cible.value("dateCommande").toDate();
        const QDate dl = cible.value("dateLivraison").toDate();
        const int delaiCible = (dc.isValid() && dl.isValid()) ? int(dc.daysTo(dl)) : -1;

        QVector<QVariantMap> autres;
        for (const QVariantMap &l : lignes) {
            if (l.value("id").toInt() == cible.value("id").toInt())
                continue;                          // on retire la commande à prédire
            if (l.value("statut").toString() == QString::fromUtf8("Annulée")
                || l.value("quantite").toInt() <= 0)
                continue;
            QVariantMap v = l;
            // Mêmes poids que voisinsPourQuantite : la quantité reste à 0
            v["distance"] = distanceCommande(l, cible.value("idFournisseur").toInt(),
                                             0, delaiCible, dc,
                                       3.0, 0.0, 2.0, 1.0);
            autres.append(v);
        }
        if (autres.size() < 3)
            continue;

        std::sort(autres.begin(), autres.end(),
                  [](const QVariantMap &a, const QVariantMap &b) {
                      return a.value("distance").toDouble() < b.value("distance").toDouble();
                  });

        double sommeVoisins = 0.0, poidsTotal = 0.0;
        const int k = qMin(nombreVoisins(), autres.size());
        for (int i = 0; i < k; ++i) {
            const double poids = 1.0 / (0.3 + autres[i].value("distance").toDouble());
            sommeVoisins += poids * autres[i].value("quantite").toDouble();
            poidsTotal += poids;
        }
        if (poidsTotal <= 0.0)
            continue;

        const double prevu = sommeVoisins / poidsTotal;
        somme += qAbs(prevu - reel) / reel;
        comptees += 1;
    }

    return (comptees == 0) ? -1.0 : 100.0 * somme / comptees;
}

/* ==================================================================
 *  MÉTIER 3 : conseiller d'achat
 *  Moteur 1 : risque d'annulation (régression logistique apprise ici)
 *  Moteur 2 : score des fournisseurs sur 100, détaillé et donc explicable
 *  Moteur 3 : rédaction des conseils en français
 * ================================================================== */
double Commande::sigmoide(double x)
{
    if (x > 30.0)
        return 1.0;
    if (x < -30.0)
        return 0.0;
    return 1.0 / (1.0 + qExp(-x));
}

QMap<int, QVariantMap> Commande::profilsFournisseurs(const QVector<QVariantMap> &lignes)
{
    QMap<int, QVariantMap> profils;
    QMap<int, int> total, annulees, sommeQuantite, nbDelais, sommeDelais;
    QMap<int, QDate> premiere;
    QMap<int, QString> noms;

    for (const QVariantMap &l : lignes) {
        const int f = l.value("idFournisseur").toInt();
        noms[f] = l.value("fournisseur").toString();
        total[f] += 1;
        sommeQuantite[f] += l.value("quantite").toInt();
        if (l.value("statut").toString() == QString::fromUtf8("Annulée"))
            annulees[f] += 1;

        const QDate dc = l.value("dateCommande").toDate();
        const QDate dl = l.value("dateLivraison").toDate();
        if (dc.isValid() && (!premiere.contains(f) || dc < premiere.value(f)))
            premiere[f] = dc;
        if (dc.isValid() && dl.isValid()) {
            sommeDelais[f] += dc.daysTo(dl);
            nbDelais[f] += 1;
        }
    }

    for (auto it = total.cbegin(); it != total.cend(); ++it) {
        const int f = it.key();
        const int nb = it.value();
        QVariantMap p;
        p["nom"] = noms.value(f);
        p["total"] = nb;
        p["annulees"] = annulees.value(f, 0);
        p["tauxAnnulation"] = nb > 0 ? double(annulees.value(f, 0)) / nb : 0.0;
        p["quantiteMoyenne"] = nb > 0 ? double(sommeQuantite.value(f, 0)) / nb : 0.0;
        p["delaiMoyen"] = nbDelais.value(f, 0) > 0
                              ? double(sommeDelais.value(f, 0)) / nbDelais.value(f)
                              : 0.0;
        p["premiere"] = premiere.value(f);
        profils[f] = p;
    }
    return profils;
}

QVector<double> Commande::variablesCommande(const QVariantMap &ligne,
                                            const QMap<int, QVariantMap> &profils)
{
    const QVariantMap p = profils.value(ligne.value("idFournisseur").toInt());
    const QDate dc = ligne.value("dateCommande").toDate();
    const QDate dl = ligne.value("dateLivraison").toDate();

    const double tauxPasse = p.value("tauxAnnulation", 0.0).toDouble();
    const double delai = (dc.isValid() && dl.isValid()) ? dc.daysTo(dl) : 7.0;
    const double quantiteMoyenne = qMax(1.0, p.value("quantiteMoyenne", 1.0).toDouble());
    const QDate premiere = p.value("premiere").toDate();
    const double anciennete = (premiere.isValid() && dc.isValid())
                                  ? qBound(0.0, premiere.daysTo(dc) / 365.0, 3.0)
                                  : 0.0;

    QVector<double> x;
    x.append(1.0);                                                        // biais
    x.append(tauxPasse);                                                  // annulations passées du fournisseur
    x.append(qBound(0.0, delai / 30.0, 2.0));                             // délai demandé
    x.append(qBound(0.0, ligne.value("quantite").toDouble() / quantiteMoyenne, 3.0));
    x.append((dc.isValid() ? dc.month() : 1) / 12.0);                     // mois de la commande
    x.append(anciennete);                                                 // ancienneté de la relation
    return x;
}

bool Commande::entrainerModele()
{
    m_modeleEntraine = false;
    m_coefficients.clear();

    const QVector<QVariantMap> lignes = historique(36);
    /* Garde-fou : en dessous de vingt commandes, le modèle ne s'entraîne pas.
     * Mieux vaut le dire que d'afficher un chiffre trompeur. */
    if (lignes.size() < 20)
        return false;

    const QMap<int, QVariantMap> profils = profilsFournisseurs(lignes);

    /* On n'apprend que sur les commandes dont l'issue est connue : une commande
     * encore au statut « Commandée » n'est ni annulée ni honorée. */
    QVector<QVector<double> > X;
    QVector<double> y;
    for (const QVariantMap &l : lignes) {
        const QString statutLigne = l.value("statut").toString();
        if (statutLigne != QString::fromUtf8("Livrée") && statutLigne != QString::fromUtf8("Annulée"))
            continue;
        X.append(variablesCommande(l, profils));
        y.append(statutLigne == QString::fromUtf8("Annulée") ? 1.0 : 0.0);
    }
    if (X.size() < 20)
        return false;

    /* Descente de gradient sur la vraisemblance logistique. Les coefficients ne
     * sont pas écrits à la main : si les données changent, le modèle change.
     * C'est ce qui en fait un apprentissage et non une règle fixe. */
    const int nbVariables = X.first().size();
    QVector<double> w(nbVariables, 0.0);
    const double pas = 0.3;
    const double regularisation = 0.01;      // évite des poids démesurés sur peu de données

    for (int iteration = 0; iteration < 3000; ++iteration) {
        QVector<double> gradient(nbVariables, 0.0);
        for (int i = 0; i < X.size(); ++i) {
            double z = 0.0;
            for (int j = 0; j < nbVariables; ++j)
                z += w[j] * X[i][j];
            const double ecart = sigmoide(z) - y[i];
            for (int j = 0; j < nbVariables; ++j)
                gradient[j] += ecart * X[i][j];
        }
        for (int j = 0; j < nbVariables; ++j) {
            gradient[j] = gradient[j] / X.size() + (j == 0 ? 0.0 : regularisation * w[j]);
            w[j] -= pas * gradient[j];
        }
    }

    m_coefficients = w;
    m_modeleEntraine = true;
    return true;
}

double Commande::risqueAnnulation(int idFournisseur, int quantite, int delaiJours, const QDate &date)
{
    if (!m_modeleEntraine && !entrainerModele())
        return -1.0;              // « historique insuffisant pour un apprentissage fiable »

    const QVector<QVariantMap> lignes = historique(36);
    const QMap<int, QVariantMap> profils = profilsFournisseurs(lignes);

    QVariantMap ligne;
    ligne["idFournisseur"] = idFournisseur;
    ligne["quantite"] = quantite;
    ligne["dateCommande"] = date;
    ligne["dateLivraison"] = date.isValid() ? date.addDays(qMax(0, delaiJours)) : QDate();

    const QVector<double> x = variablesCommande(ligne, profils);
    double z = 0.0;
    for (int j = 0; j < x.size() && j < m_coefficients.size(); ++j)
        z += m_coefficients[j] * x[j];
    return 100.0 * sigmoide(z);
}

double Commande::risqueAnnulation(const QString &nomFournisseur, int quantite,
                                  int delaiJours, const QDate &date)
{
    int nbTrouves = 0;
    const FournisseurTrouve f = chercherFournisseur(nomFournisseur, nbTrouves);
    if (f.id <= 0)
        return -1.0;
    return risqueAnnulation(f.id, quantite, delaiJours, date);
}

/* ==================================================================
 *  CamembertCommande : répartition des commandes par statut
 * ================================================================== */
CamembertCommande::CamembertCommande(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(180);
}

void CamembertCommande::definirDonnees(const QVector<PartCamembert> &parts)
{
    m_parts = parts;
    update();                       // demande un nouveau dessin
}

int CamembertCommande::total() const
{
    int t = 0;
    for (const PartCamembert &p : m_parts)
        t += p.valeur;
    return t;
}

void CamembertCommande::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    dessiner(p, rect());
}

QPixmap CamembertCommande::image(const QSize &taille) const
{
    QPixmap px(taille);
    px.fill(Qt::white);
    QPainter p(&px);
    dessiner(p, QRect(QPoint(0, 0), taille));
    return px;
}

void CamembertCommande::dessiner(QPainter &p, const QRect &zone) const
{
    p.setRenderHint(QPainter::Antialiasing, true);
    const int somme = total();

    if (somme == 0) {
        p.setPen(QColor(107, 128, 128));
        p.drawText(zone, Qt::AlignCenter, "Aucune commande à représenter");
        return;
    }

    // Si la place en largeur est suffisante, la légende se met à droite de l'anneau ;
    // sinon (colonne étroite) elle passe dessous, pour ne jamais être coupée.
    const bool legendeACote = zone.width() >= 420;

    const int diametre = legendeACote
                             ? qMin(zone.height() - 10, zone.width() / 2)
                             : qMin(zone.width() - 20, zone.height() - 20 - 24 * m_parts.size());
    const QRect disque = legendeACote
                             ? QRect(zone.left() + 8, zone.top() + (zone.height() - diametre) / 2, diametre, diametre)
                             : QRect(zone.left() + (zone.width() - diametre) / 2, zone.top() + 6, diametre, diametre);

    int angleDepart = 90 * 16;                       // on commence en haut (Qt compte en 1/16 de degré)
    for (const PartCamembert &part : m_parts) {
        if (part.valeur <= 0)
            continue;
        const int etendue = qRound(360.0 * 16.0 * part.valeur / somme);
        p.setBrush(part.couleur);
        p.setPen(Qt::NoPen);
        p.drawPie(disque, angleDepart, -etendue);    // sens horaire
        angleDepart -= etendue;
    }

    // Trou central : c'est ce qui transforme le camembert en anneau
    const int trou = diametre / 2;
    const QRect centre(disque.center().x() - trou / 2 + 1, disque.center().y() - trou / 2 + 1, trou, trou);
    p.setBrush(Qt::white);
    p.setPen(Qt::NoPen);
    p.drawEllipse(centre);

    // Total au centre de l'anneau
    QFont f = p.font();
    f.setPointSize(13);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(42, 140, 134));
    p.drawText(centre, Qt::AlignCenter, QString::number(somme));

    // --- Légende : un carré de couleur, le statut, le nombre et le pourcentage ---
    f.setPointSize(9);
    f.setBold(false);
    p.setFont(f);
    int y = legendeACote ? zone.top() + 14 : disque.bottom() + 24;
    const int xLegende = legendeACote ? disque.right() + 18 : zone.left() + 10;
    for (const PartCamembert &part : m_parts) {
        p.setBrush(part.couleur);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRect(xLegende, y - 9, 11, 11), 3, 3);

        const int pourcentage = qRound(100.0 * part.valeur / somme);
        p.setPen(QColor(45, 62, 62));
        p.drawText(xLegende + 18, y,
                   QString("%1 : %2 (%3 %)").arg(part.libelle).arg(part.valeur).arg(pourcentage));
        y += 24;
    }
}

/* ==================================================================
 *  HistogrammeCommande : nombre de commandes par mois
 * ================================================================== */
HistogrammeCommande::HistogrammeCommande(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(140);
}

void HistogrammeCommande::definirDonnees(const QVector<MoisCommande> &mois)
{
    m_mois = mois;
    update();
}

void HistogrammeCommande::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    dessiner(p, rect());
}

QPixmap HistogrammeCommande::image(const QSize &taille) const
{
    QPixmap px(taille);
    px.fill(Qt::white);
    QPainter p(&px);
    dessiner(p, QRect(QPoint(0, 0), taille));
    return px;
}

void HistogrammeCommande::dessiner(QPainter &p, const QRect &zone) const
{
    p.setRenderHint(QPainter::Antialiasing, true);

    if (m_mois.isEmpty()) {
        p.setPen(QColor(107, 128, 128));
        p.drawText(zone, Qt::AlignCenter, "Aucune commande à représenter");
        return;
    }

    // On n'affiche que les 12 derniers mois pour que les barres restent lisibles
    QVector<MoisCommande> mois = m_mois;
    if (mois.size() > 12)
        mois = mois.mid(mois.size() - 12);

    int maxi = 1;
    for (const MoisCommande &m : mois)
        maxi = qMax(maxi, m.nombre);

    const int margeBas = 26;        // place pour les libellés des mois
    const int margeHaut = 16;       // place pour les valeurs au-dessus des barres
    const QRect graphe(zone.left() + 6, zone.top() + margeHaut,
                       zone.width() - 12, zone.height() - margeHaut - margeBas);

    // Ligne de base
    p.setPen(QColor(221, 232, 232));
    p.drawLine(graphe.left(), graphe.bottom(), graphe.right(), graphe.bottom());

    const int nb = mois.size();
    const int pas = graphe.width() / nb;
    const int largeur = qMax(8, qMin(38, pas - 10));

    QFont f = p.font();
    f.setPointSize(8);
    p.setFont(f);

    for (int i = 0; i < nb; ++i) {
        const MoisCommande &m = mois[i];
        const int hauteur = qRound(double(graphe.height()) * m.nombre / maxi);
        const int x = graphe.left() + i * pas + (pas - largeur) / 2;
        const QRect barre(x, graphe.bottom() - hauteur, largeur, hauteur);

        p.setBrush(QColor(42, 140, 134));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(barre, 4, 4);

        // Valeur au-dessus de la barre
        p.setPen(QColor(42, 140, 134));
        p.drawText(QRect(x - 6, barre.top() - 15, largeur + 12, 14),
                   Qt::AlignCenter, QString::number(m.nombre));

        // Libellé du mois (sans l'année si la place manque)
        p.setPen(QColor(107, 128, 128));
        const QString texte = (pas < 52) ? m.libelle.left(2) : m.libelle;
        p.drawText(QRect(x - 10, graphe.bottom() + 4, largeur + 20, 16),
                   Qt::AlignCenter, texte);
    }
}
