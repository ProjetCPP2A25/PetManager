#include "commande.h"

#include <QFont>
#include <QPainter>
#include <QPaintEvent>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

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
        return "Le fournisseur choisi n'existe pas dans la base.";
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
    Q_UNUSED(creation);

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

    // Le fournisseur est saisi par son nom : on retrouve son identifiant (clé étrangère)
    QSqlQuery q;
    q.prepare("SELECT IDFOURNISSEUR FROM FOURNISSEUR WHERE UPPER(NOM) = UPPER(:nom)");
    q.bindValue(":nom", nomFournisseur.trimmed());
    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    int nb = 0;
    int trouve = 0;
    while (q.next()) {
        trouve = q.value(0).toInt();
        ++nb;
    }
    if (nb == 0) {
        m_erreur = QString("Aucun fournisseur nommé « %1 » dans la base. "
                           "Ajoutez-le d'abord (module Fournisseurs).").arg(nomFournisseur.trimmed());
        return false;
    }
    if (nb > 1) {
        m_erreur = QString("Plusieurs fournisseurs portent le nom « %1 ».").arg(nomFournisseur.trimmed());
        return false;
    }
    idFournisseur = trouve;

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
    return true;
}

/* ------------------------------------------------------------------
 *  DELETE
 * ------------------------------------------------------------------ */
bool Commande::supprimer(int id)
{
    m_erreur.clear();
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
    q.prepare("SELECT c.IDCOMMANDE, c.DATECOMMANDE, c.DATELIVRAISON, c.STATUT, c.MONTANTTOTAL, "
              "c.IDFOURNISSEUR, c.IDEMPLOYE, c.QUANTITE, f.NOM, e.NOM, e.PRENOM "
              "FROM COMMANDE c LEFT JOIN FOURNISSEUR f ON f.IDFOURNISSEUR = c.IDFOURNISSEUR "
              "                LEFT JOIN EMPLOYE e     ON e.IDEMPLOYE     = c.IDEMPLOYE "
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
    return true;
}
/* ##################################################################
 *  PARTIE 3 : LES STATISTIQUES DESSINÉES (camembert + histogramme)
 *  Tout est dessiné à la main avec QPainter : aucune bibliothèque
 *  externe n'est nécessaire.
 * ################################################################## */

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
