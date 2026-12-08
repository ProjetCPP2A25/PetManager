#include "rendezvous.h"

#include <QFont>
#include <QMap>
#include <QPainter>
#include <QPaintEvent>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QTime>
#include <QVariant>
#include <algorithm>

/* ==================================================================
 *  RendezvousTableModel : mise en forme de l'affichage
 * ================================================================== */
QVariant RendezvousTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    if (role == Qt::DisplayRole) {
        const QVariant brut = QSqlQueryModel::data(index, role);
        switch (index.column()) {
        case 0:
            return Rendezvous::formaterId(brut.toInt());
        case 1:
            return Rendezvous::formaterDate(brut.toDate());
        case 6:
            return QVariant();                    // colonne « Actions » : dessinée par un delegate
        default:
            break;
        }
    }
    return QSqlQueryModel::data(index, role);
}

/* ==================================================================
 *  Rendezvous
 * ================================================================== */
// Constructeur avec paramètres
Rendezvous::Rendezvous(int id, QDate date, QString heure, QString statut, QString motif, int idAnimal)
{
    this->id = id;
    this->date = date;
    this->heure = heure;
    this->statut = statut;
    this->motif = motif;
    this->idAnimal = idAnimal;
}

// Destructeur : aucune ressource dynamique à libérer
Rendezvous::~Rendezvous() {}

QStringList Rendezvous::motifsDisponibles()
{
    return {"Consultation", "Vaccination", "Contrôle", "Urgence"};
}

QStringList Rendezvous::statutsDisponibles()
{
    return {"Confirmé", "En attente", "Annulé", "Terminé"};
}

// L'ordre doit correspondre au tableau ORDRES de rechercher()
QStringList Rendezvous::criteresTri()
{
    return {"Aucun tri", "Date la plus proche", "Date la plus lointaine", "Heure"};
}

QString Rendezvous::formaterId(int id)
{
    return QString("RDV%1").arg(id, 3, 10, QChar('0'));
}

QString Rendezvous::formaterDate(const QDate &d)
{
    return d.toString("dd/MM/yyyy");
}

// Traduit les erreurs Oracle courantes en messages compréhensibles
QString Rendezvous::messageSql(const QString &texteErreur)
{
    if (texteErreur.contains("ORA-00001"))
        return "Un rendez-vous avec cet identifiant existe déjà.";
    if (texteErreur.contains("ORA-02291"))
        return "L'animal choisi n'existe pas dans la base.";
    if (texteErreur.contains("ORA-02290"))
        return "Une valeur saisie ne respecte pas les contraintes de la base (statut ou heure).";
    if (texteErreur.contains("ORA-01400"))
        return "La colonne IDEMPLOYE doit accepter NULL : ALTER TABLE RENDEZVOUS MODIFY (IDEMPLOYE NULL);";
    return "Erreur base de données : " + texteErreur;
}

/* ------------------------------------------------------------------
 *  Contrôle de saisie
 * ------------------------------------------------------------------ */
bool Rendezvous::existe(int id)
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM RENDEZVOUS WHERE IDRDV = :id");
    q.bindValue(":id", id);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

bool Rendezvous::animalExiste(int idAnimal)
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM ANIMAL WHERE IDANIMAL = :id");
    q.bindValue(":id", idAnimal);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

// Un animal (ou un employé, s'il est renseigné) ne peut pas avoir deux rendez-vous au même moment
bool Rendezvous::creneauOccupe() const
{
    if (statut == "Annulé")
        return false;

    QSqlQuery q;
    QString sql = "SELECT COUNT(*) FROM RENDEZVOUS "
                  "WHERE DATERDV = :d AND HEURE = :h AND STATUT <> :annule AND IDRDV <> :id ";
    sql += (idEmploye > 0) ? "AND (IDANIMAL = :a OR IDEMPLOYE = :e)" : "AND IDANIMAL = :a";
    q.prepare(sql);
    q.bindValue(":d", date);
    q.bindValue(":h", heure);
    q.bindValue(":annule", "Annulé");
    q.bindValue(":id", id);
    q.bindValue(":a", idAnimal);
    if (idEmploye > 0)
        q.bindValue(":e", idEmploye);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

bool Rendezvous::valider(bool creation)
{
    m_erreur.clear();

    if (id <= 0) {
        m_erreur = "L'identifiant du rendez-vous est obligatoire (nombre entier positif).";
        return false;
    }
    if (creation && existe(id)) {
        m_erreur = "Un rendez-vous avec cet identifiant existe déjà.";
        return false;
    }
    if (!date.isValid()) {
        m_erreur = "La date du rendez-vous est invalide.";
        return false;
    }
    static const QRegularExpression reHeure("^([01]\\d|2[0-3]):[0-5]\\d$");
    if (!reHeure.match(heure).hasMatch()) {
        m_erreur = "L'heure est invalide (format HH:mm).";
        return false;
    }
    if (creation) {
        if (date < QDate::currentDate()) {
            m_erreur = "La date d'un nouveau rendez-vous ne peut pas être dans le passé.";
            return false;
        }
        if (date == QDate::currentDate() && QTime::fromString(heure, "HH:mm") < QTime::currentTime()) {
            m_erreur = "Cette heure est déjà passée aujourd'hui.";
            return false;
        }
    }
    if (idAnimal <= 0) {
        m_erreur = "Saisissez l'ID de l'animal (nombre entier positif).";
        return false;
    }
    if (!animalExiste(idAnimal)) {
        m_erreur = QString("Aucun animal avec l'ID %1 dans la base.").arg(idAnimal);
        return false;
    }
    if (motif.trimmed().isEmpty() || motif.size() > 200) {
        m_erreur = "Le motif est obligatoire (200 caractères au maximum).";
        return false;
    }
    if (!statutsDisponibles().contains(statut)) {
        m_erreur = "Le statut est invalide.";
        return false;
    }
    // L'employé qui prend le rendez-vous est obligatoire
    if (idEmploye <= 0) {
        m_erreur = "Veuillez choisir un employé.";
        return false;
    }
    if (!employeExiste(idEmploye)) {
        m_erreur = QString("L'employé %1 n'existe pas dans la base.").arg(formaterIdEmploye(idEmploye));
        return false;
    }
    if (creneauOccupe()) {
        m_erreur = "Cet animal a déjà un rendez-vous à cette date et à cette heure.";
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------
 *  CREATE
 * ------------------------------------------------------------------ */
int Rendezvous::prochainId()
{
    QSqlQuery q;
    if (q.exec("SELECT COALESCE(MAX(IDRDV), 0) + 1 FROM RENDEZVOUS") && q.next())
        return q.value(0).toInt();
    return 1;
}

bool Rendezvous::ajouter()
{
    if (!valider(true))
        return false;

    QSqlQuery q;
    q.prepare("INSERT INTO RENDEZVOUS (IDRDV, DATERDV, HEURE, STATUT, MOTIF, IDANIMAL, IDEMPLOYE) "
              "VALUES (:id, :date, :heure, :statut, :motif, :animal, :employe)");
    q.bindValue(":id", id);
    q.bindValue(":date", date);
    q.bindValue(":heure", heure);
    q.bindValue(":statut", statut);
    q.bindValue(":motif", motif.trimmed());
    q.bindValue(":animal", idAnimal);
    q.bindValue(":employe", idEmploye > 0 ? QVariant(idEmploye)
                                          : QVariant(QMetaType::fromType<int>()));   // NULL si non renseigné

    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------
 *  UPDATE
 * ------------------------------------------------------------------ */
bool Rendezvous::modifier()
{
    if (id <= 0) {
        m_erreur = "Aucun rendez-vous sélectionné.";
        return false;
    }
    if (!valider(false))
        return false;

    QSqlQuery q;
    QString sql = "UPDATE RENDEZVOUS SET DATERDV = :date, HEURE = :heure, STATUT = :statut, "
                  "MOTIF = :motif, IDANIMAL = :animal";
    if (idEmploye > 0)
        sql += ", IDEMPLOYE = :employe";             // l'employé est obligatoire : il est toujours enregistré
    sql += " WHERE IDRDV = :id";
    q.prepare(sql);
    q.bindValue(":date", date);
    q.bindValue(":heure", heure);
    q.bindValue(":statut", statut);
    q.bindValue(":motif", motif.trimmed());
    q.bindValue(":animal", idAnimal);
    if (idEmploye > 0)
        q.bindValue(":employe", idEmploye);
    q.bindValue(":id", id);

    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    if (q.numRowsAffected() == 0) {
        m_erreur = "Rendez-vous introuvable (il a peut-être été supprimé).";
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------
 *  DELETE
 * ------------------------------------------------------------------ */
bool Rendezvous::supprimer(int idRdv)
{
    m_erreur.clear();
    QSqlQuery q;
    q.prepare("DELETE FROM RENDEZVOUS WHERE IDRDV = :id");
    q.bindValue(":id", idRdv);

    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    if (q.numRowsAffected() == 0) {
        m_erreur = "Rendez-vous introuvable (il a peut-être déjà été supprimé).";
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------
 *  READ : liste
 * ------------------------------------------------------------------ */
QSqlQueryModel *Rendezvous::afficher() const
{
    return rechercher(QString(), QString(), 0);         // liste complète
}

/* ------------------------------------------------------------------
 *  MÉTIERS : recherche par ID, filtre de statut, tri
 * ------------------------------------------------------------------ */
QSqlQueryModel *Rendezvous::rechercher(const QString &recherche, const QString &statutFiltre, int tri) const
{
    m_erreur.clear();
    // Le tri est choisi dans une liste fixe (jamais dans le texte saisi) : pas d'injection SQL
    static const char *ORDRES[] = {
        "r.IDRDV ASC",
        "r.DATERDV ASC, r.HEURE ASC, r.IDRDV ASC",
        "r.DATERDV DESC, r.HEURE DESC, r.IDRDV ASC",
        "r.HEURE ASC, r.DATERDV ASC, r.IDRDV ASC"
    };
    const int nbOrdres = int(sizeof(ORDRES) / sizeof(ORDRES[0]));
    const int ordre = (tri >= 0 && tri < nbOrdres) ? tri : 0;

    // « RDV001 » ou « 1 » : on garde les chiffres
    const QString texte = recherche.trimmed();
    QString chiffres;
    for (const QChar &ch : texte)
        if (ch.isDigit())
            chiffres += ch;

    QStringList conditions;
    if (!texte.isEmpty())
        conditions << (chiffres.isEmpty() ? QString("1 = 0")
                                          : QString("CAST(r.IDRDV AS VARCHAR2(20)) LIKE :idr"));
    const bool filtreStatut = !statutFiltre.isEmpty() && statutFiltre != "Tous";
    if (filtreStatut)
        conditions << "r.STATUT = :statut";

    QString sql = "SELECT r.IDRDV, r.DATERDV, r.HEURE, r.IDANIMAL, r.MOTIF, r.STATUT, 0 AS ACTIONS FROM RENDEZVOUS r";
    if (!conditions.isEmpty())
        sql += " WHERE " + conditions.join(" AND ");
    sql += QString(" ORDER BY %1").arg(ORDRES[ordre]);

    QSqlQuery q;
    q.prepare(sql);
    if (!chiffres.isEmpty())
        q.bindValue(":idr", "%" + QString::number(chiffres.toInt()) + "%");
    if (filtreStatut)
        q.bindValue(":statut", statutFiltre);
    q.exec();

    auto *model = new RendezvousTableModel;
    model->setQuery(std::move(q));
    if (model->lastError().isValid())
        m_erreur = "Erreur base de données : " + model->lastError().text();

    model->setHeaderData(0, Qt::Horizontal, "ID RDV");
    model->setHeaderData(1, Qt::Horizontal, "Date");
    model->setHeaderData(2, Qt::Horizontal, "Heure");
    model->setHeaderData(3, Qt::Horizontal, "ID Animal");
    model->setHeaderData(4, Qt::Horizontal, "Motif");
    model->setHeaderData(5, Qt::Horizontal, "Statut");
    model->setHeaderData(6, Qt::Horizontal, "Actions");
    return model;
}

/* ------------------------------------------------------------------
 *  READ : un seul rendez-vous (détails, formulaire de modification)
 * ------------------------------------------------------------------ */
bool Rendezvous::charger(int idRdv)
{
    QSqlQuery q;
    q.prepare("SELECT r.IDRDV, r.DATERDV, r.HEURE, r.STATUT, r.MOTIF, r.IDANIMAL, r.IDEMPLOYE, "
              "a.NOM, a.ESPECE, e.NOM, e.PRENOM "
              "FROM RENDEZVOUS r LEFT JOIN ANIMAL a   ON a.IDANIMAL  = r.IDANIMAL "
              "                  LEFT JOIN EMPLOYE e ON e.IDEMPLOYE = r.IDEMPLOYE "
              "WHERE r.IDRDV = :id");
    q.bindValue(":id", idRdv);
    if (!q.exec() || !q.next()) {
        m_erreur = "Rendez-vous introuvable.";
        return false;
    }
    this->id = q.value(0).toInt();
    this->date = q.value(1).toDate();
    this->heure = q.value(2).toString();
    this->statut = q.value(3).toString();
    this->motif = q.value(4).toString();
    this->idAnimal = q.value(5).toInt();
    this->idEmploye = q.value(6).toInt();
    const QString nom = q.value(7).toString();
    const QString espece = q.value(8).toString();
    this->nomAnimal = nom.isEmpty() ? QString("—")
                                    : (espece.isEmpty() ? nom : nom + " (" + espece + ")");
    // nom complet de l'employé qui a pris le rendez-vous (vide si aucun employé enregistré)
    this->nomEmploye = QString("%1 %2").arg(q.value(9).toString().trimmed(),
                                            q.value(10).toString().trimmed()).trimmed();
    return true;
}
/* ------------------------------------------------------------------
 *  Employé qui a pris le rendez-vous
 * ------------------------------------------------------------------ */
QString Rendezvous::formaterIdEmploye(int idEmploye)
{
    return idEmploye > 0 ? QString("E%1").arg(idEmploye, 3, 10, QChar('0')) : QString("—");
}

QList<EmployeChoixRdv> Rendezvous::employesDisponibles()
{
    QList<EmployeChoixRdv> liste;
    QSqlQuery q;
    if (!q.exec("SELECT IDEMPLOYE, NOM, PRENOM FROM EMPLOYE ORDER BY NOM, PRENOM"))
        return liste;                                  // table vide ou absente : liste vide

    while (q.next()) {
        EmployeChoixRdv e;
        e.id = q.value(0).toInt();
        const QString nom = q.value(1).toString().trimmed();
        const QString prenom = q.value(2).toString().trimmed();
        e.libelle = QString("%1 - %2 %3").arg(formaterIdEmploye(e.id), nom, prenom).trimmed();
        liste.append(e);
    }
    return liste;
}

bool Rendezvous::employeExiste(int idEmploye)
{
    if (idEmploye <= 0)
        return false;
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM EMPLOYE WHERE IDEMPLOYE = :id");
    q.bindValue(":id", idEmploye);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

/* ------------------------------------------------------------------
 *  MÉTIER : statistiques des rendez-vous
 *  Une seule requête ramène les colonnes utiles ; le classement par jour,
 *  par tranche horaire et par motif est ensuite calculé en C++ (plus sûr
 *  que TO_CHAR(..., 'DAY'), qui dépend de la langue de la session Oracle).
 * ------------------------------------------------------------------ */
StatistiquesRendezvous Rendezvous::statistiques()
{
    StatistiquesRendezvous s;

    QSqlQuery q;
    if (!q.exec("SELECT DATERDV, HEURE, MOTIF FROM RENDEZVOUS"))
        return s;

    static const char *JOURS[7] = {"Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi", "Dimanche"};
    const QStringList tranches = {"09:00 - 11:00", "11:00 - 13:00", "14:00 - 16:00", "16:00 - 18:00", "Autres"};

    QMap<QString, int> jours, parTranche, motifs;
    while (q.next()) {
        const QDate d = q.value(0).toDate();
        const QString h = q.value(1).toString();
        const QString m = q.value(2).toString().trimmed();
        ++s.total;

        if (d.isValid())
            jours[JOURS[d.dayOfWeek() - 1]] += 1;      // dayOfWeek() : 1 = lundi ... 7 = dimanche

        const int heure = QTime::fromString(h, "HH:mm").isValid()
                              ? QTime::fromString(h, "HH:mm").hour()
                              : h.left(2).toInt();
        if      (heure >= 9  && heure < 11) parTranche[tranches[0]] += 1;
        else if (heure >= 11 && heure < 13) parTranche[tranches[1]] += 1;
        else if (heure >= 14 && heure < 16) parTranche[tranches[2]] += 1;
        else if (heure >= 16 && heure < 18) parTranche[tranches[3]] += 1;
        else                                parTranche[tranches[4]] += 1;

        if (!m.isEmpty())
            motifs[m] += 1;
    }
    if (s.total == 0)
        return s;

    auto pourcent = [&s](int n) { return qRound(100.0 * n / s.total); };

    // ---- Jours les plus demandés : du plus demandé au moins demandé ----
    for (auto it = jours.constBegin(); it != jours.constEnd(); ++it) {
        LigneStatRdv l;
        l.libelle = it.key();
        l.nombre = it.value();
        l.pourcentage = pourcent(it.value());
        s.parJour.append(l);
    }
    std::sort(s.parJour.begin(), s.parJour.end(),
              [](const LigneStatRdv &a, const LigneStatRdv &b) { return a.nombre > b.nombre; });
    if (!s.parJour.isEmpty())
        s.jourLePlusDemande = s.parJour.first().libelle;
    if (s.parJour.size() > 5)
        s.parJour.resize(5);                           // on n'affiche que les 5 premiers

    // ---- Heures les plus demandées : dans l'ordre des tranches ----
    for (const QString &t : tranches) {
        LigneStatRdv l;
        l.libelle = t;
        l.nombre = parTranche.value(t, 0);
        l.pourcentage = pourcent(l.nombre);
        s.parTranche.append(l);
    }
    int meilleure = 0;
    for (const LigneStatRdv &l : s.parTranche)
        if (l.nombre > meilleure && l.libelle != "Autres") {
            meilleure = l.nombre;
            s.trancheLaPlusDemandee = l.libelle;
        }

    // ---- Répartition par motif : une couleur fixe par motif ----
    const QMap<QString, QColor> couleurs = {
        {"Consultation", QColor("#2ECC71")},
        {"Vaccination",  QColor("#3498DB")},
        {"Contrôle",     QColor("#F39C12")},
        {"Urgence",      QColor("#E74C3C")}
    };
    int dominant = 0;
    for (const QString &motif : motifsDisponibles()) {
        LigneStatRdv l;
        l.libelle = motif;
        l.nombre = motifs.value(motif, 0);
        l.pourcentage = pourcent(l.nombre);
        l.couleur = couleurs.value(motif, QColor("#95A5A6"));
        s.parMotif.append(l);
        if (l.nombre > dominant) {
            dominant = l.nombre;
            s.motifDominant = motif;
        }
    }
    return s;
}

/* ##################################################################
 *  LES STATISTIQUES DESSINÉES (barres + camembert)
 *  Tout est dessiné à la main avec QPainter : aucune bibliothèque
 *  externe n'est nécessaire.
 * ################################################################## */

/* ==================================================================
 *  BarresRdv : classement en barres horizontales
 * ================================================================== */
BarresRdv::BarresRdv(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(150);
}

void BarresRdv::definirDonnees(const QVector<LigneStatRdv> &lignes)
{
    m_lignes = lignes;
    update();                       // demande un nouveau dessin
}

void BarresRdv::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    dessiner(p, rect());
}

QPixmap BarresRdv::image(const QSize &taille) const
{
    QPixmap px(taille);
    px.fill(Qt::white);
    QPainter p(&px);
    dessiner(p, QRect(QPoint(0, 0), taille));
    return px;
}

void BarresRdv::dessiner(QPainter &p, const QRect &zone) const
{
    p.setRenderHint(QPainter::Antialiasing, true);

    if (m_lignes.isEmpty()) {
        p.setPen(QColor(107, 128, 128));
        p.drawText(zone, Qt::AlignCenter, "Aucun rendez-vous à représenter");
        return;
    }

    QFont f = p.font();
    f.setPointSize(9);
    p.setFont(f);

    const int largeurLibelle = 92;      // colonne de gauche (nom du jour / tranche horaire)
    const int largeurValeur = 42;       // colonne de droite (pourcentage)
    const int hauteurLigne = qMin(30, qMax(20, zone.height() / qMax(1, m_lignes.size())));
    const int xBarre = zone.left() + largeurLibelle + 6;
    const int largeurPiste = zone.width() - largeurLibelle - largeurValeur - 18;

    int maxi = 1;                       // la barre la plus longue correspond au maximum
    for (const LigneStatRdv &l : m_lignes)
        maxi = qMax(maxi, l.pourcentage);

    int y = zone.top() + 4;
    for (const LigneStatRdv &l : m_lignes) {
        const QRect ligne(zone.left(), y, zone.width(), hauteurLigne);

        p.setPen(QColor(68, 88, 92));
        p.drawText(QRect(zone.left(), y, largeurLibelle, hauteurLigne),
                   Qt::AlignLeft | Qt::AlignVCenter, l.libelle);

        const int hauteurBarre = 9;
        const int yBarre = y + (hauteurLigne - hauteurBarre) / 2;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(232, 238, 238));                          // piste grise
        p.drawRoundedRect(QRect(xBarre, yBarre, largeurPiste, hauteurBarre), 4, 4);

        const int largeurRemplie = qRound(double(largeurPiste) * l.pourcentage / maxi);
        p.setBrush(QColor(42, 140, 134));                           // barre verte
        p.drawRoundedRect(QRect(xBarre, yBarre, qMax(4, largeurRemplie), hauteurBarre), 4, 4);

        p.setPen(QColor(23, 54, 58));
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRect(ligne.right() - largeurValeur, y, largeurValeur, hauteurLigne),
                   Qt::AlignRight | Qt::AlignVCenter, QString::number(l.pourcentage) + " %");
        f.setBold(false);
        p.setFont(f);

        y += hauteurLigne;
    }
}

/* ==================================================================
 *  CamembertRdv : répartition des rendez-vous par motif
 * ================================================================== */
CamembertRdv::CamembertRdv(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(180);
}

void CamembertRdv::definirDonnees(const QVector<LigneStatRdv> &parts)
{
    m_parts = parts;
    update();
}

int CamembertRdv::total() const
{
    int t = 0;
    for (const LigneStatRdv &l : m_parts)
        t += l.nombre;
    return t;
}

void CamembertRdv::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    dessiner(p, rect());
}

QPixmap CamembertRdv::image(const QSize &taille) const
{
    QPixmap px(taille);
    px.fill(Qt::white);
    QPainter p(&px);
    dessiner(p, QRect(QPoint(0, 0), taille));
    return px;
}

void CamembertRdv::dessiner(QPainter &p, const QRect &zone) const
{
    p.setRenderHint(QPainter::Antialiasing, true);
    const int somme = total();

    if (somme == 0) {
        p.setPen(QColor(107, 128, 128));
        p.drawText(zone, Qt::AlignCenter, "Aucun rendez-vous à représenter");
        return;
    }

    // Légende à droite de l'anneau si la place le permet, sinon dessous
    const bool legendeACote = zone.width() >= 420;
    const int diametre = legendeACote
                             ? qMin(zone.height() - 10, zone.width() / 2)
                             : qMin(zone.width() - 20, zone.height() - 20 - 24 * m_parts.size());
    const QRect disque = legendeACote
                             ? QRect(zone.left() + 8, zone.top() + (zone.height() - diametre) / 2, diametre, diametre)
                             : QRect(zone.left() + (zone.width() - diametre) / 2, zone.top() + 6, diametre, diametre);

    int angleDepart = 90 * 16;                        // on commence en haut (Qt compte en 1/16 de degré)
    for (const LigneStatRdv &part : m_parts) {
        if (part.nombre <= 0)
            continue;
        const int etendue = qRound(360.0 * 16.0 * part.nombre / somme);
        p.setBrush(part.couleur);
        p.setPen(Qt::NoPen);
        p.drawPie(disque, angleDepart, -etendue);     // sens horaire
        angleDepart -= etendue;
    }

    // Trou central : c'est ce qui transforme le camembert en anneau
    const int trou = diametre / 2;
    const QRect centre(disque.center().x() - trou / 2 + 1, disque.center().y() - trou / 2 + 1, trou, trou);
    p.setBrush(Qt::white);
    p.setPen(Qt::NoPen);
    p.drawEllipse(centre);

    QFont f = p.font();
    f.setPointSize(9);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(23, 54, 58));
    p.drawText(centre, Qt::AlignCenter, QString("Total\n%1").arg(somme));

    // --- Légende : pastille de couleur, motif, pourcentage ---
    f.setPointSize(9);
    f.setBold(false);
    p.setFont(f);
    int y = legendeACote ? zone.top() + 20 : disque.bottom() + 18;
    const int xLegende = legendeACote ? disque.right() + 18 : zone.left() + 10;
    for (const LigneStatRdv &part : m_parts) {
        p.setBrush(part.couleur);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRect(xLegende, y - 9, 11, 11));

        p.setPen(QColor(45, 62, 62));
        p.drawText(xLegende + 18, y, part.libelle);
        f.setBold(true);
        p.setFont(f);
        p.setPen(QColor(23, 54, 58));
        p.drawText(QRect(xLegende + 18, y - 12, zone.right() - xLegende - 24, 16),
                   Qt::AlignRight | Qt::AlignVCenter, QString::number(part.pourcentage) + " %");
        f.setBold(false);
        p.setFont(f);
        y += 24;
    }
}

/* ##################################################################
 *  MÉTIER AVANCÉ : CALENDRIER DYNAMIQUE
 *
 *  Déplacer un rendez-vous, c'est le replanifier. Le glisser-déposer
 *  n'est que le geste ; le métier, ce sont les contrôles qui décident
 *  si le déplacement est accepté :
 *
 *      - on ne replanifie pas vers une date passée ;
 *      - on ne replanifie pas un rendez-vous annulé ou terminé ;
 *      - le nouveau créneau doit être libre, pour l'animal comme pour
 *        l'employé (c'est creneauOccupe() qui le dit déjà).
 *
 *  Refusé, le rendez-vous reste où il était et l'application explique
 *  pourquoi. Aucune nouvelle classe n'est créée : tout est ici.
 * ################################################################## */

QStringList Rendezvous::joursSemaine()
{
    // Semaine commençant le lundi, comme QDate::dayOfWeek() (1 = lundi)
    return {"Lun", "Mar", "Mer", "Jeu", "Ven", "Sam", "Dim"};
}

QString Rendezvous::libelleMois(int annee, int mois)
{
    /* Écrit en C++ plutôt que par TO_CHAR(date, 'MONTH') : le résultat
     * d'Oracle dépend de la langue de la session, celui-ci jamais. */
    static const char *MOIS[12] = {"Janvier", "Février", "Mars", "Avril", "Mai", "Juin",
                                   "Juillet", "Août", "Septembre", "Octobre", "Novembre", "Décembre"};
    if (mois < 1 || mois > 12)
        return QString::number(annee);
    return QString("%1 %2").arg(QString::fromUtf8(MOIS[mois - 1])).arg(annee);
}

bool Rendezvous::deplacable(const QString &statut)
{
    // Un rendez-vous annulé ou terminé appartient au passé : on n'y touche plus
    return statut != QString::fromUtf8("Annulé") && statut != QString::fromUtf8("Terminé");
}

QVector<QVariantMap> Rendezvous::calendrierDuMois(int annee, int mois)
{
    QVector<QVariantMap> lignes;

    const QDate premier(annee, mois, 1);
    if (!premier.isValid())
        return lignes;
    const QDate dernier(annee, mois, premier.daysInMonth());

    QSqlQuery q;
    q.prepare("SELECT r.IDRDV, r.DATERDV, r.HEURE, r.STATUT, r.MOTIF, a.NOM "
              "FROM RENDEZVOUS r LEFT JOIN ANIMAL a ON a.IDANIMAL = r.IDANIMAL "
              "WHERE r.DATERDV >= :debut AND r.DATERDV <= :fin "
              "ORDER BY r.DATERDV, r.HEURE, r.IDRDV");
    q.bindValue(":debut", premier);
    q.bindValue(":fin", dernier);
    if (!q.exec())
        return lignes;

    while (q.next()) {
        QVariantMap l;
        l["id"] = q.value(0).toInt();
        l["date"] = q.value(1).toDate();
        l["heure"] = q.value(2).toString();
        l["statut"] = q.value(3).toString();
        l["motif"] = q.value(4).toString().trimmed();
        const QString animal = q.value(5).toString().trimmed();
        l["animal"] = animal;

        // Ce qui tient dans une case : l'heure, puis l'animal (ou le motif)
        const QString quoi = animal.isEmpty() ? l["motif"].toString() : animal;
        l["libelle"] = quoi.isEmpty() ? l["heure"].toString()
                                      : QString("%1  %2").arg(l["heure"].toString(), quoi);
        lignes.append(l);
    }
    return lignes;
}

bool Rendezvous::replanifier(int idRdv, const QDate &nouvelleDate)
{
    m_erreur.clear();

    if (!nouvelleDate.isValid()) {
        m_erreur = "La date d'arrivée est invalide.";
        return false;
    }

    // On relit le rendez-vous : on ne fait jamais confiance à ce que la fenêtre croit savoir
    if (!charger(idRdv)) {
        m_erreur = "Rendez-vous introuvable (il a peut-être été supprimé).";
        return false;
    }

    if (date == nouvelleDate) {
        m_erreur = "Le rendez-vous est déjà à cette date.";
        return false;
    }
    if (!deplacable(statut)) {
        m_erreur = QString("Ce rendez-vous est « %1 » : il ne peut plus être déplacé.").arg(statut);
        return false;
    }
    if (nouvelleDate < QDate::currentDate()) {
        m_erreur = "On ne peut pas déplacer un rendez-vous vers une date passée.";
        return false;
    }
    if (nouvelleDate == QDate::currentDate()
        && QTime::fromString(heure, "HH:mm") < QTime::currentTime()) {
        m_erreur = QString("L'heure %1 est déjà passée aujourd'hui.").arg(heure);
        return false;
    }

    /* Contrôle du conflit : on place l'objet à la date d'arrivée et on
     * interroge creneauOccupe(), qui vérifie l'animal et l'employé. */
    const QDate ancienne = date;
    date = nouvelleDate;
    if (creneauOccupe()) {
        date = ancienne;                       // on remet l'objet dans son état d'origine
        m_erreur = QString("Le créneau du %1 à %2 est déjà pris pour cet animal ou cet employé.")
                       .arg(formaterDate(nouvelleDate), heure);
        return false;
    }

    QSqlQuery q;
    q.prepare("UPDATE RENDEZVOUS SET DATERDV = :date WHERE IDRDV = :id");
    q.bindValue(":date", nouvelleDate);
    q.bindValue(":id", idRdv);
    if (!q.exec()) {
        date = ancienne;
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    if (q.numRowsAffected() == 0) {
        date = ancienne;
        m_erreur = "Rendez-vous introuvable (il a peut-être été supprimé).";
        return false;
    }
    return true;
}

/* ==================================================================
 *  MÉTIER : CHANGEMENT DE STATUT DEPUIS LA CARTE ARDUINO
 *
 *  Le bouton de la carte compte les appuis ; c'est ici que le nombre
 *  d'appuis devient un statut. Le résultat dépend aussi du motif :
 *  un rendez-vous d'urgence ne peut pas être remis « En attente »,
 *  ses trois seules suites sont confirmé, terminé ou annulé.
 *
 *      motif ordinaire   1 clic -> Confirmé    3 clics -> Terminé
 *                        2 clics -> En attente 4 clics -> Annulé
 *      motif Urgence     1 clic -> Confirmé    3 clics -> Annulé
 *                        2 clics -> Terminé
 * ================================================================== */
QStringList Rendezvous::statutsAutorises(const QString &motif)
{
    if (motif.trimmed() == QString::fromUtf8("Urgence"))
        return {QString::fromUtf8("Confirmé"),
                QString::fromUtf8("Terminé"),
                QString::fromUtf8("Annulé")};

    return {QString::fromUtf8("Confirmé"),
            QString::fromUtf8("En attente"),
            QString::fromUtf8("Terminé"),
            QString::fromUtf8("Annulé")};
}

QString Rendezvous::statutSelonClics(const QString &motif, int nbClics)
{
    const QStringList choix = statutsAutorises(motif);
    if (nbClics <= 0 || choix.isEmpty())
        return QString();
    // au-delà du dernier statut, le comptage reboucle sur le premier
    return choix.at((nbClics - 1) % choix.size());
}

bool Rendezvous::changerStatut(int idRdv, const QString &nouveauStatut)
{
    m_erreur.clear();

    if (nouveauStatut.isEmpty()) {
        m_erreur = "Aucun statut ne correspond à ce nombre de clics.";
        return false;
    }
    if (!statutsDisponibles().contains(nouveauStatut)) {
        m_erreur = "Statut inconnu : " + nouveauStatut;
        return false;
    }
    if (!charger(idRdv))            // charger() renseigne déjà m_erreur
        return false;

    /* Un rendez-vous terminé ou annulé est clos : le bouton de la carte
     * ne doit pas le rouvrir. C'est la règle qui interdit déjà de le
     * déplacer dans le calendrier. */
    if (!deplacable(statut)) {
        m_erreur = QString("Le rendez-vous %1 est « %2 » : son statut n'est plus modifiable.")
                       .arg(formaterId(idRdv), statut);
        return false;
    }

    QSqlQuery q;
    q.prepare("UPDATE RENDEZVOUS SET STATUT = :statut WHERE IDRDV = :id");
    q.bindValue(":statut", nouveauStatut);
    q.bindValue(":id", idRdv);
    if (!q.exec()) {
        m_erreur = messageSql(q.lastError().text());
        return false;
    }
    if (q.numRowsAffected() == 0) {
        m_erreur = "Rendez-vous introuvable (il a peut-être été supprimé).";
        return false;
    }
    statut = nouveauStatut;         // l'objet reste cohérent avec la base
    return true;
}
