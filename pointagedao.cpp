#include "pointagedao.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QDebug>
#include <QInputDialog>
#include <QMessageBox>

// Table POINTAGE (Oracle) - voir sql/creer_tables_oracle.sql

namespace {
const char *FORMAT_DATE_HEURE = "yyyy-MM-dd HH:mm:ss";
int s_attente = 0;            // employé qui attend l'association d'une carte (0 = aucun)
QString s_dernierMessage;
}

bool PointageDAO::employeExiste(int idEmploye)
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM employe WHERE idemploye = :id");
    q.bindValue(":id", idEmploye);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

QString PointageDAO::enregistrer(int idEmploye, const QDateTime &quand)
{
    // Dernier pointage de cet employé aujourd'hui -> on alterne ENTREE / SORTIE
    QSqlQuery dernier;
    dernier.prepare("SELECT type_pointage FROM ("
                    "  SELECT type_pointage FROM pointage "
                    "  WHERE id_employe = :id AND TRUNC(date_heure) = TO_DATE(:jour, 'YYYY-MM-DD') "
                    "  ORDER BY date_heure DESC, id DESC"
                    ") WHERE ROWNUM = 1");
    dernier.bindValue(":id", idEmploye);
    dernier.bindValue(":jour", quand.date().toString("yyyy-MM-dd"));

    QString type = "ENTREE";
    if (dernier.exec() && dernier.next() && dernier.value(0).toString() == "ENTREE")
        type = "SORTIE";

    QSqlQuery q;
    q.prepare("INSERT INTO pointage (id_employe, type_pointage, date_heure) "
              "VALUES (:id, :type, TO_DATE(:dh, 'YYYY-MM-DD HH24:MI:SS'))");
    q.bindValue(":id", idEmploye);
    q.bindValue(":type", type);
    q.bindValue(":dh", quand.toString(FORMAT_DATE_HEURE));
    if (!q.exec()) {
        qDebug() << "Erreur enregistrement pointage:" << q.lastError().text();
        return QString();
    }
    return type;
}

QList<Pointage> PointageDAO::obtenirDuJour(const QDate &jour)
{
    QList<Pointage> liste;
    QSqlQuery q;
    q.prepare("SELECT p.id, p.id_employe, e.nom, e.prenom, e.poste, p.type_pointage, "
              "TO_CHAR(p.date_heure, 'YYYY-MM-DD HH24:MI:SS') "
              "FROM pointage p LEFT JOIN employe e ON e.idemploye = p.id_employe "
              "WHERE TRUNC(p.date_heure) = TO_DATE(:jour, 'YYYY-MM-DD') "
              "ORDER BY p.date_heure ASC, p.id ASC");
    q.bindValue(":jour", jour.toString("yyyy-MM-dd"));
    if (!q.exec()) {
        qDebug() << "Erreur lecture pointages:" << q.lastError().text();
        return liste;
    }
    while (q.next()) {
        Pointage p;
        p.id = q.value(0).toInt();
        p.idEmploye = q.value(1).toInt();
        p.nom = q.value(2).toString();
        p.prenom = q.value(3).toString();
        p.poste = q.value(4).toString();
        p.type = q.value(5).toString();
        p.dateHeure = QDateTime::fromString(q.value(6).toString(), FORMAT_DATE_HEURE);
        liste.append(p);
    }
    return liste;
}

// ---------------------------------------------------------------- Cartes RFID
int PointageDAO::employeParUid(const QString &uid)
{
    QSqlQuery q;
    q.prepare("SELECT id_employe FROM carte_rfid WHERE uid = :uid");
    q.bindValue(":uid", uid);
    if (q.exec() && q.next())
        return q.value(0).toInt();
    return 0;
}

bool PointageDAO::associerCarte(const QString &uid, int idEmploye)
{
    QSqlQuery q;
    q.prepare("INSERT INTO carte_rfid (uid, id_employe) VALUES (:uid, :id)");
    q.bindValue(":uid", uid);
    q.bindValue(":id", idEmploye);
    if (!q.exec()) {
        qDebug() << "Erreur association carte:" << q.lastError().text();
        return false;
    }
    return true;
}

QString PointageDAO::nomEmploye(int idEmploye)
{
    QSqlQuery q;
    q.prepare("SELECT prenom || ' ' || nom FROM employe WHERE idemploye = :id");
    q.bindValue(":id", idEmploye);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return QString("employé %1").arg(idEmploye);
}

QString PointageDAO::traiterCarte(const QString &uidBrut, QWidget *parent)
{
    static bool occupe = false;          // une seule carte traitée à la fois (la boîte de dialogue est modale)
    const QString uid = uidBrut.trimmed().toUpper();
    if (occupe || uid.isEmpty())
        return QString();
    occupe = true;

    // Mode « association » (bouton Carte RFID) : cette carte est reliée à l'employé choisi
    if (s_attente > 0) {
        const int idCible = s_attente;
        s_attente = 0;
        QSqlQuery sup;
        sup.prepare("DELETE FROM carte_rfid WHERE uid = :uid");   // une carte ne désigne qu'un employé
        sup.bindValue(":uid", uid);
        sup.exec();
        occupe = false;
        if (!associerCarte(uid, idCible))
            s_dernierMessage = "Association impossible (erreur de base de données).";
        else
            s_dernierMessage = QString("Carte %1 associée à %2.").arg(uid, nomEmploye(idCible));
        return s_dernierMessage;
    }

    int id = employeParUid(uid);
    if (id <= 0) {
        // Carte jamais vue : on propose de l'associer à un employé (une seule fois)
        bool ok = false;
        id = QInputDialog::getInt(parent, "Nouvelle carte RFID",
                                  QString("Carte inconnue (UID %1).\nEntrez l'ID de l'employé à qui l'associer :").arg(uid),
                                  0, 0, 99999999, 1, &ok);
        if (!ok) {
            occupe = false;
            return QString("Carte inconnue : %1").arg(uid);
        }
        if (id <= 0 || !employeExiste(id) || !associerCarte(uid, id)) {
            QMessageBox::warning(parent, "Nouvelle carte RFID",
                                 "Employé introuvable ou association impossible : la carte n'a pas été enregistrée.");
            occupe = false;
            return QString("Carte inconnue : %1").arg(uid);
        }
    }

    const QString type = enregistrer(id);
    occupe = false;
    if (type.isEmpty())
        return QString("Pointage impossible (erreur de base de données)");
    return QString("Pointage : %1 - %2").arg(nomEmploye(id), type == "ENTREE" ? "entrée" : "sortie");
}

void PointageDAO::attendreCarte(int idEmploye) { s_attente = idEmploye; s_dernierMessage.clear(); }
bool PointageDAO::associationEnAttente() { return s_attente > 0; }
void PointageDAO::annulerAttente() { s_attente = 0; }
QString PointageDAO::dernierMessage() { return s_dernierMessage; }
