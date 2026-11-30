#include "animal.h"
#include "connection.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QSslSocket>
#include <QThread>
#include <QPointer>
#include <QStyle>
#include <QTableWidget>
#include <QTimer>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QDebug>
#include <QEasingCurve>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QShowEvent>
#include <QToolTip>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QDateEdit>
#include <QFrame>
#include <algorithm>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QtMath>
#include <cmath>

static QString s_erreur;
QString Animal::derniereErreur() { return s_erreur; }

// Construit un message lisible (les messages Oracle en français sortent souvent illisibles via ODBC)
static QString messageErreur(const QSqlQuery &q)
{
    if (!QSqlDatabase::database().isOpen())
        return "Base de donn\u00e9es non connect\u00e9e : la connexion Oracle a \u00e9chou\u00e9 au d\u00e9marrage "
               "(voir le premier message d'erreur, ou v\u00e9rifiez USER / PASSWORD dans connection.cpp).";
    const QSqlError e = q.lastError();
    const QString brut = e.databaseText() + " " + e.driverText() + " " + e.text();
    QString code;
    for (const char *c5 : {"00904", "00942", "01400", "02290", "02291", "02292", "12899", "00001", "01017"})
        if (brut.contains(QString("ORA-") + c5)) { code = c5; break; }

    QString lisible;
    if      (code == "00904") lisible = "Colonne introuvable dans la base : ex\u00e9cutez sql/migration_attributs_animal.sql (ou relancez base_commune_petmanager.sql).";
    else if (code == "00942") lisible = "Table introuvable (sch\u00e9ma PETMANAGER) : ex\u00e9cutez sql/base_commune_petmanager.sql.";
    else if (code == "01400") lisible = "Un champ obligatoire est vide.";
    else if (code == "02290") lisible = "Une valeur refus\u00e9e par une contrainte CHECK de la base (esp\u00e8ce, sexe, poids, statut ou temp\u00e9rature).";
    else if (code == "02291") lisible = "Cet animal n'existe pas dans la base.";
    else if (code == "02292") lisible = "Impossible de supprimer : cet animal a des rendez-vous. Supprimez d'abord ses rendez-vous.";
    else if (code == "12899") lisible = "Valeur trop longue pour la colonne.";
    else if (code == "00001") lisible = "Identifiant d\u00e9j\u00e0 existant.";
    else if (code == "01017") lisible = "Utilisateur ou mot de passe Oracle incorrect.";

    QString msg = lisible.isEmpty() ? QString("Erreur SQL non reconnue") : lisible;
    if (!code.isEmpty()) msg += QString("  [ORA-%1]").arg(code);
    if (lisible.isEmpty()) {
        // on garde seulement les caractères ASCII lisibles du message brut
        QString propre;
        for (const QChar ch : brut)
            if (ch.unicode() >= 32 && ch.unicode() < 127) propre += ch;
        propre = propre.simplified().left(250);
        msg += QString("\nRequete : %1\nCode natif : %2 | Detail : %3")
                   .arg(q.lastQuery().simplified().left(60), e.nativeErrorCode(), propre);
    }
    qWarning() << "Erreur SQL :" << brut << "| requete :" << q.lastQuery();
    return msg;
}

// utilisé par carnet.cpp : mémorise et renvoie le message lisible d'une requête en échec
QString erreurSql(const QSqlQuery &q) { s_erreur = messageErreur(q); return s_erreur; }
void effacerErreurSql() { s_erreur.clear(); }

// compatibilité Qt 5 / Qt 6 pour les évènements souris
static QPointF evPos(const QMouseEvent *e)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->position();
#else
    return e->localPos();
#endif
}
static QPoint evGlobal(const QMouseEvent *e)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->globalPosition().toPoint();
#else
    return e->globalPos();
#endif
}

// ------------------------------------------------------------ contrôle de saisie
QString Animal::controleSaisie() const
{
    static const QRegularExpression reNom(QStringLiteral("^[\\p{L}][\\p{L} '\\-]{1,29}$"));
    static const QRegularExpression reRace(QStringLiteral("^[\\p{L}][\\p{L}0-9 '\\-]{1,39}$"));

    if (!reNom.match(nom.trimmed()).hasMatch())
        return "Nom invalide : 2 à 30 lettres (espaces, ' et - autorisés, pas de chiffres).";
    if (espece != "Chien" && espece != "Chat" && espece != "Lapin")
        return "Veuillez choisir une espèce valide (Chien, Chat ou Lapin).";
    if (!reRace.match(race.trimmed()).hasMatch())
        return "Race invalide : 2 à 40 caractères (lettres, chiffres, espaces, ' et -).";
    if (sexe != "Femelle" && sexe != "Mâle")
        return "Veuillez choisir le sexe (Femelle ou Mâle).";
    if (!naissance.isValid() || naissance > QDate::currentDate())
        return "La date de naissance est invalide (elle ne peut pas être dans le futur).";
    if (naissance < QDate::currentDate().addYears(-40))
        return "La date de naissance est trop ancienne (plus de 40 ans).";
    if (poids <= 0 || poids > 200)
        return "Le poids doit être compris entre 0,1 et 200 kg.";
    if (statut != "En bonne santé" && statut != "Surveillance")
        return "Statut de santé invalide.";
    if (description.size() > 500)
        return "La description ne doit pas dépasser 500 caractères.";
    return QString();
}

// ------------------------------------------------------------ helpers id (UI "ANI001" <-> base 1)
static int idVersNombre(const QString &id) { return id.mid(3).toInt(); }
static QString nombreVersId(int n)         { return QString("ANI%1").arg(n, 3, 10, QChar('0')); }

// ------------------------------------------------------------ CREATE
bool Animal::ajouter()
{
    QSqlQuery q(QSqlDatabase::database());

    // nouvel identifiant = plus grand IDANIMAL + 1 (la table commune n'a pas de séquence)
    if (!q.exec("SELECT NVL(MAX(IDANIMAL), 0) + 1 FROM PETMANAGER.ANIMAL")) {
        s_erreur = messageErreur(q);
        return false;
    }
    if (!q.next()) {
        s_erreur = "Lecture du nouvel identifiant impossible.";
        return false;
    }
    const int num = q.value(0).toInt();
    id = nombreVersId(num);

    q.prepare("INSERT INTO PETMANAGER.ANIMAL (IDANIMAL, PHOTO, NOM, ESPECE, RACE, SEXE, "
              "DATENAISSANCE, POIDS, DESCRIPTION, STATUT) "
              "VALUES (:id, :photo, :nom, :espece, :race, :sexe, "
              "TO_DATE(:dn, 'YYYY-MM-DD'), :poids, :descr, :statut)");
    q.bindValue(":id", num);
    q.bindValue(":photo", photo);
    q.bindValue(":nom", nom.trimmed());
    q.bindValue(":espece", espece);
    q.bindValue(":race", race.trimmed());
    q.bindValue(":sexe", sexe);
    q.bindValue(":dn", naissance.toString("yyyy-MM-dd"));
    q.bindValue(":poids", poids);
    q.bindValue(":descr", description);
    q.bindValue(":statut", statut);
    if (!q.exec()) { s_erreur = messageErreur(q); return false; }
    return true;
}

// ------------------------------------------------------------ UPDATE
bool Animal::modifier() const
{
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("UPDATE PETMANAGER.ANIMAL SET PHOTO = :photo, NOM = :nom, ESPECE = :espece, RACE = :race, "
              "SEXE = :sexe, DATENAISSANCE = TO_DATE(:dn, 'YYYY-MM-DD'), POIDS = :poids, "
              "DESCRIPTION = :descr, STATUT = :statut WHERE IDANIMAL = :id");
    q.bindValue(":photo", photo);
    q.bindValue(":nom", nom.trimmed());
    q.bindValue(":espece", espece);
    q.bindValue(":race", race.trimmed());
    q.bindValue(":sexe", sexe);
    q.bindValue(":dn", naissance.toString("yyyy-MM-dd"));
    q.bindValue(":poids", poids);
    q.bindValue(":descr", description);
    q.bindValue(":statut", statut);
    q.bindValue(":id", idVersNombre(id));
    if (!q.exec()) { s_erreur = messageErreur(q); return false; }
    if (q.numRowsAffected() <= 0) { s_erreur = "Aucune ligne modifi\u00e9e (animal introuvable)."; return false; }
    return true;
}

// ------------------------------------------------------------ DELETE
bool Animal::supprimer(const QString &id)
{
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("DELETE FROM PETMANAGER.ANIMAL WHERE IDANIMAL = :id");
    q.bindValue(":id", idVersNombre(id));
    if (!q.exec()) {
        s_erreur = messageErreur(q);
        return false;
    }
    if (q.numRowsAffected() <= 0) { s_erreur = "Animal introuvable."; return false; }
    return true;
}

// ------------------------------------------------------------ READ
QVector<Animal> Animal::afficher()
{
    QVector<Animal> liste;
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("SELECT IDANIMAL, PHOTO, NOM, ESPECE, RACE, SEXE, "
              "TO_CHAR(DATENAISSANCE, 'YYYY-MM-DD'), POIDS, DESCRIPTION, STATUT, "
              "TEMPERATURE, ETATTEMP, TO_CHAR(DATETEMP, 'YYYY-MM-DD HH24:MI:SS'), "
              "TO_CHAR(DATEVACCIN, 'YYYY-MM-DD'), TO_CHAR(DATERAPPELVACCIN, 'YYYY-MM-DD'), "
              "TO_CHAR(DATEVERMIFUGE, 'YYYY-MM-DD'), EMAILPROPRIO "
              "FROM PETMANAGER.ANIMAL ORDER BY IDANIMAL");
    if (!q.exec()) { s_erreur = messageErreur(q); return liste; }
    while (q.next()) {
        Animal a;
        a.id          = nombreVersId(q.value(0).toInt());
        a.photo       = q.value(1).toString();
        a.nom         = q.value(2).toString();
        a.espece      = q.value(3).toString();
        a.race        = q.value(4).toString();
        a.sexe        = q.value(5).toString();
        a.naissance   = QDate::fromString(q.value(6).toString(), "yyyy-MM-dd");
        if (!a.naissance.isValid()) a.naissance = QDate::currentDate();
        a.poids       = q.value(7).toDouble();
        a.description = q.value(8).toString();
        a.statut      = q.value(9).isNull() ? QString("En bonne santé") : q.value(9).toString();
        a.aTemperature = !q.value(10).isNull();
        a.temperature  = q.value(10).toDouble();
        a.etatTemp     = q.value(11).toString();
        a.dateTemp     = QDateTime::fromString(q.value(12).toString(), "yyyy-MM-dd HH:mm:ss");
        a.dateVaccin   = QDate::fromString(q.value(13).toString(), "yyyy-MM-dd");
        a.rappelVaccin = QDate::fromString(q.value(14).toString(), "yyyy-MM-dd");
        a.dateVermifuge= QDate::fromString(q.value(15).toString(), "yyyy-MM-dd");
        a.emailProprio = q.value(16).toString();
        liste.append(a);
    }
    return liste;
}

// ------------------------------------------------------------ UPDATE : dernière température mesurée
bool Animal::modifierTemperature(double t, const QString &etat)
{
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("UPDATE PETMANAGER.ANIMAL SET TEMPERATURE = :t, ETATTEMP = :e, DATETEMP = SYSDATE WHERE IDANIMAL = :id");
    q.bindValue(":t", qRound(t * 100.0) / 100.0);
    q.bindValue(":e", etat);
    q.bindValue(":id", idVersNombre(id));
    if (!q.exec()) { s_erreur = messageErreur(q); return false; }
    if (q.numRowsAffected() <= 0) { s_erreur = "Animal introuvable."; return false; }
    aTemperature = true;
    temperature  = qRound(t * 100.0) / 100.0;
    etatTemp     = etat;
    dateTemp     = QDateTime::currentDateTime();
    return true;
}

// ------------------------------------------------------------ carnet de santé : contrôle de saisie + UPDATE
QString Animal::controleSante() const
{
    static const QRegularExpression reMail(QStringLiteral("^[A-Za-z0-9._%+\\-]+@[A-Za-z0-9.\\-]+\\.[A-Za-z]{2,}$"));
    const QDate today = QDate::currentDate();
    if (dateVaccin.isValid() && (dateVaccin > today || dateVaccin < today.addYears(-40)))
        return "La date du vaccin est invalide (pas dans le futur, moins de 40 ans).";
    if (rappelVaccin.isValid()) {
        if (!dateVaccin.isValid())            return "Renseignez la date du vaccin avant la date de rappel.";
        if (rappelVaccin < dateVaccin)        return "Le rappel doit \u00eatre apr\u00e8s la date du vaccin.";
        if (rappelVaccin > dateVaccin.addYears(10)) return "Le rappel est trop lointain (10 ans maximum).";
    }
    if (dateVermifuge.isValid() && (dateVermifuge > today || dateVermifuge < today.addYears(-40)))
        return "La date du vermifuge est invalide (pas dans le futur, moins de 40 ans).";
    if (!emailProprio.trimmed().isEmpty() && (emailProprio.size() > 100 || !reMail.match(emailProprio.trimmed()).hasMatch()))
        return "Adresse email invalide.";
    return QString();
}

static QString dateSql(const QDate &d)       // date validée par QDate : littéral SQL sûr, ou NULL
{
    return d.isValid() ? QString("TO_DATE('%1', 'YYYY-MM-DD')").arg(d.toString("yyyy-MM-dd")) : QString("NULL");
}

bool Animal::modifierSante() const
{
    QSqlQuery q(QSqlDatabase::database());
    q.prepare(QString("UPDATE PETMANAGER.ANIMAL SET DATEVACCIN = %1, DATERAPPELVACCIN = %2, DATEVERMIFUGE = %3, "
                      "EMAILPROPRIO = :mail WHERE IDANIMAL = :id")
                  .arg(dateSql(dateVaccin), dateSql(rappelVaccin), dateSql(dateVermifuge)));
    q.bindValue(":mail", emailProprio.trimmed());
    q.bindValue(":id", idVersNombre(id));
    if (!q.exec()) { s_erreur = messageErreur(q); return false; }
    if (q.numRowsAffected() <= 0) { s_erreur = "Animal introuvable."; return false; }
    return true;
}

// ------------------------------------------------------------ métiers
QVector<QPair<QString,int>> Animal::statParEspece()
{
    QVector<QPair<QString,int>> r;
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("SELECT ESPECE, COUNT(*) FROM PETMANAGER.ANIMAL GROUP BY ESPECE ORDER BY COUNT(*) DESC");
    if (q.exec())
        while (q.next()) r.append({q.value(0).toString(), q.value(1).toInt()});
    return r;
}

int Animal::nombreSurveillance()
{
    QSqlQuery q(QSqlDatabase::database());
    q.prepare("SELECT COUNT(*) FROM PETMANAGER.ANIMAL WHERE STATUT = :s");
    q.bindValue(":s", "Surveillance");
    return (q.exec() && q.next()) ? q.value(0).toInt() : 0;
}

// ------------------------------------------------------------ métier : poids moyen par race (SQL d'agrégation)
QHash<QString, QPair<double,int>> Animal::poidsMoyenParRace()
{
    QHash<QString, QPair<double,int>> r;
    QSqlQuery q(QSqlDatabase::database());
    // on ne compare que des adultes : un chiot pèse forcément moins que la moyenne de sa race
    q.prepare("SELECT UPPER(ESPECE), UPPER(TRIM(RACE)), AVG(POIDS), COUNT(*) FROM PETMANAGER.ANIMAL "
              "WHERE POIDS IS NOT NULL AND DATENAISSANCE <= ADD_MONTHS(TRUNC(SYSDATE), -12) "
              "GROUP BY UPPER(ESPECE), UPPER(TRIM(RACE))");
    if (q.exec())
        while (q.next())
            r.insert(q.value(0).toString() + "|" + q.value(1).toString(),
                     { q.value(2).toDouble(), q.value(3).toInt() });
    return r;
}

// ------------------------------------------------------------ métier : catégories d'âge
namespace {
struct SeuilsAge { const char *espece; const char *jeune; int finJeuneMois; int seniorMois; };
const SeuilsAge SEUILS_AGE[] = {
    { "Chien", "Chiot",    12,  84 },     // senior à 7 ans
    { "Chat",  "Chaton",   12, 120 },     // senior à 10 ans
    { "Lapin", "Lapereau",  8,  72 },     // senior à 6 ans
};
const SeuilsAge *seuilsPour(const QString &espece)
{
    for (const SeuilsAge &s : SEUILS_AGE)
        if (espece == QLatin1String(s.espece)) return &s;
    return nullptr;
}
QString ageTexte(int mois)
{
    if (mois < 24) return QString::number(mois) + " mois";
    return QString::number(mois / 12) + " ans";
}
QString pct1(double v) { return QString::number(v, 'f', 1).replace('.', ','); }
}

int Animal::ageMois() const
{
    if (!naissance.isValid()) return 0;
    const QDate t = QDate::currentDate();
    int m = (t.year() - naissance.year()) * 12 + (t.month() - naissance.month());
    if (t.day() < naissance.day()) --m;
    return qMax(0, m);
}

QString Animal::categorieAge() const
{
    const SeuilsAge *s = seuilsPour(espece);
    if (!s) return QStringLiteral("Adulte");
    const int m = ageMois();
    if (m < s->finJeuneMois) return QString::fromUtf8(s->jeune);
    if (m >= s->seniorMois) return QStringLiteral("Senior");
    return QStringLiteral("Adulte");
}

// ------------------------------------------------------------ métier : alertes
QVector<AlerteAnimal> Animal::alertes(const QVector<Animal> &tous)
{
    QVector<AlerteAnimal> res;
    const auto moyennes = poidsMoyenParRace();          // 1 seule requête SQL pour toutes les races
    const QDate today = QDate::currentDate();

    for (const Animal &a : tous) {
        const int m = a.ageMois();

        // --- 1) catégorie d'âge : « bientôt senior » (6 mois avant) / déjà senior
        if (const SeuilsAge *s = seuilsPour(a.espece)) {
            if (m >= s->seniorMois - 6 && m < s->seniorMois) {
                res.append({ a.id, a.nom, "age", "warn",
                    QString("%1 (%2, %3) sera <b>senior dans %4 mois</b> : pensez au bilan de santé et à une alimentation adaptée.")
                        .arg(a.nom, a.espece, ageTexte(m)).arg(s->seniorMois - m), s->seniorMois - m });
            } else if (m >= s->seniorMois) {
                res.append({ a.id, a.nom, "age", "info",
                    QString("%1 est <b>senior</b> (%2) : bilan de santé annuel conseillé.").arg(a.nom, ageTexte(m)), 100 });
            }
        }

        // --- 2) poids : écart >= 30 % par rapport à la moyenne des adultes de la même race (>= 3 animaux)
        if (m >= 12 && a.poids > 0) {
            const QString cle = a.espece.toUpper() + "|" + a.race.trimmed().toUpper();
            const auto it = moyennes.constFind(cle);
            if (it != moyennes.constEnd() && it.value().second >= 3 && it.value().first > 0) {
                const double moy = it.value().first;
                const double ecart = (a.poids - moy) / moy;
                if (qAbs(ecart) >= 0.30) {
                    res.append({ a.id, a.nom, "poids", "warn",
                        QString("%1 pèse <b>%2 kg</b> alors que la moyenne des %3 (%4) est de %5 kg : <b>%6 %7 %</b>.")
                            .arg(a.nom, pct1(a.poids), a.race.trimmed(), a.espece, pct1(moy),
                                 ecart > 0 ? QStringLiteral("+") : QStringLiteral("-"), QString::number(qRound(qAbs(ecart) * 100))),
                        int(qAbs(ecart) * -1000) });
                }
            }
        }

        // --- 3) anniversaires du mois
        if (a.naissance.isValid() && a.naissance.month() == today.month()) {
            const QDate d(today.year(), today.month(), qMin(a.naissance.day(), today.daysInMonth()));
            const int ans = today.year() - a.naissance.year();
            QString t;
            if (ans <= 0)           t = QString("%1 est <b>né(e) ce mois-ci</b> (le %2).").arg(a.nom, d.toString("dd/MM"));
            else if (d == today)    t = QString("\U0001F382 %1 fête son anniversaire <b>aujourd'hui</b> : %2 an(s) !").arg(a.nom).arg(ans);
            else if (d < today)     t = QString("%1 a fêté ses %2 an(s) le %3.").arg(a.nom).arg(ans).arg(d.toString("dd/MM"));
            else                    t = QString("%1 fêtera ses %2 an(s) le <b>%3</b>.").arg(a.nom).arg(ans).arg(d.toString("dd/MM"));
            res.append({ a.id, a.nom, "anniv", "info", t, d.day() });
        }
    }

    // --- 4) température anormale : dernière mesure des dernières 24 h (attribut de ANIMAL)
    for (const Animal &a : tous) {
        if (!a.aTemperature || !a.dateTemp.isValid() || a.dateTemp < QDateTime::currentDateTime().addDays(-1)) continue;
        const QString etat = MesureTemp::evaluer(a.espece, a.temperature);
        if (etat == "Normale") continue;
        const PlageTemp p = MesureTemp::plage(a.espece);
        res.append({ a.id, a.nom, "temp", "warn",
            QString("%1 : <b>%2 °C</b> (%3) mesuré à %4 — plage normale %5 – %6 °C.")
                .arg(a.nom, pct1(a.temperature), MesureTemp::libelleEtat(etat).toLower(),
                     a.dateTemp.toString("HH:mm"), pct1(p.min), pct1(p.max)), 0 });
    }

    // --- 5) rappel de vaccin en retard ou proche (carnet de santé)
    for (const Animal &a : tous) {
        if (!a.rappelVaccin.isValid()) continue;
        const int j = today.daysTo(a.rappelVaccin);
        if (j < 0)
            res.append({ a.id, a.nom, "soin", "warn",
                QString("%1 : <b>rappel de vaccin en retard de %2 jour(s)</b> (pr\u00e9vu le %3).")
                    .arg(a.nom).arg(-j).arg(a.rappelVaccin.toString("dd/MM/yyyy")), j });
        else if (j <= 7)
            res.append({ a.id, a.nom, "soin", "info",
                QString("%1 : rappel de vaccin dans <b>%2 jour(s)</b> (%3).")
                    .arg(a.nom).arg(j).arg(a.rappelVaccin.toString("dd/MM/yyyy")), 100 + j });
    }

    auto rang = [](const QString &t) { return t == "temp" ? 0 : t == "soin" ? 1 : t == "age" ? 2 : t == "poids" ? 3 : 4; };
    std::stable_sort(res.begin(), res.end(), [&](const AlerteAnimal &x, const AlerteAnimal &y) {
        if (rang(x.type) != rang(y.type)) return rang(x.type) < rang(y.type);
        return x.tri < y.tri;
    });
    return res;
}

// ------------------------------------------------------------ fenêtre « Alertes »
AlertesDialog::AlertesDialog(const QVector<AlerteAnimal> &alertes, QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Alertes");
    setStyleSheet("QDialog { background:#EEF7F5; }");
    resize(640, 560);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 14, 16, 14);
    lay->setSpacing(10);

    auto *titre = new QLabel(QString("\U0001F514  Alertes (%1)").arg(alertes.size()));
    titre->setStyleSheet("font-size:16px; font-weight:800; color:#1F5F54;");
    lay->addWidget(titre);

    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget;
    auto *cl = new QVBoxLayout(content);
    cl->setSpacing(6);
    area->setWidget(content);
    lay->addWidget(area, 1);

    if (alertes.isEmpty()) {
        auto *vide = new QLabel("Aucune alerte pour le moment \U0001F389");
        vide->setStyleSheet("color:#5B706B; padding:20px;");
        cl->addWidget(vide);
    }
    const struct { const char *type; const char *titre; } groupes[] = {
        { "temp",  "\U0001F321  Temp\u00e9rature anormale" },
        { "soin",  "\U0001F489  Rappels de soins en retard" },
        { "age",   "\u23F3  \u00c2ge et cat\u00e9gories" },
        { "poids", "\u2696  Poids \u00e0 surveiller" },
        { "anniv", "\U0001F382  Anniversaires du mois" },
    };
    for (const auto &g : groupes) {
        bool entete = false;
        for (const AlerteAnimal &a : alertes) {
            if (a.type != QLatin1String(g.type)) continue;
            if (!entete) {
                auto *h = new QLabel(QString::fromUtf8(g.titre));
                h->setStyleSheet("font-size:13px; font-weight:800; color:#1E2B30; padding-top:8px;");
                cl->addWidget(h);
                entete = true;
            }
            const bool warn = a.niveau == "warn";
            auto *l = new QLabel(a.texte);
            l->setWordWrap(true);
            l->setTextFormat(Qt::RichText);
            l->setStyleSheet(QString("background:%1; border:1px solid %2; border-radius:8px; padding:8px 10px; color:#243238;")
                                 .arg(warn ? "#FFF4DB" : "white", warn ? "#F0D28A" : "#DCEBE8"));
            cl->addWidget(l);
        }
    }
    cl->addStretch();

    auto *close = new QPushButton("Fermer");
    close->setObjectName("secondary");
    close->setCursor(Qt::PointingHandCursor);
    auto *hb = new QHBoxLayout;
    hb->addStretch();
    hb->addWidget(close);
    lay->addLayout(hb);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
}

// =====================================================================
// TEMPÉRATURE : capteur Arduino (USB) + historique Oracle + alerte email
// =====================================================================

// >>> À ADAPTER : compte qui envoie les emails d'alerte (SMTP, SSL port 465) <<<
// Gmail : activer la validation en 2 étapes, puis créer un « mot de passe d'application » (16 caractères).
static const char *SMTP_SERVEUR      = "smtp.gmail.com";
static const int   SMTP_PORT         = 465;
static const char *SMTP_UTILISATEUR  = "nessmatounsi408@gmail.com";
static const char *SMTP_MOT_DE_PASSE = "izowchqnfzxxrnvh";

// 38.5 -> "38,5"
static QString deg1(double t) { return QString::number(t, 'f', 1).replace('.', ','); }

// ------------------------------------------------------------ métier : plage normale selon l'espèce
PlageTemp MesureTemp::plage(const QString &espece)
{
    if (espece == "Chat")  return { 38.0, 39.2 };
    if (espece == "Lapin") return { 38.5, 40.0 };
    return { 37.5, 39.2 };                                   // Chien
}

QString MesureTemp::evaluer(const QString &espece, double t)
{
    const PlageTemp p = plage(espece);
    if (t > p.max) return QStringLiteral("Fievre");
    if (t < p.min) return QStringLiteral("Hypothermie");
    return QStringLiteral("Normale");
}

QString MesureTemp::libelleEtat(const QString &etat)
{
    if (etat == "Fievre")      return QStringLiteral("Fièvre");
    if (etat == "Hypothermie") return QStringLiteral("Hypothermie");
    return QStringLiteral("Normale");
}

QColor MesureTemp::couleurEtat(const QString &etat)
{
    if (etat == "Fievre")      return QColor("#C0392B");
    if (etat == "Hypothermie") return QColor("#1D4ED8");
    return QColor("#2E7D52");
}

QString MesureTemp::conseil(const QString &espece, double t)
{
    const PlageTemp p = plage(espece);
    if (t > p.max + 1.0)
        return QStringLiteral("Forte fièvre : mettez l'animal au frais, proposez de l'eau et contactez rapidement un vétérinaire.");
    if (t > p.max)
        return QStringLiteral("Fièvre légère : proposez de l'eau fraîche et recontrôlez dans 30 minutes.");
    if (t < p.min - 1.5)
        return QStringLiteral("Hypothermie marquée : réchauffez doucement l'animal et appelez un vétérinaire en urgence.");
    if (t < p.min)
        return QStringLiteral("Température basse : gardez l'animal au chaud et recontrôlez bientôt.");
    return QStringLiteral("Température normale pour cette espèce.");
}

// ------------------------------------------------------------ contrôle de saisie
QString MesureTemp::controleSaisie(double valeur)
{
    if (valeur < 20.0 || valeur > 50.0)
        return "Temp\u00e9rature hors des limites du capteur (20 \u00e0 50 \u00b0C).";
    return QString();
}

// ------------------------------------------------------------ métier : résumé de la séance
MesureTemp::Resume MesureTemp::resumer(const QVector<MesureTemp> &v)
{
    Resume r;
    if (v.isEmpty()) return r;
    r.nb = v.size();
    r.min = r.max = v.first().valeur;
    double somme = 0;
    for (const MesureTemp &m : v) {
        r.min = qMin(r.min, m.valeur);
        r.max = qMax(r.max, m.valeur);
        somme += m.valeur;
        if (m.etat != "Normale") ++r.anormales;
    }
    r.moyenne = somme / r.nb;
    return r;
}

// ------------------------------------------------------------ métier : prédiction de tendance
// compare la moyenne des 5 dernières mesures à celle des 5 précédentes (lissage du bruit du capteur)
QString MesureTemp::tendance(const QString &espece, const QVector<MesureTemp> &v)
{
    const int n = v.size();
    if (n < 10) return QString();
    double a = 0, b = 0;
    for (int i = n - 10; i < n - 5; ++i) a += v[i].valeur;
    for (int i = n - 5;  i < n;     ++i) b += v[i].valeur;
    a /= 5.0; b /= 5.0;
    const qint64 dt = v[n - 8].date.secsTo(v[n - 3].date);        // temps entre les milieux des 2 groupes
    if (dt <= 0) return QString();
    const double delta = b - a;
    const double parMin = delta / dt * 60.0;                       // °C par minute
    const PlageTemp p = plage(espece);
    auto duree = [](double minutes) {
        return minutes < 1.0 ? QString("moins d'une minute") : QString("environ %1 min").arg(qRound(minutes));
    };
    if (delta >= 0.3 && b <= p.max)
        return QString("Temp\u00e9rature en <b>hausse</b> (+%1 \u00b0C/min) : la limite de %2 \u00b0C serait atteinte dans %3.")
                   .arg(deg1(parMin), deg1(p.max), duree((p.max - b) / parMin));
    if (delta <= -0.3 && b >= p.min)
        return QString("Temp\u00e9rature en <b>baisse</b> (%1 \u00b0C/min) : la limite de %2 \u00b0C serait atteinte dans %3.")
                   .arg(deg1(parMin), deg1(p.min), duree((b - p.min) / -parMin));
    return QString();
}

// =====================================================================
// EmailSender : client SMTP minimal (connexion SSL directe, port 465)
// =====================================================================
namespace {
// lit une réponse SMTP (éventuellement sur plusieurs lignes "250-..." puis "250 ...") et vérifie son code
bool reponseSmtp(QSslSocket &s, int attendu, QString &log)
{
    while (true) {
        while (!s.canReadLine()) {
            if (!s.waitForReadyRead(8000)) {
                log = QStringLiteral("Délai dépassé : le serveur SMTP ne répond pas.");
                return false;
            }
        }
        const QString ligne = QString::fromUtf8(s.readLine()).trimmed();
        log = ligne;
        const bool derniere = ligne.size() < 4 || ligne.at(3) != QChar('-');
        if (derniere) {
            bool ok = false;
            const int code = ligne.left(3).toInt(&ok);
            return ok && code == attendu;
        }
    }
}

bool commandeSmtp(QSslSocket &s, const QByteArray &cmd, int attendu, QString &log)
{
    s.write(cmd + "\r\n");
    if (!s.waitForBytesWritten(8000)) {
        log = QStringLiteral("Envoi impossible vers le serveur SMTP.");
        return false;
    }
    return reponseSmtp(s, attendu, log);
}

// sujet encodé (accents, emojis) : =?UTF-8?B?....?=
QByteArray sujetEncode(const QString &s) { return "=?UTF-8?B?" + s.toUtf8().toBase64() + "?="; }
} // namespace

bool EmailSender::envoyer(const QString &destinataire, const QString &sujet,
                          const QString &corpsHtml, QString *erreur)
{
    auto echec = [&](const QString &msg) { if (erreur) *erreur = msg; return false; };

    const QString utilisateur = QString::fromUtf8(SMTP_UTILISATEUR);
    QString motDePasse = QString::fromUtf8(SMTP_MOT_DE_PASSE);
    motDePasse.remove(' ');
    if (utilisateur.contains("votre.adresse") || motDePasse.startsWith("xxxx"))
        return echec("Compte d'envoi non configuré : renseignez SMTP_UTILISATEUR et SMTP_MOT_DE_PASSE dans animal.cpp.");
    if (!QSslSocket::supportsSsl())
        return echec("SSL indisponible : installez « OpenSSL Toolkit » avec Qt Maintenance Tool (ou copiez libssl/libcrypto à côté du .exe).");

    QSslSocket s;
    s.connectToHostEncrypted(QString::fromUtf8(SMTP_SERVEUR), quint16(SMTP_PORT));
    if (!s.waitForEncrypted(8000))
        return echec("Connexion au serveur SMTP impossible : " + s.errorString());

    QString log;
    if (!reponseSmtp(s, 220, log))                                          return echec("Serveur SMTP : " + log);
    if (!commandeSmtp(s, "EHLO petmanager", 250, log))                      return echec("EHLO refusé : " + log);
    if (!commandeSmtp(s, "AUTH LOGIN", 334, log))                           return echec("AUTH refusé : " + log);
    if (!commandeSmtp(s, utilisateur.toUtf8().toBase64(), 334, log))        return echec("Utilisateur refusé : " + log);
    if (!commandeSmtp(s, motDePasse.toUtf8().toBase64(), 235, log))
        return echec("Authentification refusée (mot de passe d'application Gmail ?) : " + log);
    if (!commandeSmtp(s, "MAIL FROM:<" + utilisateur.toUtf8() + ">", 250, log)) return echec("Expéditeur refusé : " + log);
    if (!commandeSmtp(s, "RCPT TO:<" + destinataire.toUtf8() + ">", 250, log))  return echec("Destinataire refusé : " + log);
    if (!commandeSmtp(s, "DATA", 354, log))                                 return echec("DATA refusé : " + log);

    // corps en base64 (lignes de 76 caractères) : aucun souci d'accents ni de point en début de ligne
    const QByteArray b64 = corpsHtml.toUtf8().toBase64();
    QByteArray corps;
    for (int i = 0; i < b64.size(); i += 76) corps += b64.mid(i, 76) + "\r\n";

    QByteArray msg;
    msg += "From: Pet Manager <" + utilisateur.toUtf8() + ">\r\n";
    msg += "To: " + destinataire.toUtf8() + "\r\n";
    msg += "Subject: " + sujetEncode(sujet) + "\r\n";
    msg += "Date: " + QDateTime::currentDateTime().toString(Qt::RFC2822Date).toLatin1() + "\r\n";
    msg += "MIME-Version: 1.0\r\n";
    msg += "Content-Type: text/html; charset=UTF-8\r\n";
    msg += "Content-Transfer-Encoding: base64\r\n\r\n";
    msg += corps;
    msg += ".\r\n";
    s.write(msg);
    if (!s.waitForBytesWritten(8000)) return echec("Envoi du message impossible.");
    if (!reponseSmtp(s, 250, log))    return echec("Message refusé : " + log);

    s.write("QUIT\r\n");
    s.waitForBytesWritten(2000);
    s.disconnectFromHost();
    return true;
}

void EmailSender::envoyerAsync(QObject *contexte, const QString &destinataire, const QString &sujet,
                               const QString &corpsHtml, std::function<void(bool, QString)> fin)
{
    QPointer<QObject> garde(contexte);
    QThread *t = QThread::create([=] {
        QString err;
        const bool ok = EmailSender::envoyer(destinataire, sujet, corpsHtml, &err);
        QMetaObject::invokeMethod(qApp, [=] { if (garde && fin) fin(ok, err); }, Qt::QueuedConnection);
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

// =====================================================================
// TempChart : courbe en direct avec la zone normale en vert
// =====================================================================
TempChart::TempChart(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(190);
}

void TempChart::setPlage(const PlageTemp &p) { m_plage = p; update(); }

void TempChart::ajouter(double t)
{
    m_vals.append(t);
    while (m_vals.size() > MAX_POINTS) m_vals.removeFirst();
    update();
}

void TempChart::effacer() { m_vals.clear(); update(); }

void TempChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(rect());

    p.setPen(QPen(QColor("#DCEBE8"), 1));
    p.setBrush(Qt::white);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);

    QFont f = p.font();
    f.setPixelSize(11);
    p.setFont(f);

    if (m_vals.isEmpty()) {
        p.setPen(QColor("#6A7B80"));
        p.drawText(r, Qt::AlignCenter, QStringLiteral("En attente de mesures…"));
        return;
    }

    const QRectF plot = r.adjusted(46, 16, -18, -16);
    double lo = 35.0, hi = 42.0;                                   // échelle de base, élargie si besoin
    for (double v : std::as_const(m_vals)) {
        lo = qMin(lo, std::floor(v) - 0.5);
        hi = qMax(hi, std::ceil(v) + 0.5);
    }
    auto yOf = [&](double v) { return plot.bottom() - (v - lo) / (hi - lo) * plot.height(); };

    // --- zone normale (vert)
    const QRectF bande(plot.left(), yOf(m_plage.max), plot.width(), yOf(m_plage.min) - yOf(m_plage.max));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(47, 127, 115, 38));
    p.drawRect(bande);
    p.setPen(QColor("#2F7F73"));
    p.drawText(QRectF(plot.left() + 6, bande.top() + 2, 220, 16), Qt::AlignLeft | Qt::AlignVCenter,
               QString("Zone normale  %1 – %2 °C").arg(deg1(m_plage.min), deg1(m_plage.max)));

    // --- grille + axe Y
    for (int t = int(std::ceil(lo)); t <= int(std::floor(hi)); ++t) {
        const double y = yOf(t);
        p.setPen(QPen(QColor("#E3EDEB"), 1, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(QColor("#6A7B80"));
        p.drawText(QRectF(r.left(), y - 9, plot.left() - r.left() - 8, 18),
                   Qt::AlignRight | Qt::AlignVCenter, QString::number(t) + "°");
    }

    // --- positions : la mesure la plus récente est à droite, la courbe défile vers la gauche
    const int n = m_vals.size();
    const double pas = (plot.width() - 24) / (MAX_POINTS - 1);
    QVector<QPointF> pos;
    for (int i = 0; i < n; ++i)
        pos.append(QPointF(plot.right() - 12 - (n - 1 - i) * pas, yOf(m_vals[i])));

    // --- aire + courbe
    QPainterPath ligne;
    ligne.moveTo(pos[0]);
    for (int i = 1; i < n; ++i) ligne.lineTo(pos[i]);
    if (n > 1) {
        QPainterPath aire = ligne;
        aire.lineTo(pos.last().x(), plot.bottom());
        aire.lineTo(pos.first().x(), plot.bottom());
        aire.closeSubpath();
        QLinearGradient g(0, plot.top(), 0, plot.bottom());
        g.setColorAt(0.0, QColor(37, 99, 235, 70));
        g.setColorAt(1.0, QColor(37, 99, 235, 4));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawPath(aire);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#2563EB"), 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(ligne);

    // --- points : rouge/bleu = hors zone normale
    for (int i = 0; i < n; ++i) {
        const bool horsZone = m_vals[i] > m_plage.max || m_vals[i] < m_plage.min;
        const QColor c = horsZone ? (m_vals[i] > m_plage.max ? QColor("#C0392B") : QColor("#1D4ED8"))
                                  : QColor("#2F7F73");
        const double rad = (i == n - 1) ? 6.5 : 3.2;
        p.setBrush(i == n - 1 ? Qt::white : c);
        p.setPen(QPen(c, i == n - 1 ? 3 : 1));
        p.drawEllipse(pos[i], rad, rad);
    }
    // --- valeur de la dernière mesure
    QFont bf = p.font();
    bf.setBold(true);
    bf.setPixelSize(12);
    p.setFont(bf);
    p.setPen(QColor("#1E2B30"));
    p.drawText(QRectF(pos.last().x() - 40, pos.last().y() - 28, 80, 18), Qt::AlignCenter,
               deg1(m_vals.last()) + " °C");
}

// =====================================================================
// TemperatureDialog : fenêtre de surveillance en temps réel
// =====================================================================
namespace {
// carte blanche avec un titre ; "contenu" reçoit le layout à remplir
QFrame *carteTemp(const QString &titre, QVBoxLayout *&contenu)
{
    auto *f = new QFrame;
    f->setObjectName("tcarte");
    f->setStyleSheet("QFrame#tcarte { background:white; border:1px solid #DCEBE8; border-radius:12px; }");
    contenu = new QVBoxLayout(f);
    contenu->setContentsMargins(14, 12, 14, 12);
    contenu->setSpacing(8);
    auto *t = new QLabel(titre);
    t->setStyleSheet("font-size:11px; font-weight:800; color:#5B706B; border:none; background:transparent;");
    contenu->addWidget(t);
    return f;
}

QString styleBadge(const QString &etat)
{
    const bool fievre = etat == "Fievre", hypo = etat == "Hypothermie";
    return QString("background:%1; color:%2; border-radius:11px; padding:3px 10px; font-size:12px; font-weight:700;")
        .arg(QString(fievre ? "#FBDADA" : hypo ? "#DCE8FF" : "#D5F0DF"), MesureTemp::couleurEtat(etat).name());
}

bool emailValide(const QString &s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9._%+\\-]+@[A-Za-z0-9.\\-]+\\.[A-Za-z]{2,}$"));
    return re.match(s).hasMatch();
}

// corps HTML de l'email d'alerte
QString corpsAlerteHtml(const Animal &a, double t, const QString &etat, const MesureTemp::Resume &r)
{
    const PlageTemp p = MesureTemp::plage(a.espece);
    const QString col = MesureTemp::couleurEtat(etat).name();
    QString h;
    h += "<div style=\"font-family:Segoe UI,Arial,sans-serif;max-width:520px;margin:auto;"
         "border:1px solid #DCEBE8;border-radius:12px;overflow:hidden\">";
    h += "<div style=\"background:" + col + ";color:white;padding:14px 18px;font-size:18px;font-weight:bold\">"
         "🌡 Alerte température — " + a.nom.toHtmlEscaped() + "</div>";
    h += "<div style=\"padding:18px\">";
    h += "<div style=\"font-size:40px;font-weight:bold;color:" + col + "\">" + deg1(t) + " °C</div>";
    h += "<div style=\"font-size:15px;margin-bottom:12px\"><b>" + MesureTemp::libelleEtat(etat) + "</b> — plage normale pour un "
         + a.espece.toHtmlEscaped().toLower() + " : " + deg1(p.min) + " – " + deg1(p.max) + " °C</div>";
    h += "<table style=\"font-size:14px;border-collapse:collapse\">";
    h += "<tr><td style=\"padding:2px 14px 2px 0;color:#5B706B\">Animal</td><td>" + a.nom.toHtmlEscaped()
         + " (" + a.id + ")</td></tr>";
    h += "<tr><td style=\"padding:2px 14px 2px 0;color:#5B706B\">Espèce / race</td><td>" + a.espece.toHtmlEscaped()
         + " / " + a.race.toHtmlEscaped() + "</td></tr>";
    h += "<tr><td style=\"padding:2px 14px 2px 0;color:#5B706B\">Poids</td><td>" + deg1(a.poids) + " kg</td></tr>";
    h += "<tr><td style=\"padding:2px 14px 2px 0;color:#5B706B\">Mesure</td><td>"
         + QDateTime::currentDateTime().toString("dd/MM/yyyy à HH:mm") + "</td></tr>";
    if (r.nb > 0)
        h += "<tr><td style=\"padding:2px 14px 2px 0;color:#5B706B\">Dernières 24 h</td><td>" + QString::number(r.nb)
             + " mesures · min " + deg1(r.min) + " · max " + deg1(r.max) + " · moyenne " + deg1(r.moyenne)
             + " °C · " + QString::number(r.anormales) + " anormale(s)</td></tr>";
    h += "</table>";
    h += "<p style=\"background:#FFF4DB;border:1px solid #F0D28A;border-radius:8px;padding:10px 12px;font-size:14px\">"
         + MesureTemp::conseil(a.espece, t).toHtmlEscaped() + "</p>";
    h += "<p style=\"font-size:11px;color:#8A9A9E\">Message automatique envoyé par Pet Manager (Smart Pet Care). "
         "Il s'agit d'une aide à la surveillance, pas d'un diagnostic vétérinaire.</p>";
    h += "</div></div>";
    return h;
}
} // namespace

TemperatureDialog::TemperatureDialog(const Animal &animal, QWidget *parent)
    : QDialog(parent), m_animal(animal), m_plage(MesureTemp::plage(animal.espece))
{
    setWindowTitle("Température — " + animal.nom);
    setStyleSheet("QDialog { background:#EEF7F5; }");
    resize(940, 800);

    m_simTimer = new QTimer(this);
    m_simTimer->setInterval(1500);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto *titre = new QLabel(QString("\U0001F321  Surveillance de la température de <b>%1</b> (%2) — %3")
                                 .arg(animal.nom.toHtmlEscaped(), animal.id, animal.espece.toHtmlEscaped()));
    titre->setStyleSheet("font-size:16px; font-weight:800; color:#1F5F54;");
    root->addWidget(titre);

    // ---------------------------------------------------------------- valeur actuelle + courbe
    auto *haut = new QHBoxLayout;
    QVBoxLayout *cv = nullptr;
    QFrame *carteVal = carteTemp("TEMPÉRATURE ACTUELLE", cv);
    carteVal->setFixedWidth(270);
    m_valeur = new QLabel("--,- °C");
    m_valeur->setStyleSheet("font-size:44px; font-weight:800; color:#9AA9AD; border:none; background:transparent;");
    m_badge = new QLabel("● En attente");
    m_badge->setStyleSheet("background:#EEF4F3; color:#5B706B; border-radius:11px; padding:3px 10px; font-size:12px; font-weight:700;");
    m_verdict = new QLabel(QString("Plage normale (%1) : %2 – %3 °C.\nDémarrez la mesure pour commencer.")
                               .arg(animal.espece, deg1(m_plage.min), deg1(m_plage.max)));
    m_verdict->setWordWrap(true);
    m_verdict->setStyleSheet("font-size:12px; color:#3B4B50; border:none; background:transparent;");
    cv->addWidget(m_valeur);
    cv->addWidget(m_badge, 0, Qt::AlignLeft);
    cv->addWidget(m_verdict);
    m_tendance = new QLabel;
    m_tendance->setWordWrap(true);
    m_tendance->setTextFormat(Qt::RichText);
    m_tendance->setStyleSheet("font-size:12px; color:#B8860B; border:none; background:transparent;");
    m_tendance->hide();
    cv->addWidget(m_tendance);
    cv->addStretch();
    m_chart = new TempChart;
    m_chart->setPlage(m_plage);
    haut->addWidget(carteVal);
    haut->addWidget(m_chart, 1);
    root->addLayout(haut);

    // ---------------------------------------------------------------- simulation
    QVBoxLayout *cc = nullptr;
    QFrame *carteCapteur = carteTemp("SIMULATION DU CAPTEUR (D\u00c9MO)", cc);
    auto *g2 = new QHBoxLayout;
    m_btnStart = new QPushButton("\u25B6  D\u00e9marrer la mesure");
    m_btnStart->setObjectName("primary");
    m_btnFievre = new QPushButton("\U0001F525  Simuler une fi\u00e8vre");
    m_btnFievre->setObjectName("secondary");
    m_conn = new QLabel("\u25CF Arr\u00eat\u00e9");
    m_conn->setStyleSheet("color:#5B706B; border:none; background:transparent;");
    g2->addWidget(m_btnStart);
    g2->addWidget(m_btnFievre);
    g2->addWidget(m_conn, 1);
    cc->addLayout(g2);
    root->addWidget(carteCapteur);

    // ---------------------------------------------------------------- enregistrement + alerte email
    QVBoxLayout *ca = nullptr;
    QFrame *carteAlerte = carteTemp("ENREGISTREMENT ET ALERTE EMAIL", ca);
    auto *l1 = new QHBoxLayout;
    m_chkSave = new QCheckBox("Enregistrer dans la base toutes les");
    m_chkSave->setChecked(true);
    m_spinSave = new QSpinBox;
    m_spinSave->setRange(2, 600);
    m_spinSave->setValue(10);
    m_spinSave->setSuffix(" s");
    l1->addWidget(m_chkSave);
    l1->addWidget(m_spinSave);
    l1->addStretch();
    ca->addLayout(l1);
    auto *l2 = new QHBoxLayout;
    m_email = new QLineEdit;
    m_email->setPlaceholderText("Email du propriétaire ou du vétérinaire (ex. nom@exemple.com)");
    m_email->setText(!animal.emailProprio.isEmpty() ? animal.emailProprio
                     : QSettings("PetManager", "SmartPetCare").value("temperature/email").toString());
    auto *btnTest = new QPushButton("✉  Email de test");
    btnTest->setObjectName("secondary");
    l2->addWidget(m_email, 1);
    l2->addWidget(btnTest);
    ca->addLayout(l2);
    auto *l3 = new QHBoxLayout;
    m_chkMail = new QCheckBox("Envoyer un email si l'anomalie est confirmée (3 mesures de suite). Délai mini entre 2 emails :");
    m_chkMail->setChecked(true);
    m_spinDelai = new QSpinBox;
    m_spinDelai->setRange(1, 120);
    m_spinDelai->setValue(10);
    m_spinDelai->setSuffix(" min");
    l3->addWidget(m_chkMail);
    l3->addWidget(m_spinDelai);
    l3->addStretch();
    ca->addLayout(l3);
    m_mailStatus = new QLabel;
    m_mailStatus->setWordWrap(true);
    m_mailStatus->setStyleSheet("font-size:12px; color:#5B706B; border:none; background:transparent;");
    ca->addWidget(m_mailStatus);
    root->addWidget(carteAlerte);

    // ---------------------------------------------------------------- historique
    QVBoxLayout *ch = nullptr;
    QFrame *carteHisto = carteTemp("MESURES DE LA S\u00c9ANCE", ch);
    m_resume = new QLabel;
    m_resume->setStyleSheet("font-size:12px; color:#3B4B50; border:none; background:transparent;");
    ch->addWidget(m_resume);
    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({ "Date et heure", "Température", "État", "Source" });
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setMinimumHeight(130);
    ch->addWidget(m_table, 1);
    auto *lh = new QHBoxLayout;
    auto *btnActu = new QPushButton("Actualiser");
    btnActu->setObjectName("secondary");
    auto *btnVider = new QPushButton("\U0001F5D1  Vider la liste");
    btnVider->setObjectName("danger");
    auto *btnFermer = new QPushButton("Fermer");
    btnFermer->setObjectName("secondary");
    lh->addWidget(btnActu);
    lh->addWidget(btnVider);
    lh->addStretch();
    lh->addWidget(btnFermer);
    ch->addLayout(lh);
    root->addWidget(carteHisto, 1);

    // ---------------------------------------------------------------- connexions
    connect(m_btnStart, &QPushButton::clicked, this, [this] { demarrerArreter(); });
    connect(m_btnFievre, &QPushButton::clicked, this, [this] { basculerFievre(); });
    connect(btnTest, &QPushButton::clicked, this, [this] { envoyerTest(); });
    connect(btnActu, &QPushButton::clicked, this, [this] { actualiserHistorique(); });
    connect(btnVider, &QPushButton::clicked, this, [this] { viderHistorique(); });
    connect(btnFermer, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_simTimer, &QTimer::timeout, this, [this] { tickSimulation(); });
    connect(m_email, &QLineEdit::editingFinished, this, [this] {
        const QString mail = m_email->text().trimmed();
        QSettings("PetManager", "SmartPetCare").setValue("temperature/email", mail);
        if (emailValide(mail) && mail != m_animal.emailProprio) {      // mémorisé dans la table ANIMAL
            m_animal.emailProprio = mail;
            m_animal.modifierSante();
        }
    });

    majEtatBoutons();
    actualiserHistorique();
}

void TemperatureDialog::done(int r)
{
    arreter();                                    // ferme le port série proprement
    QDialog::done(r);
}

void TemperatureDialog::majEtatBoutons()
{
    m_btnFievre->setEnabled(m_actif);
    m_btnStart->setText(m_actif ? "\u25A0  Arr\u00eater la mesure" : "\u25B6  D\u00e9marrer la mesure");
    m_btnStart->setObjectName(m_actif ? "danger" : "primary");
    m_btnStart->style()->unpolish(m_btnStart);     // recharge le style (couleur du bouton)
    m_btnStart->style()->polish(m_btnStart);
}

void TemperatureDialog::demarrerArreter()
{
    if (m_actif) { arreter(); return; }
    m_fievreSimulee = false;
    m_btnFievre->setText("\U0001F525  Simuler une fi\u00e8vre");
    m_simValeur = (m_plage.min + m_plage.max) / 2.0;
    m_simTimer->start();
    m_actif = true;
    m_consecutifs = 0;
    m_chart->effacer();
    m_conn->setText("\u25CF Simulation en cours");
    m_conn->setStyleSheet("color:#2E7D52; font-weight:700; border:none; background:transparent;");
    majEtatBoutons();
}

void TemperatureDialog::arreter()
{
    if (m_simTimer) m_simTimer->stop();
    m_actif = false;
    if (m_conn && m_conn->text().startsWith("\u25CF")) {
        m_conn->setText("\u25CF Arr\u00eat\u00e9");
        m_conn->setStyleSheet("color:#5B706B; border:none; background:transparent;");
    }
    if (m_btnStart) majEtatBoutons();
}

// ------------------------------------------------------------ simulation (démo sans capteur)
void TemperatureDialog::tickSimulation()
{
    QRandomGenerator *rng = QRandomGenerator::global();
    const double normale = (m_plage.min + m_plage.max) / 2.0;
    const double cible = m_fievreSimulee ? m_plage.max + 1.4 : normale;
    m_simValeur += (cible - m_simValeur) * 0.25 + (rng->generateDouble() - 0.5) * 0.16;
    nouvelleMesure(m_simValeur);
}

void TemperatureDialog::basculerFievre()
{
    m_fievreSimulee = !m_fievreSimulee;
    m_btnFievre->setText(m_fievreSimulee ? "❄  Revenir à la normale" : "\U0001F525  Simuler une fièvre");
}

// ------------------------------------------------------------ cœur du métier : une nouvelle mesure arrive
void TemperatureDialog::nouvelleMesure(double brute)
{
    if (!m_actif) return;
    const double t = qRound(brute * 100.0) / 100.0;

    // 1) détection d'anomalie selon l'espèce
    const QString etat = MesureTemp::evaluer(m_animal.espece, t);
    const QString couleur = MesureTemp::couleurEtat(etat).name();
    m_valeur->setText(deg1(t) + " °C");
    m_valeur->setStyleSheet(QString("font-size:44px; font-weight:800; color:%1; border:none; background:transparent;").arg(couleur));
    m_badge->setText("● " + MesureTemp::libelleEtat(etat));
    m_badge->setStyleSheet(styleBadge(etat));
    m_verdict->setText(MesureTemp::conseil(m_animal.espece, t));
    m_chart->ajouter(t);

    const bool anormal = etat != "Normale";
    m_consecutifs = anormal ? m_consecutifs + 1 : 0;

    // 2) mesure gardée en mémoire (résumé + prédiction de tendance)
    const QDateTime maintenant = QDateTime::currentDateTime();
    MesureTemp mesure;
    mesure.valeur = t;
    mesure.date   = maintenant;
    mesure.etat   = etat;
    m_session.append(mesure);
    if (m_session.size() > 600) m_session.removeFirst();
    const QString tend = MesureTemp::tendance(m_animal.espece, m_session);
    m_tendance->setText(tend);
    m_tendance->setVisible(!tend.isEmpty());

    // 3) enregistrement dans Oracle : UPDATE des attributs TEMPERATURE / ETATTEMP / DATETEMP de l'animal
    //    (périodique, + toujours la 1re mesure anormale)
    const bool echeance = !m_dernierSave.isValid() || m_dernierSave.secsTo(maintenant) >= m_spinSave->value();
    if (m_chkSave->isChecked() && (echeance || (anormal && m_consecutifs == 1))) {
        m_dernierSave = maintenant;                               // pas de nouvel essai à chaque mesure
        const QString err = MesureTemp::controleSaisie(t);
        if (err.isEmpty() && m_animal.modifierTemperature(t, etat)) {
            actualiserHistorique();
        } else {
            m_conn->setText("⚠ Enregistrement impossible : " + (err.isEmpty() ? Animal::derniereErreur() : err));
            m_conn->setStyleSheet("color:#C0392B; font-weight:700; border:none; background:transparent;");
        }
    }

    // 4) alerte email si l'anomalie est confirmée
    if (anormal && m_consecutifs >= 3 && m_chkMail->isChecked())
        envoyerAlerte(t, etat);
}

void TemperatureDialog::envoyerAlerte(double t, const QString &etat)
{
    const QDateTime maintenant = QDateTime::currentDateTime();
    if (m_dernierMail.isValid() && m_dernierMail.secsTo(maintenant) < m_spinDelai->value() * 60)
        return;                                                   // trop tôt : un seul email par période
    const QString dest = m_email->text().trimmed();
    if (!emailValide(dest)) {
        m_mailStatus->setText("⚠ Anomalie détectée mais adresse email invalide : alerte non envoyée.");
        m_mailStatus->setStyleSheet("font-size:12px; color:#C0392B; font-weight:700; border:none; background:transparent;");
        return;
    }
    m_dernierMail = maintenant;       // même en cas d'échec : évite de figer l'interface à chaque mesure

    const QString sujet = QString("Alerte Pet Manager : %1 (%2) - %3 %4 °C")
                              .arg(m_animal.nom, m_animal.id, MesureTemp::libelleEtat(etat), deg1(t));
    const QString corps = corpsAlerteHtml(m_animal, t, etat, MesureTemp::resumer(m_session));

    m_mailStatus->setText("\u2709 Envoi de l'email d'alerte en cours\u2026");
    m_mailStatus->setStyleSheet("font-size:12px; color:#5B706B; border:none; background:transparent;");
    EmailSender::envoyerAsync(this, dest, sujet, corps, [this, dest, maintenant](bool ok, QString err) {
        if (ok) {
            m_mailStatus->setText("\u2709 Email d'alerte envoy\u00e9 \u00e0 " + dest + " \u00e0 " + maintenant.toString("HH:mm:ss") + ".");
            m_mailStatus->setStyleSheet("font-size:12px; color:#2E7D52; font-weight:700; border:none; background:transparent;");
        } else {
            m_mailStatus->setText("\u26A0 Email non envoy\u00e9 : " + err);
            m_mailStatus->setStyleSheet("font-size:12px; color:#C0392B; font-weight:700; border:none; background:transparent;");
        }
    });
}

void TemperatureDialog::envoyerTest()
{
    const QString dest = m_email->text().trimmed();
    if (!emailValide(dest)) {
        QMessageBox::warning(this, "Email", "Saisissez d'abord une adresse email valide.");
        return;
    }
    QSettings("PetManager", "SmartPetCare").setValue("temperature/email", dest);
    m_mailStatus->setText("\u2709 Envoi de l'email de test en cours\u2026");
    m_mailStatus->setStyleSheet("font-size:12px; color:#5B706B; border:none; background:transparent;");
    const QString nomEsc = m_animal.nom.toHtmlEscaped();
    const QString especeEsc = m_animal.espece.toHtmlEscaped();
    const QString destEsc = dest.toHtmlEscaped();

    // اعتمد درجة الحرارة المتاحة (أو بدّلها بمتغيّر القياس الحقيقي متاعك كان عندك متغير آخر)
    const double tempVal = m_animal.temperature;
    const QString tempStr = QString::number(tempVal, 'f', 1).replace('.', ',');

    // تقدير مبدئي لحالة الحرارة (للحيوانات العادية؛ يتعدّل تلقائياً حسب الفصيلة)
    const double seuilHaut = (m_animal.espece.toLower().contains("chat")) ? 39.2 : 39.2;
    const bool estAnormale = (tempVal > seuilHaut);

    const QString sujet = estAnormale
                              ? QString::fromUtf8("Alerte Température — %1 (%2 °C) | PetManager").arg(m_animal.nom, tempStr)
                              : QString::fromUtf8("Suivi Température — %1 (%2 °C) | PetManager").arg(m_animal.nom, tempStr);

    const QString couleurPrincipale = estAnormale ? "#B91C1C" : "#0F766E";
    const QString couleurFondBadge   = estAnormale ? "#FEF2F2" : "#F0FDFA";
    const QString couleurBordBadge   = estAnormale ? "#FECACA" : "#99F6E4";
    const QString statutTexte        = estAnormale
                                    ? QString::fromUtf8("Température élevée — Surveillance requise")
                                    : QString::fromUtf8("Température normale — État stable");

    const QString messageAction = estAnormale
                                      ? QString::fromUtf8(
                                            "Une élévation de température a été relevée chez <b>%1</b>. "
                                            "Nous vous invitons à <b>préparer votre animal</b> (carnet de santé, laisse ou caisse de transport) "
                                            "en prévision d'un contrôle ou d'une consultation vétérinaire si la hausse persiste. "
                                            "En attendant, maintenez-le au calme, dans un endroit frais, et mettez de l'eau fraîche à sa disposition."
                                            ).arg(nomEsc)
                                      : QString::fromUtf8(
                                            "La température relevée pour <b>%1</b> se situe dans une plage normale. "
                                            "Aucun signe d'alerte particulier n'est à signaler à cet instant. "
                                            "Continuez d'assurer son hydratation habituelle et un suivi régulier."
                                            ).arg(nomEsc);

    const QString corpsHtml = QString::fromUtf8(
                                  "<div style='font-family:Segoe UI,Helvetica,Arial,sans-serif;max-width:560px;margin:0 auto;"
                                  "background:#ffffff;border:1px solid #e5e7eb;border-radius:12px;overflow:hidden;'>"
                                  "<div style='background:%1;color:#ffffff;padding:20px 24px;'>"
                                  "<div style='font-size:11px;letter-spacing:1.2px;text-transform:uppercase;opacity:0.88;'>"
                                  "PetManager • Suivi Clinique &amp; Prévention"
                                  "</div>"
                                  "<h2 style='margin:6px 0 2px;font-size:20px;font-weight:600;'>"
                                  "Rapport de Température — %2"
                                  "</h2>"
                                  "<div style='font-size:13px;opacity:0.92;'>Espèce : %3</div>"
                                  "</div>"

                                  "<div style='padding:22px 24px;color:#1f2937;font-size:14px;line-height:1.6;'>"
                                  "<p style='margin:0 0 16px;'>Bonjour,</p>"

                                  "<div style='background:%4;border:1px solid %5;border-radius:10px;padding:14px 16px;margin-bottom:18px;'>"
                                  "<div style='font-size:12px;font-weight:700;color:%1;text-transform:uppercase;letter-spacing:0.5px;'>"
                                  "%6"
                                  "</div>"
                                  "<div style='font-size:26px;font-weight:700;color:#111827;margin-top:4px;'>"
                                  "%7 °C"
                                  "</div>"
                                  "</div>"

                                  "<p style='margin:0 0 18px;'>%8</p>"

                                  "<table style='width:100%%;border-collapse:collapse;font-size:13px;border-top:1px solid #f3f4f6;'>"
                                  "<tr>"
                                  "<td style='padding:8px 4px;color:#6b7280;border-bottom:1px solid #f3f4f6;'>Animal concerné</td>"
                                  "<td style='padding:8px 4px;color:#111827;font-weight:600;border-bottom:1px solid #f3f4f6;text-align:right;'>%2</td>"
                                  "</tr>"
                                  "<tr>"
                                  "<td style='padding:8px 4px;color:#6b7280;border-bottom:1px solid #f3f4f6;'>Température mesurée</td>"
                                  "<td style='padding:8px 4px;color:#111827;font-weight:600;border-bottom:1px solid #f3f4f6;text-align:right;'>%7 °C</td>"
                                  "</tr>"
                                  "<tr>"
                                  "<td style='padding:8px 4px;color:#6b7280;'>Adresse de notification</td>"
                                  "<td style='padding:8px 4px;color:#111827;font-weight:600;text-align:right;'>%9</td>"
                                  "</tr>"
                                  "</table>"
                                  "</div>"

                                  "<div style='background:#f9fafb;padding:14px 24px;border-top:1px solid #e5e7eb;"
                                  "font-size:12px;color:#6b7280;line-height:1.5;'>"
                                  "Notification générée par <b>PetManager</b>. Ce message a un rôle d'information et de suivi "
                                  "et ne remplace pas l'avis direct d'un vétérinaire."
                                  "</div>"
                                  "</div>"
                                  ).arg(
                                      couleurPrincipale,
                                      nomEsc,
                                      especeEsc,
                                      couleurFondBadge,
                                      couleurBordBadge,
                                      statutTexte,
                                      tempStr,
                                      messageAction,
                                      destEsc
                                      );

    EmailSender::envoyerAsync(this, dest, sujet, corpsHtml,
                              [this, dest](bool ok, QString err) {
                                  if (ok) {
                                      m_mailStatus->setText(QString::fromUtf8("\u2709 Rapport envoyé à %1.").arg(dest));
                                      m_mailStatus->setStyleSheet("font-size:12px; color:#2E7D52; font-weight:700; border:none; background:transparent;");
                                  } else {
                                      m_mailStatus->setText(QString::fromUtf8("\u26A0 Échec de l'envoi : %1").arg(err));
                                      m_mailStatus->setStyleSheet("font-size:12px; color:#C0392B; font-weight:700; border:none; background:transparent;");
                                  }
                              }
                              );
}

// ------------------------------------------------------------ historique
void TemperatureDialog::actualiserHistorique()
{
    const int nb = qMin(50, int(m_session.size()));
    m_table->setRowCount(nb);
    for (int i = 0; i < nb; ++i) {
        const MesureTemp &m = m_session[m_session.size() - 1 - i];        // les plus récentes d'abord
        const QString etat = MesureTemp::evaluer(m_animal.espece, m.valeur);
        auto *cTemp = new QTableWidgetItem(deg1(m.valeur) + " °C");
        auto *cEtat = new QTableWidgetItem(MesureTemp::libelleEtat(etat));
        cEtat->setForeground(MesureTemp::couleurEtat(etat));
        cTemp->setForeground(MesureTemp::couleurEtat(etat));
        m_table->setItem(i, 0, new QTableWidgetItem(m.date.toString("dd/MM/yyyy HH:mm:ss")));
        m_table->setItem(i, 1, cTemp);
        m_table->setItem(i, 2, cEtat);
        m_table->setItem(i, 3, new QTableWidgetItem("Simulation"));
    }
    const MesureTemp::Resume r = MesureTemp::resumer(m_session);
    if (r.nb == 0)
        m_resume->setText(Animal::derniereErreur().isEmpty()
                              ? "Aucune mesure dans cette s\u00e9ance. Derni\u00e8re valeur enregistr\u00e9e dans la base : "
                                + (m_animal.aTemperature ? deg1(m_animal.temperature) + " \u00b0C" : QString("aucune") )
                              : "⚠ " + Animal::derniereErreur());
    else
        m_resume->setText(QString("S\u00e9ance : <b>%1</b> mesures · min <b>%2</b> · max <b>%3</b> · moyenne <b>%4</b> °C · "
                                  "<b style='color:%5'>%6 anormale(s)</b>")
                              .arg(r.nb).arg(deg1(r.min), deg1(r.max), deg1(r.moyenne),
                                   QString(r.anormales > 0 ? "#C0392B" : "#2E7D52")).arg(r.anormales));
}

void TemperatureDialog::viderHistorique()
{
    m_session.clear();
    m_table->setRowCount(0);
    m_tendance->hide();
    actualiserHistorique();
}

// =====================================================================
// GRAPHIQUES (anciennement charts.cpp)
// =====================================================================
// ============================================================ utilitaires
static QColor mixColor(const QColor &a, const QColor &b, double t)
{
    return QColor(int(a.red()   + (b.red()   - a.red())   * t),
                  int(a.green() + (b.green() - a.green()) * t),
                  int(a.blue()  + (b.blue()  - a.blue())  * t));
}

// dégradé vert -> bleu -> violet (t entre 0 et 1)
static QColor gradColor(double t)
{
    const QColor c0("#2F7F73"), c1("#2563EB"), c2("#9333EA");
    t = qBound(0.0, t, 1.0);
    return t < 0.5 ? mixColor(c0, c1, t * 2.0) : mixColor(c1, c2, (t - 0.5) * 2.0);
}

static QVariantAnimation *makeAnim(QObject *parent)
{
    auto *a = new QVariantAnimation(parent);
    a->setDuration(700);
    a->setStartValue(0.0);
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::OutCubic);
    return a;
}

// ============================================================ ClickableFrame
ClickableFrame::ClickableFrame(QWidget *parent) : QFrame(parent)
{
    setCursor(Qt::PointingHandCursor);
}

void ClickableFrame::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(evPos(e).toPoint()))
        emit clicked();
    QFrame::mouseReleaseEvent(e);
}

// ============================================================ DonutChart
DonutChart::DonutChart(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    m_anim = makeAnim(this);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_progress = v.toDouble();
        update();
    });
}

void DonutChart::setData(const QVector<ChartSlice> &slices, const QString &centerCaption)
{
    m_slices.clear();
    for (const ChartSlice &s : slices)
        if (s.value > 0) m_slices.append(s);      // on ignore les parts vides
    m_caption = centerCaption;
    m_hover = -1;
    m_anim->stop();
    m_anim->start();
}

double DonutChart::total() const
{
    double t = 0;
    for (const ChartSlice &s : m_slices) t += s.value;
    return t;
}

QRectF DonutChart::pieRect(const QRectF &r) const
{
    const double side = qMax(60.0, qMin(r.height() - 40.0, r.width() * 0.48));
    return QRectF(r.left() + 18, r.top() + (r.height() - side) / 2.0 - 6, side, side);
}

QRectF DonutChart::legendRow(int i, const QRectF &r) const
{
    const QRectF pie = pieRect(r);
    const double lx = pie.right() + 30;
    const double rowH = 38;
    const double top = r.center().y() - (m_slices.size() * rowH) / 2.0 - 6;
    return QRectF(lx, top + i * rowH, qMax(80.0, r.right() - lx - 14), rowH - 6);
}

void DonutChart::paintChart(QPainter &p, const QRectF &r, int hover, double progress) const
{
    p.setRenderHint(QPainter::Antialiasing);
    const double tot = total();
    if (tot <= 0) {
        QFont f = p.font();
        f.setPixelSize(13);
        p.setFont(f);
        p.setPen(QColor("#6A7B80"));
        p.drawText(r, Qt::AlignCenter, QStringLiteral("Aucune donn\u00e9e \u00e0 afficher"));
        return;
    }

    const QRectF pie = pieRect(r);
    const QPointF c = pie.center();

    // --- les parts (sens horaire, départ à 12h)
    double startDeg = 90.0;
    for (int i = 0; i < m_slices.size(); ++i) {
        const double span = m_slices[i].value / tot * 360.0 * progress;
        const QRectF pr = (i == hover) ? pie.adjusted(-6, -6, 6, 6) : pie;
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(m_slices[i].color);
        p.drawPie(pr, int(startDeg * 16), int(-span * 16));
        startDeg -= span;
    }

    // --- le trou central
    const double hole = pie.width() * 0.60;
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(c, hole / 2.0, hole / 2.0);

    // --- texte au centre
    QString top, bottom;
    if (hover >= 0 && hover < m_slices.size()) {
        top = QString::number(qRound(m_slices[hover].value / tot * 100.0)) + " %";
        bottom = m_slices[hover].label;
    } else {
        top = QString::number(qRound(tot));
        bottom = m_caption;
    }
    QFont f = p.font();
    f.setBold(true);
    f.setPixelSize(qMax(14, int(pie.width() * 0.16)));
    p.setFont(f);
    p.setPen(QColor("#1E2B30"));
    p.drawText(QRectF(c.x() - hole / 2, c.y() - hole * 0.36, hole, hole * 0.42), Qt::AlignCenter, top);
    f.setBold(false);
    f.setPixelSize(qMax(10, int(pie.width() * 0.07)));
    p.setFont(f);
    p.setPen(QColor("#6A7B80"));
    p.drawText(QRectF(c.x() - hole / 2, c.y() + hole * 0.04, hole, hole * 0.22), Qt::AlignCenter, bottom);

    // --- la légende
    for (int i = 0; i < m_slices.size(); ++i) {
        const QRectF row = legendRow(i, r);
        if (i == hover) {
            QColor bg = m_slices[i].color;
            bg.setAlpha(30);
            p.setPen(Qt::NoPen);
            p.setBrush(bg);
            p.drawRoundedRect(row, 9, 9);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(m_slices[i].color);
        p.drawEllipse(QPointF(row.left() + 16, row.center().y()), 6, 6);

        QFont lf = p.font();
        lf.setPixelSize(13);
        lf.setBold(true);
        p.setFont(lf);
        p.setPen(QColor("#243238"));
        p.drawText(row.adjusted(34, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, m_slices[i].label);

        lf.setBold(false);
        p.setFont(lf);
        p.setPen(QColor("#5B706B"));
        const int pct = qRound(m_slices[i].value / tot * 100.0);
        p.drawText(row.adjusted(34, 0, -10, 0), Qt::AlignVCenter | Qt::AlignRight,
                   QString::number(int(m_slices[i].value)) + "   \u00b7   " + QString::number(pct) + " %");
    }
}

int DonutChart::sliceAt(const QPointF &pos) const
{
    const double tot = total();
    if (tot <= 0) return -1;
    const QRectF all(rect());
    const QRectF pie = pieRect(all);
    const QPointF c = pie.center();
    const double dx = pos.x() - c.x();
    const double dy = pos.y() - c.y();
    const double dist = std::sqrt(dx * dx + dy * dy);
    const double R = pie.width() / 2.0;

    if (dist <= R + 6 && dist >= R * 0.60) {
        const double ang = qRadiansToDegrees(std::atan2(-dy, dx));      // anti-horaire depuis 3h
        const double cw = std::fmod(90.0 - ang + 720.0, 360.0);         // horaire depuis 12h
        double acc = 0;
        for (int i = 0; i < m_slices.size(); ++i) {
            acc += m_slices[i].value / tot * 360.0;
            if (cw < acc) return i;
        }
        return m_slices.size() - 1;
    }
    for (int i = 0; i < m_slices.size(); ++i)            // survol de la légende
        if (legendRow(i, all).contains(pos)) return i;
    return -1;
}

void DonutChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    paintChart(p, QRectF(rect()), m_hover, m_progress);
    if (!m_slices.isEmpty()) {
        QFont f = p.font();
        f.setPixelSize(10);
        p.setFont(f);
        p.setPen(QColor("#98A8A5"));
        p.drawText(QRectF(rect()).adjusted(0, 0, -12, -4), Qt::AlignRight | Qt::AlignBottom,
                   QStringLiteral("Cliquez sur une part pour filtrer la liste"));
    }
}

void DonutChart::mouseMoveEvent(QMouseEvent *e)
{
    const int h = sliceAt(evPos(e));
    if (h != m_hover) {
        m_hover = h;
        update();
    }
    setCursor(h >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (h >= 0) {
        const double tot = total();
        const int pct = qRound(m_slices[h].value / tot * 100.0);
        QToolTip::showText(evGlobal(e),
                           m_slices[h].label + " : " + QString::number(int(m_slices[h].value))
                               + " (" + QString::number(pct) + " %)", this);
    } else {
        QToolTip::hideText();
    }
}

void DonutChart::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_hover >= 0 && m_hover < m_slices.size())
        emit sliceClicked(m_slices[m_hover].key);
}

void DonutChart::leaveEvent(QEvent *)
{
    if (m_hover != -1) {
        m_hover = -1;
        update();
    }
    QToolTip::hideText();
}

void DonutChart::showEvent(QShowEvent *)
{
    m_anim->stop();
    m_anim->start();
}

QPixmap DonutChart::snapshot(const QSize &size) const
{
    const int scale = 2;                                  // x2 pour un PDF net
    QPixmap pm(size * scale);
    pm.fill(Qt::white);
    QPainter p(&pm);
    p.scale(scale, scale);
    paintChart(p, QRectF(QPointF(0, 0), QSizeF(size)), -1, 1.0);
    return pm;
}

// ============================================================ LineChart
LineChart::LineChart(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
}

void LineChart::setData(const QVector<ChartPoint> &pts)
{
    m_pts = pts;
    m_hover = -1;
    update();
}

double LineChart::maxAxis(int &ticks) const
{
    double mx = 0;
    for (const ChartPoint &p : m_pts) mx = qMax(mx, p.value);
    int m = qMax(1, int(std::ceil(mx)));
    ticks = qMin(4, m);
    m = int(std::ceil(double(m) / ticks)) * ticks;
    return m;
}

QRectF LineChart::plotRect(const QRectF &r) const
{
    return r.adjusted(46, 22, -22, -36);
}

QPointF LineChart::pointPos(const QRectF &plot, int i, double maxV) const
{
    const int n = m_pts.size();
    const double inner = 18.0;
    const double x = (n == 1) ? plot.center().x()
                              : plot.left() + inner + i * (plot.width() - 2 * inner) / (n - 1);
    const double y = plot.bottom() - (maxV > 0 ? m_pts[i].value / maxV : 0.0) * plot.height();
    return QPointF(x, y);
}

void LineChart::paintChart(QPainter &p, const QRectF &r, int hover) const
{
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    f.setPixelSize(11);
    p.setFont(f);

    if (m_pts.isEmpty()) {
        p.setPen(QColor("#6A7B80"));
        p.drawText(r, Qt::AlignCenter, QStringLiteral("Aucune donn\u00e9e \u00e0 afficher"));
        return;
    }

    int ticks = 1;
    const double maxV = maxAxis(ticks);
    const QRectF plot = plotRect(r);
    const int n = m_pts.size();

    // --- grille + axe Y
    for (int t = 0; t <= ticks; ++t) {
        const double y = plot.bottom() - plot.height() * t / ticks;
        p.setPen(QPen(QColor("#E3EDEB"), 1, t == 0 ? Qt::SolidLine : Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(QColor("#6A7B80"));
        p.drawText(QRectF(r.left(), y - 9, plot.left() - r.left() - 8, 18),
                   Qt::AlignRight | Qt::AlignVCenter, QString::number(int(maxV * t / ticks)));
    }

    // --- positions
    QVector<QPointF> pos;
    for (int i = 0; i < n; ++i) pos.append(pointPos(plot, i, maxV));

    // --- axe X
    const int step = qMax(1, int(std::ceil(n / 8.0)));
    p.setPen(QColor("#6A7B80"));
    for (int i = 0; i < n; i += step)
        p.drawText(QRectF(pos[i].x() - 30, plot.bottom() + 8, 60, 18), Qt::AlignCenter, m_pts[i].label);

    // --- ligne de survol
    if (hover >= 0 && hover < n) {
        p.setPen(QPen(QColor("#B7CBC7"), 1, Qt::DashLine));
        p.drawLine(QPointF(pos[hover].x(), plot.top()), QPointF(pos[hover].x(), plot.bottom()));
    }

    // --- courbe lissée (Bézier)
    QPainterPath line;
    line.moveTo(pos[0]);
    for (int i = 0; i + 1 < n; ++i) {
        const QPointF p0 = i > 0 ? pos[i - 1] : pos[i];
        const QPointF p1 = pos[i];
        const QPointF p2 = pos[i + 1];
        const QPointF p3 = (i + 2 < n) ? pos[i + 2] : p2;
        QPointF c1 = p1 + (p2 - p0) / 6.0;
        QPointF c2 = p2 - (p3 - p1) / 6.0;
        c1.setY(qBound(plot.top(), c1.y(), plot.bottom()));
        c2.setY(qBound(plot.top(), c2.y(), plot.bottom()));
        line.cubicTo(c1, c2, p2);
    }

    // --- aire sous la courbe
    if (n > 1) {
        QPainterPath area = line;
        area.lineTo(pos.last().x(), plot.bottom());
        area.lineTo(pos.first().x(), plot.bottom());
        area.closeSubpath();
        QLinearGradient ag(0, plot.top(), 0, plot.bottom());
        ag.setColorAt(0.0, QColor(37, 99, 235, 90));
        ag.setColorAt(1.0, QColor(47, 127, 115, 6));
        p.setPen(Qt::NoPen);
        p.setBrush(ag);
        p.drawPath(area);
    }

    // --- trait en dégradé
    QLinearGradient lg(plot.left(), 0, plot.right(), 0);
    lg.setColorAt(0.0, gradColor(0.0));
    lg.setColorAt(0.5, gradColor(0.5));
    lg.setColorAt(1.0, gradColor(1.0));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QBrush(lg), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(line);

    // --- points colorés + valeurs
    for (int i = 0; i < n; ++i) {
        const QColor col = gradColor(n > 1 ? double(i) / (n - 1) : 0.0);
        const double rad = (i == hover) ? 7.5 : 5.5;
        p.setBrush(Qt::white);
        p.setPen(QPen(col, 3));
        p.drawEllipse(pos[i], rad, rad);
        if (n <= 12 || i == hover) {
            QFont vf = p.font();
            vf.setBold(true);
            vf.setPixelSize(12);
            p.setFont(vf);
            p.setPen(col.darker(115));
            p.drawText(QRectF(pos[i].x() - 20, pos[i].y() - 28, 40, 18), Qt::AlignCenter,
                       QString::number(int(m_pts[i].value)));
            vf.setBold(false);
            vf.setPixelSize(11);
            p.setFont(vf);
        }
    }
}

int LineChart::pointAt(const QPointF &pos) const
{
    if (m_pts.isEmpty()) return -1;
    int ticks = 1;
    const double maxV = maxAxis(ticks);
    const QRectF plot = plotRect(QRectF(rect()));
    int best = -1;
    double bestDx = 1e9;
    for (int i = 0; i < m_pts.size(); ++i) {
        const double dx = std::abs(pointPos(plot, i, maxV).x() - pos.x());
        if (dx < bestDx) {
            bestDx = dx;
            best = i;
        }
    }
    const double reach = m_pts.size() > 1 ? qMax(16.0, plot.width() / (2.0 * m_pts.size())) : 30.0;
    return bestDx <= reach ? best : -1;
}

void LineChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    paintChart(p, QRectF(rect()), m_hover);
}

void LineChart::mouseMoveEvent(QMouseEvent *e)
{
    const int h = pointAt(evPos(e));
    if (h != m_hover) {
        m_hover = h;
        update();
    }
    if (h >= 0) {
        const int v = int(m_pts[h].value);
        QToolTip::showText(evGlobal(e),
                           m_pts[h].label + " : " + QString::number(v)
                               + (v > 1 ? QStringLiteral(" animaux n\u00e9s") : QStringLiteral(" animal n\u00e9")), this);
    } else {
        QToolTip::hideText();
    }
}

void LineChart::leaveEvent(QEvent *)
{
    if (m_hover != -1) {
        m_hover = -1;
        update();
    }
    QToolTip::hideText();
}

QPixmap LineChart::snapshot(const QSize &size) const
{
    const int scale = 2;
    QPixmap pm(size * scale);
    pm.fill(Qt::white);
    QPainter p(&pm);
    p.scale(scale, scale);
    paintChart(p, QRectF(QPointF(0, 0), QSizeF(size)), -1);
    return pm;
}

// ============================================================ GaugeWidget
GaugeWidget::GaugeWidget(QWidget *parent) : QWidget(parent)
{
    m_anim = makeAnim(this);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_progress = v.toDouble();
        update();
    });
}

void GaugeWidget::setValue(int pct, bool valid)
{
    m_value = qBound(0, pct, 100);
    m_valid = valid;
    m_anim->stop();
    m_anim->start();
}

void GaugeWidget::showEvent(QShowEvent *)
{
    m_anim->stop();
    m_anim->start();
}

void GaugeWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const double w = qMax(100.0, qMin(width() - 40.0, (height() - 36.0) * 2.0));
    const QRectF r((width() - w) / 2.0, 14.0, w, w);
    const double pen = qMax(10.0, w * 0.075);
    const QRectF arc = r.adjusted(pen / 2, pen / 2, -pen / 2, -pen / 2);

    QColor col("#98A8A5");
    QString verdict = QStringLiteral("\u2014");
    if (m_valid) {
        if (m_value >= 80)      { col = QColor("#2E9E6B"); verdict = QStringLiteral("Excellent"); }
        else if (m_value >= 50) { col = QColor("#D97706"); verdict = QStringLiteral("Correct"); }
        else                    { col = QColor("#C0392B"); verdict = QStringLiteral("Critique"); }
    }

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#E2ECE9"), pen, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(arc, 180 * 16, -180 * 16);

    const double shown = m_valid ? m_value * m_progress : 0.0;
    if (shown > 0.5) {
        p.setPen(QPen(col, pen, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arc, 180 * 16, -int(shown * 1.8 * 16));
    }

    const QPointF c = arc.center();
    QFont f = font();
    f.setBold(true);
    f.setPixelSize(qMax(16, int(w * 0.17)));
    p.setFont(f);
    p.setPen(col);
    p.drawText(QRectF(c.x() - w / 2, c.y() - w * 0.27, w, w * 0.22), Qt::AlignCenter,
               m_valid ? QString::number(qRound(shown)) + " %" : QStringLiteral("\u2014"));

    f.setPixelSize(qMax(11, int(w * 0.065)));
    p.setFont(f);
    p.drawText(QRectF(c.x() - w / 2, c.y() - w * 0.03, w, w * 0.12), Qt::AlignCenter, verdict);
}

// =====================================================================
//  CARNET DE SANTÉ (ex-carnet.cpp, fusionné dans animal.cpp)
// =====================================================================
namespace {
QString fmt1(double v) { return QString::number(v, 'f', 1).replace('.', ','); }

bool emailOk(const QString &s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9._%+\\-]+@[A-Za-z0-9.\\-]+\\.[A-Za-z]{2,}$"));
    return re.match(s).hasMatch();
}

QFrame *carte(const QString &titre, QVBoxLayout *&contenu)
{
    auto *f = new QFrame;
    f->setObjectName("ccarte");
    f->setStyleSheet("QFrame#ccarte { background:white; border:1px solid #DCEBE8; border-radius:12px; }");
    contenu = new QVBoxLayout(f);
    contenu->setContentsMargins(14, 12, 14, 12);
    contenu->setSpacing(8);
    auto *t = new QLabel(titre);
    t->setStyleSheet("font-size:11px; font-weight:800; color:#5B706B; border:none; background:transparent;");
    contenu->addWidget(t);
    return f;
}
} // namespace

// =====================================================================
//  Score de santé intelligent
// =====================================================================
ScoreSante ScoreSante::calculer(const Animal &a, const QString &tendance)
{
    ScoreSante r;
    int s = 100;
    const QDate today = QDate::currentDate();

    // 1) température mesurée dans les dernières 24 h
    if (a.aTemperature && a.dateTemp.isValid() && a.dateTemp >= QDateTime::currentDateTime().addDays(-1)) {
        const QString etat = MesureTemp::evaluer(a.espece, a.temperature);
        if (etat != "Normale") {
            s -= 30;
            r.raisons << QString("Temp\u00e9rature actuelle anormale : <b>%1 \u00b0C</b> (%2) &minus;30")
                             .arg(fmt1(a.temperature), MesureTemp::libelleEtat(etat).toLower());
        }
    }
    // 2) prédiction de tendance (séance de mesure en cours)
    if (!tendance.isEmpty()) { s -= 10; r.raisons << tendance + " &minus;10"; }

    // 3) vaccin : rappel dépassé
    if (a.rappelVaccin.isValid() && a.rappelVaccin < today) {
        s -= 15;
        r.raisons << QString("Rappel de vaccin <b>en retard de %1 jour(s)</b> &minus;15").arg(a.rappelVaccin.daysTo(today));
    } else if (!a.dateVaccin.isValid()) {
        s -= 5;
        r.raisons << "Aucun vaccin enregistr\u00e9 dans le carnet &minus;5";
    }
    // 4) vermifuge ancien (> 4 mois)
    if (a.dateVermifuge.isValid() && a.dateVermifuge.daysTo(today) > 120) {
        s -= 5;
        r.raisons << QString("Dernier vermifuge il y a %1 jours &minus;5").arg(a.dateVermifuge.daysTo(today));
    }
    // 5) statut de santé
    if (a.statut == "Surveillance") { s -= 10; r.raisons << "Animal marqu\u00e9 \u00ab Surveillance \u00bb &minus;10"; }

    // 6) poids : écart >= 30 % par rapport à la moyenne des adultes de la même race (>= 3 animaux)
    if (a.ageMois() >= 12 && a.poids > 0) {
        const auto moy = Animal::poidsMoyenParRace();
        const auto it = moy.constFind(a.espece.toUpper() + "|" + a.race.trimmed().toUpper());
        if (it != moy.constEnd() && it.value().second >= 3 && it.value().first > 0) {
            const double ecart = (a.poids - it.value().first) / it.value().first;
            if (qAbs(ecart) >= 0.30) {
                s -= 10;
                r.raisons << QString("Poids \u00e9loign\u00e9 de la moyenne de la race (%1 pour cent) &minus;10").arg(qRound(ecart * 100));
            }
        }
    }
    // 7) âge
    if (a.categorieAge() == "Senior") { s -= 5; r.raisons << "Animal senior : suivi renforc\u00e9 &minus;5"; }

    r.score = qBound(0, s, 100);
    if (r.score >= 80)      { r.niveau = QString::fromUtf8("Bonne sant\u00e9");  r.couleur = QColor("#2E7D52"); }
    else if (r.score >= 50) { r.niveau = QString::fromUtf8("\u00c0 surveiller"); r.couleur = QColor("#B8860B"); }
    else                    { r.niveau = QString::fromUtf8("Critique");          r.couleur = QColor("#C0392B"); }
    if (r.raisons.isEmpty()) r.raisons << "Aucun point d'attention : temp\u00e9rature, carnet et poids sont en ordre.";
    return r;
}

// =====================================================================
//  Fenêtre « Carnet de santé »
// =====================================================================
CarnetDialog::CarnetDialog(const Animal &animal, QWidget *parent) : QDialog(parent), m_animal(animal)
{
    setWindowTitle("Carnet de sant\u00e9 \u2014 " + animal.nom);
    setStyleSheet("QDialog { background:#EEF7F5; }");
    resize(760, 600);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);
    auto *titre = new QLabel(QString("\U0001F4D2  Carnet de sant\u00e9 de <b>%1</b> (%2) \u2014 %3")
                                 .arg(animal.nom.toHtmlEscaped(), animal.id, animal.espece.toHtmlEscaped()));
    titre->setStyleSheet("font-size:16px; font-weight:800; color:#1F5F54;");
    root->addWidget(titre);

    // ---- score
    QVBoxLayout *cs = nullptr;
    QFrame *carteScore = carte("SCORE DE SANT\u00c9 INTELLIGENT", cs);
    auto *ligne = new QHBoxLayout;
    m_score = new QLabel("--");
    m_niveau = new QLabel;
    auto *colScore = new QVBoxLayout;
    colScore->addWidget(m_score);
    colScore->addWidget(m_niveau, 0, Qt::AlignLeft);
    colScore->addStretch();
    m_raisons = new QLabel;
    m_raisons->setTextFormat(Qt::RichText);
    m_raisons->setWordWrap(true);
    m_raisons->setStyleSheet("font-size:12px; color:#33454B; border:none; background:transparent;");
    ligne->addLayout(colScore);
    ligne->addSpacing(18);
    ligne->addWidget(m_raisons, 1);
    cs->addLayout(ligne);
    root->addWidget(carteScore);

    // ---- carnet (attributs de la table ANIMAL)
    QVBoxLayout *cf = nullptr;
    QFrame *carteForm = carte("VACCINS, VERMIFUGE ET CONTACT", cf);
    auto *g = new QGridLayout;
    const QDate today = QDate::currentDate();
    auto dateEdit = [](const QDate &d) {
        auto *e = new QDateEdit(d.isValid() ? d : QDate::currentDate());
        e->setCalendarPopup(true);
        e->setDisplayFormat("dd/MM/yyyy");
        return e;
    };
    m_chkVaccin = new QCheckBox("Dernier vaccin le :");
    m_dVaccin = dateEdit(animal.dateVaccin);
    m_dVaccin->setMaximumDate(today);
    m_chkRappel = new QCheckBox("Rappel de vaccin le :");
    m_dRappel = dateEdit(animal.rappelVaccin.isValid() ? animal.rappelVaccin : today.addDays(365));
    m_chkVermifuge = new QCheckBox("Dernier vermifuge le :");
    m_dVermifuge = dateEdit(animal.dateVermifuge);
    m_dVermifuge->setMaximumDate(today);
    m_chkVaccin->setChecked(animal.dateVaccin.isValid());
    m_chkRappel->setChecked(animal.rappelVaccin.isValid());
    m_chkVermifuge->setChecked(animal.dateVermifuge.isValid());
    m_dVaccin->setEnabled(m_chkVaccin->isChecked());
    m_dRappel->setEnabled(m_chkRappel->isChecked());
    m_dVermifuge->setEnabled(m_chkVermifuge->isChecked());
    m_email = new QLineEdit;
    m_email->setPlaceholderText("Email du propri\u00e9taire (alertes et rappels)");
    m_email->setText(!animal.emailProprio.isEmpty() ? animal.emailProprio
                     : QSettings("PetManager", "SmartPetCare").value("temperature/email").toString());
    g->addWidget(m_chkVaccin, 0, 0);    g->addWidget(m_dVaccin, 0, 1);
    g->addWidget(m_chkRappel, 1, 0);    g->addWidget(m_dRappel, 1, 1);
    g->addWidget(m_chkVermifuge, 2, 0); g->addWidget(m_dVermifuge, 2, 1);
    g->addWidget(new QLabel("Email :"), 3, 0); g->addWidget(m_email, 3, 1, 1, 2);
    g->setColumnStretch(2, 1);
    cf->addLayout(g);
    root->addWidget(carteForm);

    m_info = new QLabel;
    m_info->setWordWrap(true);
    m_info->setStyleSheet("font-size:12px; color:#5B706B;");
    root->addWidget(m_info);
    root->addStretch();

    auto *btnSave = new QPushButton("\U0001F4BE  Enregistrer");
    btnSave->setObjectName("primary");
    auto *btnMail = new QPushButton("\u2709  Envoyer le rappel par email");
    btnMail->setObjectName("secondary");
    auto *btnClose = new QPushButton("Fermer");
    btnClose->setObjectName("secondary");
    auto *hb = new QHBoxLayout;
    hb->addWidget(btnSave);
    hb->addWidget(btnMail);
    hb->addStretch();
    hb->addWidget(btnClose);
    root->addLayout(hb);

    connect(m_chkVaccin, &QCheckBox::toggled, m_dVaccin, &QWidget::setEnabled);
    connect(m_chkRappel, &QCheckBox::toggled, m_dRappel, &QWidget::setEnabled);
    connect(m_chkVermifuge, &QCheckBox::toggled, m_dVermifuge, &QWidget::setEnabled);
    // rappel proposé automatiquement : date du vaccin + 1 an
    connect(m_dVaccin, &QDateEdit::dateChanged, this, [this](const QDate &d) {
        m_chkRappel->setChecked(true);
        m_dRappel->setDate(d.addDays(365));
    });
    connect(btnSave, &QPushButton::clicked, this, [this] { enregistrer(); });
    connect(btnMail, &QPushButton::clicked, this, [this] { envoyerRappel(); });
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
    actualiserScore();
}

void CarnetDialog::actualiserScore()
{
    const ScoreSante sc = ScoreSante::calculer(m_animal);
    m_score->setText(QString::number(sc.score) + "<span style='font-size:16px'> / 100</span>");
    m_score->setStyleSheet(QString("font-size:44px; font-weight:800; color:%1; border:none; background:transparent;").arg(sc.couleur.name()));
    m_niveau->setText("\u25CF " + sc.niveau);
    m_niveau->setStyleSheet(QString("background:white; color:%1; border:1px solid %1; border-radius:11px; padding:3px 10px; font-weight:700;").arg(sc.couleur.name()));
    QString html;
    for (const QString &r : sc.raisons) html += "<div>\u2022 " + r + "</div>";
    m_raisons->setText(html);
}

bool CarnetDialog::lireFormulaire()
{
    m_animal.dateVaccin    = m_chkVaccin->isChecked()    ? m_dVaccin->date()    : QDate();
    m_animal.rappelVaccin  = m_chkRappel->isChecked()    ? m_dRappel->date()    : QDate();
    m_animal.dateVermifuge = m_chkVermifuge->isChecked() ? m_dVermifuge->date() : QDate();
    m_animal.emailProprio  = m_email->text().trimmed();
    const QString err = m_animal.controleSante();            // contrôle de saisie (classe Animal)
    if (!err.isEmpty()) { QMessageBox::warning(this, "Saisie invalide", err); return false; }
    return true;
}

void CarnetDialog::enregistrer()
{
    if (!lireFormulaire()) return;
    if (!m_animal.modifierSante()) {                         // UPDATE dans la table ANIMAL
        QMessageBox::critical(this, "Erreur Oracle", Animal::derniereErreur());
        return;
    }
    if (!m_animal.emailProprio.isEmpty())
        QSettings("PetManager", "SmartPetCare").setValue("temperature/email", m_animal.emailProprio);
    actualiserScore();
    m_info->setText("\u2714 Carnet enregistr\u00e9 dans la base.");
}

// rappel de vaccin / vermifuge par email (thread séparé : l'interface reste fluide)
void CarnetDialog::envoyerRappel()
{
    if (!lireFormulaire()) return;
    if (!emailOk(m_animal.emailProprio)) { QMessageBox::warning(this, "Email", "Saisissez une adresse email valide."); return; }

    const QDate today = QDate::currentDate();
    QStringList lignes;
    if (m_animal.rappelVaccin.isValid() && today.daysTo(m_animal.rappelVaccin) <= 7) {
        const int j = today.daysTo(m_animal.rappelVaccin);
        lignes << QString("<b>Vaccin</b> : %1 (%2)")
                      .arg(j < 0 ? QString("<b style='color:#C0392B'>en retard de %1 jour(s)</b>").arg(-j)
                                 : j == 0 ? QString("<b>aujourd'hui</b>") : QString("dans %1 jour(s)").arg(j),
                           m_animal.rappelVaccin.toString("dd/MM/yyyy"));
    }
    if (m_animal.dateVermifuge.isValid() && m_animal.dateVermifuge.daysTo(today) > 90)
        lignes << QString("<b>Vermifuge</b> : dernier il y a %1 jours, un nouveau traitement est conseill\u00e9.")
                      .arg(m_animal.dateVermifuge.daysTo(today));
    if (lignes.isEmpty()) {
        QMessageBox::information(this, "Rappels", "Aucun rappel \u00e0 envoyer : aucun soin n'est en retard ni pr\u00e9vu dans les 7 jours.");
        return;
    }
    m_animal.modifierSante();
    QString corps = "<div style=\"font-family:Segoe UI,Arial,sans-serif;max-width:520px;margin:auto;border:1px solid #DCEBE8;"
                    "border-radius:12px;overflow:hidden\"><div style=\"background:#2F7F73;color:white;padding:14px 18px;font-size:18px;"
                    "font-weight:bold\">\U0001F4D2 Rappels de sant\u00e9 \u2014 " + m_animal.nom.toHtmlEscaped() + "</div><div style=\"padding:18px\">"
                    "<p>Soins \u00e0 pr\u00e9voir pour <b>" + m_animal.nom.toHtmlEscaped() + "</b> :</p><ul>";
    for (const QString &l : lignes) corps += "<li>" + l + "</li>";
    corps += "</ul><p style=\"font-size:11px;color:#8A9A9E\">Message automatique Pet Manager (Smart Pet Care).</p></div></div>";
    const QString sujet = QString("Pet Manager : rappel de sant\u00e9 pour %1").arg(m_animal.nom);
    const QString dest = m_animal.emailProprio;

    m_info->setText("\u2709 Envoi du rappel en cours\u2026");
    EmailSender::envoyerAsync(this, dest, sujet, corps, [this, dest](bool ok, QString err) {
        m_info->setText(ok ? "\u2709 Rappel envoy\u00e9 \u00e0 " + dest + "." : "\u26A0 Email non envoy\u00e9 : " + err);
    });
}
