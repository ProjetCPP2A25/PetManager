#include "carnet.h"

#include <QCheckBox>
#include <QDateEdit>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QVBoxLayout>
#include <QtMath>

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
