#include "fournisseur.h"
#include <QSqlError>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QFile>
#include <QTextStream>
#include <QPdfWriter>
#include <QPainter>
#include <QPageSize>
#include <QDesktopServices>
#include <QUrl>

static QString messageErreur(const QSqlError &err)
{
    return err.text().trimmed();
}

Fournisseur::Fournisseur()
    : idFournisseur(0), statut("Actif"), dateContrat(QDate::currentDate())
{
}

Fournisseur::Fournisseur(int id, const QString &nom, const QString &contact,
                         const QString &tel, const QString &email, const QString &adr,
                         const QString &type, const QString &statut,
                         const QDate &dateContrat)
    : idFournisseur(id), nom(nom.trimmed()), contact(contact.trimmed()),
      telephone(tel.trimmed()), email(email.trimmed()), adresse(adr.trimmed()),
      typeProduit(type.trimmed()), statut(statut.trimmed()),
      dateContrat(dateContrat.isValid() ? dateContrat : QDate::currentDate())
{
}

Fournisseur Fournisseur::depuisRequete(const QSqlQuery &q)
{
    Fournisseur f(
        q.value(0).toInt(),
        q.value(1).toString(),
        q.value(2).toString(),
        q.value(3).toString(),
        q.value(4).toString(),
        q.value(5).toString(),
        q.value(6).toString(),
        q.value(7).toString(),
        QDate::fromString(q.value(8).toString(), "yyyy-MM-dd")
    );
    return f;
}

// =====================================================================
//                       INITIALISATION DES TABLES
// =====================================================================
void Fournisseur::initialiserTables()
{
    QSqlQuery q;

    // Table TYPE_FOURNISSEUR si elle n'existe pas
    q.exec("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME = 'TYPE_FOURNISSEUR'");
    if (q.next() && q.value(0).toInt() == 0) {
        q.exec("CREATE TABLE TYPE_FOURNISSEUR (NOM_TYPE VARCHAR2(50) CONSTRAINT PK_TYPE_FOURNISSEUR PRIMARY KEY)");
        QStringList typesBase = {"Alimentation", "Accessoires", "Santé", "Hygiène", "Jouets"};
        for (const QString &t : typesBase) {
            QSqlQuery qi;
            qi.prepare("INSERT INTO TYPE_FOURNISSEUR (NOM_TYPE) VALUES (:t)");
            qi.bindValue(":t", t);
            qi.exec();
        }
    }

    // Table EVALUATION_FOURNISSEUR si elle n'existe pas
    q.exec("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME = 'EVALUATION_FOURNISSEUR'");
    if (q.next() && q.value(0).toInt() == 0) {
        q.exec("CREATE TABLE EVALUATION_FOURNISSEUR ("
               "IDEVALUATION NUMBER(10) CONSTRAINT PK_EVAL_FOURNISSEUR PRIMARY KEY, "
               "IDFOURNISSEUR NUMBER(8) CONSTRAINT FK_EVAL_FOURNISSEUR REFERENCES FOURNISSEUR(IDFOURNISSEUR) ON DELETE CASCADE, "
               "NOTE NUMBER(3,1) CONSTRAINT CK_EVAL_NOTE CHECK (NOTE >= 0.5 AND NOTE <= 5.0), "
               "COMMENTAIRE VARCHAR2(255), "
               "DATEEVAL DATE)");
    }
}

// =====================================================================
//                         CREATE : AJOUTER
// =====================================================================
bool Fournisseur::ajouter()
{
    QSqlQuery q;
    q.prepare("INSERT INTO FOURNISSEUR (IDFOURNISSEUR, NOM, CONTACT, TELEPHONE, EMAIL, "
              "ADRESSE, TYPEPRODUIT, STATUT, DATECONTRAT) "
              "VALUES (:id, :nom, :contact, :tel, :email, :adr, :type, :statut, "
              "TO_DATE(:datec, 'DD/MM/YYYY'))");

    q.bindValue(":id", idFournisseur);
    q.bindValue(":nom", nom);
    q.bindValue(":contact", contact);
    q.bindValue(":tel", telephone);
    q.bindValue(":email", email);
    q.bindValue(":adr", adresse);
    q.bindValue(":type", typeProduit);
    q.bindValue(":statut", statut.isEmpty() ? "Actif" : statut);
    q.bindValue(":datec", dateContrat.toString("dd/MM/yyyy"));

    const bool ok = q.exec();
    m_derniereErreur = ok ? QString() : messageErreur(q.lastError());
    return ok;
}

// =====================================================================
//                         READ : AFFICHER
// =====================================================================
QSqlQueryModel *Fournisseur::afficher(const QString &recherche,
                                     const QString &filtreType,
                                     int tri)
{
    auto *model = new QSqlQueryModel();

    static const QStringList ordres = {
        "F.IDFOURNISSEUR ASC",
        "UPPER(F.NOM) ASC",
        "NOTE_MOY DESC NULLS LAST",
        "F.DATECONTRAT DESC"
    };
    const QString ordre = ordres.value(tri, ordres.first());

    QString sql = "SELECT F.IDFOURNISSEUR, F.NOM, F.EMAIL, F.ADRESSE, "
                  "F.TYPEPRODUIT, "
                  "NVL((SELECT ROUND(AVG(E.NOTE), 1) FROM EVALUATION_FOURNISSEUR E WHERE E.IDFOURNISSEUR = F.IDFOURNISSEUR), 0) AS NOTE_MOY, "
                  "NVL((SELECT COUNT(*) FROM EVALUATION_FOURNISSEUR E WHERE E.IDFOURNISSEUR = F.IDFOURNISSEUR), 0) AS NB_AVIS, "
                  "CAST(NULL AS VARCHAR2(1)) AS ACTIONS, "
                  "F.TELEPHONE, F.CONTACT, F.STATUT, TO_CHAR(F.DATECONTRAT, 'DD/MM/YYYY') AS DATE_CONTRAT "
                  "FROM FOURNISSEUR F "
                  "WHERE (UPPER(F.NOM) LIKE UPPER(:rech) OR UPPER(F.EMAIL) LIKE UPPER(:rech) OR UPPER(F.ADRESSE) LIKE UPPER(:rech)) ";

    if (!filtreType.isEmpty() && filtreType != "Tous") {
        sql += " AND UPPER(F.TYPEPRODUIT) = UPPER(:ftype)";
    }
    sql += " ORDER BY " + ordre;

    QSqlQuery q;
    q.prepare(sql);
    q.bindValue(":rech", "%" + recherche.trimmed() + "%");
    if (!filtreType.isEmpty() && filtreType != "Tous") {
        q.bindValue(":ftype", filtreType.trimmed());
    }
    q.exec();

    model->setQuery(std::move(q));
    model->setHeaderData(0, Qt::Horizontal, QObject::tr("ID"));
    model->setHeaderData(1, Qt::Horizontal, QObject::tr("Fournisseur"));
    model->setHeaderData(2, Qt::Horizontal, QObject::tr("Email"));
    model->setHeaderData(3, Qt::Horizontal, QObject::tr("Localisation"));
    model->setHeaderData(4, Qt::Horizontal, QObject::tr("Type"));
    model->setHeaderData(5, Qt::Horizontal, QObject::tr("Note"));
    model->setHeaderData(6, Qt::Horizontal, QObject::tr("Avis"));
    model->setHeaderData(7, Qt::Horizontal, QObject::tr("Actions"));

    return model;
}

// =====================================================================
//                         UPDATE : MODIFIER
// =====================================================================
bool Fournisseur::modifier()
{
    QSqlQuery q;
    q.prepare("UPDATE FOURNISSEUR SET NOM = :nom, CONTACT = :contact, TELEPHONE = :tel, "
              "EMAIL = :email, ADRESSE = :adr, TYPEPRODUIT = :type, STATUT = :statut, "
              "DATECONTRAT = TO_DATE(:datec, 'DD/MM/YYYY') "
              "WHERE IDFOURNISSEUR = :id");

    q.bindValue(":nom", nom);
    q.bindValue(":contact", contact);
    q.bindValue(":tel", telephone);
    q.bindValue(":email", email);
    q.bindValue(":adr", adresse);
    q.bindValue(":type", typeProduit);
    q.bindValue(":statut", statut);
    q.bindValue(":datec", dateContrat.toString("dd/MM/yyyy"));
    q.bindValue(":id", idFournisseur);

    if (!q.exec()) {
        m_derniereErreur = messageErreur(q.lastError());
        return false;
    }
    m_derniereErreur.clear();
    return q.numRowsAffected() > 0;
}

// =====================================================================
//                         DELETE : SUPPRIMER
// =====================================================================
bool Fournisseur::supprimer(int id)
{
    QSqlQuery q;
    q.prepare("DELETE FROM FOURNISSEUR WHERE IDFOURNISSEUR = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        m_derniereErreur = messageErreur(q.lastError());
        return false;
    }
    m_derniereErreur.clear();
    return q.numRowsAffected() > 0;
}

// =====================================================================
//                         CHARGER / PROCHAIN ID
// =====================================================================
bool Fournisseur::chargerParId(int id)
{
    QSqlQuery q;
    q.prepare("SELECT IDFOURNISSEUR, NOM, CONTACT, TELEPHONE, EMAIL, "
              "ADRESSE, TYPEPRODUIT, STATUT, DATECONTRAT "
              "FROM FOURNISSEUR WHERE IDFOURNISSEUR = :id");
    q.bindValue(":id", id);
    if (!q.exec() || !q.next()) return false;
    *this = depuisRequete(q);
    return true;
}

bool Fournisseur::existe(int id)
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM FOURNISSEUR WHERE IDFOURNISSEUR = :id");
    q.bindValue(":id", id);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

int Fournisseur::prochainId()
{
    QSqlQuery q;
    q.prepare("SELECT NVL(MAX(IDFOURNISSEUR), 800) + 1 FROM FOURNISSEUR");
    if (q.exec() && q.next())
        return q.value(0).toInt();
    return 801;
}

// =====================================================================
//                         CONTRÔLE DE SAISIE
// =====================================================================
QStringList Fournisseur::controleSaisie(bool nouveau) const
{
    QStringList erreurs;
    static const QRegularExpression regNom("^[\\p{L}0-9 '()./&,-]{2,50}$");
    static const QRegularExpression regEmail("^[\\w\\.-]+@[\\w\\.-]+\\.[a-zA-Z]{2,}$");
    static const QRegularExpression regAdresse("^[\\p{L}0-9 '()./,-]{3,150}$");

    if (idFournisseur <= 0)
        erreurs << "L'ID du fournisseur doit être un entier positif.";
    if (!regNom.match(nom).hasMatch())
        erreurs << "Le nom doit comporter entre 2 et 50 caractères valides.";
    if (!email.isEmpty() && !regEmail.match(email).hasMatch())
        erreurs << "L'adresse email n'a pas un format valide (ex: contact@fournisseur.com).";
    if (!adresse.isEmpty() && !regAdresse.match(adresse).hasMatch())
        erreurs << "La localisation doit comporter au moins 3 caractères.";
    if (typeProduit.trimmed().isEmpty())
        erreurs << "Veuillez attribuer un type au fournisseur.";

    return erreurs;
}

// =====================================================================
//                      GESTION DES TYPES DE FOURNISSEURS
// =====================================================================
QStringList Fournisseur::typesDisponibles()
{
    QStringList liste;
    QSqlQuery q("SELECT NOM_TYPE FROM TYPE_FOURNISSEUR ORDER BY NOM_TYPE ASC");
    while (q.next()) {
        liste << q.value(0).toString();
    }
    if (liste.isEmpty()) {
        liste << "Alimentation" << "Accessoires" << "Santé" << "Hygiène" << "Jouets";
    }
    return liste;
}

bool Fournisseur::ajouterType(const QString &nouveauType, QString &erreur)
{
    const QString typeNet = nouveauType.trimmed();
    if (typeNet.length() < 2 || typeNet.length() > 50) {
        erreur = "Le nom du type doit contenir entre 2 et 50 caractères.";
        return false;
    }
    if (typeExiste(typeNet)) {
        erreur = "Ce type de fournisseur existe déjà.";
        return false;
    }

    QSqlQuery q;
    q.prepare("INSERT INTO TYPE_FOURNISSEUR (NOM_TYPE) VALUES (:t)");
    q.bindValue(":t", typeNet);
    if (!q.exec()) {
        erreur = messageErreur(q.lastError());
        return false;
    }
    return true;
}

bool Fournisseur::typeExiste(const QString &type)
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM TYPE_FOURNISSEUR WHERE UPPER(NOM_TYPE) = UPPER(:t)");
    q.bindValue(":t", type.trimmed());
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

// =====================================================================
//                       SYSTÈME D'ÉVALUATION & ÉTOILES
// =====================================================================
int Fournisseur::genererIdEvaluation()
{
    // Génère un ID aléatoire à 6-8 chiffres unique
    int tentative = 0;
    while (tentative < 100) {
        int id = QRandomGenerator::global()->bounded(100000, 9999999);
        QSqlQuery q;
        q.prepare("SELECT COUNT(*) FROM EVALUATION_FOURNISSEUR WHERE IDEVALUATION = :id");
        q.bindValue(":id", id);
        if (q.exec() && q.next() && q.value(0).toInt() == 0) {
            return id;
        }
        tentative++;
    }
    return 100001;
}

bool Fournisseur::ajouterEvaluation(int idFournisseur, double note,
                                   const QString &commentaire, int idEval,
                                   QString &erreur)
{
    if (note < 0.5 || note > 5.0) {
        erreur = "La note doit être comprise entre 0.5 et 5.0 étoiles.";
        return false;
    }
    if (idEval <= 0) {
        idEval = genererIdEvaluation();
    }

    QSqlQuery q;
    q.prepare("INSERT INTO EVALUATION_FOURNISSEUR (IDEVALUATION, IDFOURNISSEUR, NOTE, COMMENTAIRE, DATEEVAL) "
              "VALUES (:ide, :idf, :note, :com, SYSDATE)");
    q.bindValue(":ide", idEval);
    q.bindValue(":idf", idFournisseur);
    q.bindValue(":note", note);
    q.bindValue(":com", commentaire.trimmed());

    if (!q.exec()) {
        erreur = messageErreur(q.lastError());
        return false;
    }
    return true;
}

double Fournisseur::noteMoyenne(int idFournisseur)
{
    QSqlQuery q;
    q.prepare("SELECT NVL(ROUND(AVG(NOTE), 1), 0) FROM EVALUATION_FOURNISSEUR WHERE IDFOURNISSEUR = :id");
    q.bindValue(":id", idFournisseur);
    if (q.exec() && q.next())
        return q.value(0).toDouble();
    return 0.0;
}

int Fournisseur::nombreEvaluations(int idFournisseur)
{
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM EVALUATION_FOURNISSEUR WHERE IDFOURNISSEUR = :id");
    q.bindValue(":id", idFournisseur);
    if (q.exec() && q.next())
        return q.value(0).toInt();
    return 0;
}

QList<EvaluationFournisseur> Fournisseur::listeEvaluations(int idFournisseur)
{
    QList<EvaluationFournisseur> liste;
    QSqlQuery q;
    q.prepare("SELECT IDEVALUATION, IDFOURNISSEUR, NOTE, COMMENTAIRE, DATEEVAL "
              "FROM EVALUATION_FOURNISSEUR WHERE IDFOURNISSEUR = :id ORDER BY DATEEVAL DESC");
    q.bindValue(":id", idFournisseur);
    if (q.exec()) {
        while (q.next()) {
            EvaluationFournisseur ev;
            ev.idEvaluation = q.value(0).toInt();
            ev.idFournisseur = q.value(1).toInt();
            ev.note = q.value(2).toDouble();
            ev.commentaire = q.value(3).toString();
            ev.dateEvaluation = q.value(4).toDateTime();
            liste << ev;
        }
    }
    return liste;
}

// =====================================================================
//                       LEADERBOARD / CLASSEMENT
// =====================================================================
QList<LeaderboardFournisseur> Fournisseur::obtenirLeaderboard()
{
    QList<LeaderboardFournisseur> classement;
    QSqlQuery q(
        "SELECT F.IDFOURNISSEUR, F.NOM, F.TYPEPRODUIT, "
        "NVL(ROUND(AVG(E.NOTE), 2), 0) AS MOY, COUNT(E.IDEVALUATION) AS NB "
        "FROM FOURNISSEUR F "
        "LEFT JOIN EVALUATION_FOURNISSEUR E ON F.IDFOURNISSEUR = E.IDFOURNISSEUR "
        "GROUP BY F.IDFOURNISSEUR, F.NOM, F.TYPEPRODUIT "
        "ORDER BY MOY DESC, NB DESC, F.NOM ASC"
    );

    int rang = 1;
    while (q.next()) {
        LeaderboardFournisseur item;
        item.rang = rang++;
        item.idFournisseur = q.value(0).toInt();
        item.nom = q.value(1).toString();
        item.typeProduit = q.value(2).toString();
        item.noteMoyenne = q.value(3).toDouble();
        item.nombreAvis = q.value(4).toInt();
        classement << item;
    }
    return classement;
}

// =====================================================================
//                            EXPORTS
// =====================================================================
bool Fournisseur::exporterPdf(const QString &chemin, const QString &recherche,
                             const QString &filtreType, int tri, QString &erreur)
{
    QFile fichier(chemin);
    if (!fichier.open(QIODevice::WriteOnly)) {
        erreur = "Impossible d'ouvrir le fichier en écriture.";
        return false;
    }

    QPdfWriter pdf(&fichier);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setResolution(300);

    QPainter painter(&pdf);
    int y = 300;

    // En-tête Pet Manager
    painter.setFont(QFont("Segoe UI", 18, QFont::Bold));
    painter.setPen(QColor("#2A8C86"));
    painter.drawText(200, y, "Pet Manager - Répertoire des Fournisseurs");
    y += 180;

    painter.setFont(QFont("Segoe UI", 10));
    painter.setPen(QColor("#6B8080"));
    painter.drawText(200, y, QString("Généré le %1 | Filtre : %2")
                                 .arg(QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm"))
                                 .arg(filtreType.isEmpty() ? "Tous" : filtreType));
    y += 260;

    // Ligne de séparation
    painter.setPen(QPen(QColor("#CFE5E3"), 2));
    painter.drawLine(200, y, 2250, y);
    y += 120;

    // En-têtes du tableau
    painter.setFont(QFont("Segoe UI", 10, QFont::Bold));
    painter.setPen(QColor("#17363A"));
    painter.drawText(200, y, "ID");
    painter.drawText(400, y, "Nom");
    painter.drawText(900, y, "Type");
    painter.drawText(1250, y, "Localisation");
    painter.drawText(1750, y, "Email");
    painter.drawText(2100, y, "Note");
    y += 60;
    painter.drawLine(200, y, 2250, y);
    y += 100;

    Fournisseur tmp;
    auto *model = tmp.afficher(recherche, filtreType, tri);
    painter.setFont(QFont("Segoe UI", 9));
    painter.setPen(Qt::black);

    for (int r = 0; r < model->rowCount(); ++r) {
        if (y > 3100) {
            pdf.newPage();
            y = 300;
        }

        const QString id = model->data(model->index(r, 0)).toString();
        const QString nom = model->data(model->index(r, 1)).toString();
        const QString email = model->data(model->index(r, 2)).toString();
        const QString adr = model->data(model->index(r, 3)).toString();
        const QString type = model->data(model->index(r, 4)).toString();
        const double note = model->data(model->index(r, 5)).toDouble();

        painter.drawText(200, y, id);
        painter.drawText(400, y, nom);
        painter.drawText(900, y, type);
        painter.drawText(1250, y, adr.left(22));
        painter.drawText(1750, y, email.left(20));
        painter.drawText(2100, y, note > 0 ? QString::number(note, 'f', 1) + " ★" : "-");

        y += 110;
    }

    delete model;
    painter.end();
    fichier.close();
    return true;
}

bool Fournisseur::exporterExcel(const QString &chemin, const QString &recherche,
                              const QString &filtreType, int tri, QString &erreur)
{
    // Format CSV compatible universellement avec Excel avec BOM UTF-8
    QFile fichier(chemin);
    if (!fichier.open(QIODevice::WriteOnly | QIODevice::Text)) {
        erreur = "Impossible d'écrire dans le fichier spécifié.";
        return false;
    }

    QTextStream out(&fichier);
    out.setGenerateByteOrderMark(true);

    // En-têtes CSV (séparateur point-virgule pour Excel français)
    out << "ID;Nom;Type;Localisation;Email;Telephone;Contact;Note Moyenne;Nombre Avis;Statut;Date Contrat\n";

    Fournisseur tmp;
    auto *model = tmp.afficher(recherche, filtreType, tri);

    for (int r = 0; r < model->rowCount(); ++r) {
        out << model->data(model->index(r, 0)).toString() << ";"
            << "\"" << model->data(model->index(r, 1)).toString() << "\";"
            << "\"" << model->data(model->index(r, 4)).toString() << "\";"
            << "\"" << model->data(model->index(r, 3)).toString() << "\";"
            << "\"" << model->data(model->index(r, 2)).toString() << "\";"
            << "\"" << model->data(model->index(r, 8)).toString() << "\";"
            << "\"" << model->data(model->index(r, 9)).toString() << "\";"
            << model->data(model->index(r, 5)).toString() << ";"
            << model->data(model->index(r, 6)).toString() << ";"
            << "\"" << model->data(model->index(r, 10)).toString() << "\";"
            << "\"" << model->data(model->index(r, 11)).toString() << "\"\n";
    }

    delete model;
    fichier.close();
    return true;
}
