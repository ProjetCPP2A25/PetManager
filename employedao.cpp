#include "employedao.h"

namespace {

// Colonnes lues, dans cet ordre (la date est convertie en texte pour ne pas dépendre du NLS Oracle)
const char *COLONNES =
    "idemploye, nom, prenom, email, telephone, poste, salaire, "
    "TO_CHAR(dateembauche, 'YYYY-MM-DD'), statut";

Employe depuis(const QSqlQuery &q) {
    return Employe(
        q.value(0).toInt(),
        q.value(1).toString(),
        q.value(2).toString(),
        q.value(3).toString(),
        q.value(4).toString(),
        q.value(5).toString(),
        q.value(6).toDouble(),
        QDate::fromString(q.value(7).toString(), "yyyy-MM-dd"),
        q.value(8).toString());
}

QList<Employe> lireListe(QSqlQuery &q, const char *contexte) {
    QList<Employe> liste;
    if (!q.exec()) {
        qDebug() << contexte << q.lastError().text();
        return liste;
    }
    while (q.next())
        liste.append(depuis(q));
    return liste;
}

} // namespace

bool EmployeDAO::ajouter(const Employe &employe) {
    // Table EMPLOYE de la base commune : IDEMPLOYE n'a pas d'auto-incrément, on prend MAX + 1
    QSqlQuery query;
    query.prepare("INSERT INTO employe (idemploye, nom, prenom, email, telephone, poste, salaire, dateembauche, statut) "
                  "VALUES ((SELECT NVL(MAX(idemploye), 0) + 1 FROM employe), "
                  ":nom, :prenom, :email, :telephone, :poste, :salaire, "
                  "TO_DATE(:dateEmbauche, 'YYYY-MM-DD'), :statut)");
    query.bindValue(":nom", employe.getNom());
    query.bindValue(":prenom", employe.getPrenom());
    query.bindValue(":email", employe.getEmail());
    query.bindValue(":telephone", employe.getTelephone());
    query.bindValue(":poste", employe.getPoste());
    query.bindValue(":salaire", employe.getSalaire());
    query.bindValue(":dateEmbauche", employe.getDateEmbauche().toString("yyyy-MM-dd"));
    query.bindValue(":statut", employe.getStatut());

    if (!query.exec()) {
        qDebug() << "Erreur ajout employé:" << query.lastError().text();
        return false;
    }
    return true;
}

bool EmployeDAO::modifier(const Employe &employe) {
    QSqlQuery query;
    query.prepare("UPDATE employe SET nom=:nom, prenom=:prenom, email=:email, telephone=:telephone, "
                  "poste=:poste, salaire=:salaire, dateembauche=TO_DATE(:dateEmbauche, 'YYYY-MM-DD'), "
                  "statut=:statut WHERE idemploye=:id");
    query.bindValue(":nom", employe.getNom());
    query.bindValue(":prenom", employe.getPrenom());
    query.bindValue(":email", employe.getEmail());
    query.bindValue(":telephone", employe.getTelephone());
    query.bindValue(":poste", employe.getPoste());
    query.bindValue(":salaire", employe.getSalaire());
    query.bindValue(":dateEmbauche", employe.getDateEmbauche().toString("yyyy-MM-dd"));
    query.bindValue(":statut", employe.getStatut());
    query.bindValue(":id", employe.getId());

    if (!query.exec()) {
        qDebug() << "Erreur modification employé:" << query.lastError().text();
        return false;
    }
    return true;
}

bool EmployeDAO::supprimer(int id) {
    QSqlQuery query;
    query.prepare("DELETE FROM employe WHERE idemploye = :id");
    query.bindValue(":id", id);

    if (!query.exec()) {
        qDebug() << "Erreur suppression employé:" << query.lastError().text();
        return false;
    }
    return true;
}

Employe EmployeDAO::obtenirParId(int id) {
    QSqlQuery query;
    query.prepare(QString("SELECT %1 FROM employe WHERE idemploye = :id").arg(COLONNES));
    query.bindValue(":id", id);

    if (query.exec() && query.next())
        return depuis(query);
    return Employe(); // employé vide si non trouvé
}

QList<Employe> EmployeDAO::obtenirTous() {
    QSqlQuery query;
    query.prepare(QString("SELECT %1 FROM employe ORDER BY idemploye DESC").arg(COLONNES));
    return lireListe(query, "Erreur récupération employés:");
}

QList<Employe> EmployeDAO::rechercherParNom(const QString &texte) {
    QSqlQuery query;
    const QString recherche = "%" + texte + "%";
    query.prepare(QString("SELECT %1 FROM employe "
                          "WHERE UPPER(nom) LIKE UPPER(:t1) OR UPPER(prenom) LIKE UPPER(:t2) "
                          "ORDER BY nom").arg(COLONNES));
    query.bindValue(":t1", recherche);
    query.bindValue(":t2", recherche);
    return lireListe(query, "Erreur recherche employés:");
}

QList<Employe> EmployeDAO::trierParPoste() {
    QSqlQuery query;
    query.prepare(QString("SELECT %1 FROM employe ORDER BY poste ASC, nom ASC").arg(COLONNES));
    return lireListe(query, "Erreur tri employés:");
}
