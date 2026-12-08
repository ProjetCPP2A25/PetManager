#include "gpetmanager.h"
#include "ui_gpetmanager.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QHeaderView>
#include <QScrollBar>
#include <QMessageBox>
#include <QInputDialog>
#include <QTableView>
#include <QAbstractItemView>
#include <QTableWidget>
#include <QSqlQueryModel>
#include <QItemSelectionModel>
#include <QMenu>
#include <QAction>
#include <QTimer>
#include <QLocale>
#include <QProgressBar>
#include <QFileDialog>
#include <QFile>
#include <QDesktopServices>
#include <QUrl>
#include <QStandardPaths>
#include <QComboBox>
#include <QPair>
#include <QStyledItemDelegate>
#include <QGraphicsDropShadowEffect>
#include <QRegularExpressionValidator>
#include <QApplication>
#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QFontMetrics>
#include <QPixmap>
#include <QStatusBar>
#include <algorithm>
#include <utility>              // std::as_const : évite la copie des conteneurs Qt dans les boucles
#include <cmath>

// --- Includes module Commandes ---
#include <QCompleter>
#include <QDateEdit>
#include <QDir>
#include <QFont>
#include <QIntValidator>
#include <QMouseEvent>
#include <QGuiApplication>
#include <QPageSize>
#include <QScreen>
#include <QStringList>
#include <QPdfWriter>
#include <QSignalBlocker>
#include <QStyle>
#include <functional>

// --- Includes module Rendez-vous ---
#include <QTimeEdit>
#include <QDrag>
#include <QMimeData>
#include <QDropEvent>
#include <QDragMoveEvent>
#include <QApplication>

// --- Includes module Animaux ---
#include <QButtonGroup>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QLineEdit>
#include <QMap>
#include <QMarginsF>
#include <QPageLayout>
#include <QScrollArea>
#include <QSqlDatabase>
#include <QStackedWidget>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QDateTime>
#include <QDebug>
#include <QRegularExpression>



// Raccourcit un texte trop long pour un petit emplacement
static QString raccourcir(const QString &texte, int max)
{
    return texte.length() <= max ? texte : texte.left(max - 1) + "…";
}

// Ce projet ne contient qu'une page : celle du module.
static const int PAGE_MODULE = 0;


// --- Module Rendez-vous : couleurs du statut et délégués du tableau ---
namespace {

// Couleurs du badge de statut (fond, texte)
struct CouleursStatutRdv { QString fond, texte; };
CouleursStatutRdv couleursStatutRdv(const QString &statut)
{
    if (statut == "En attente") return {"#FED7AA", "#9A3412"};
    if (statut == "Annulé")     return {"#FECDD3", "#9F1239"};
    if (statut == "Terminé")    return {"#E2E8F0", "#334155"};
    return {"#D1FAE5", "#065F46"};                            // Confirmé
}

/* Colonne « Statut » : badge arrondi coloré */
class StatutRdvDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyleOptionViewItem o(opt);
        initStyleOption(&o, idx);
        o.text.clear();                                         // fond / sélection seulement
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);

        const QString statut = idx.data(Qt::DisplayRole).toString();
        const CouleursStatutRdv cs = couleursStatutRdv(statut);
        const QRect r = opt.rect.adjusted(6, 9, -6, -9);

        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(cs.fond));
        p->drawRoundedRect(r, 9, 9);
        QFont f = opt.font;
        f.setBold(true);
        p->setFont(f);
        p->setPen(QColor(cs.texte));
        p->drawText(r, Qt::AlignCenter, statut);
        p->restore();
    }
};

/* Colonne « Actions » : icône crayon (modifier) et icône poubelle (supprimer), cliquables */
class ActionsRdvDelegate : public QStyledItemDelegate
{
public:
    std::function<void(int ligne, int action)> surAction;   // action : 0 = crayon, 1 = poubelle
    using QStyledItemDelegate::QStyledItemDelegate;

    static constexpr int TAILLE = 22;
    static constexpr int ESPACE = 14;

    // Zone de l'icône i, centrée dans la cellule (dessin et clic utilisent la même zone)
    static QRect zone(const QRect &cellule, int i)
    {
        const int total = 2 * TAILLE + ESPACE;
        const int x0 = cellule.left() + (cellule.width() - total) / 2;
        return QRect(x0 + i * (TAILLE + ESPACE),
                     cellule.top() + (cellule.height() - TAILLE) / 2, TAILLE, TAILLE);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyleOptionViewItem o(opt);
        initStyleOption(&o, idx);
        o.text.clear();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);

        static const QPixmap icones[2] = {QPixmap(":/icones/pen.png"),
                                          QPixmap(":/icones/delete.png")};
        p->save();
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        for (int i = 0; i < 2; ++i)
            p->drawPixmap(zone(opt.rect, i), icones[i]);
        p->restore();
    }

    bool editorEvent(QEvent *e, QAbstractItemModel *, const QStyleOptionViewItem &opt,
                     const QModelIndex &idx) override
    {
        if (e->type() == QEvent::MouseButtonRelease) {
            const auto *me = static_cast<QMouseEvent *>(e);
            for (int i = 0; i < 2; ++i) {
                if (zone(opt.rect, i).adjusted(-4, -4, 4, 4).contains(me->pos())) {
                    if (surAction)
                        surAction(idx.row(), i);
                    return true;
                }
            }
        }
        return false;
    }
};

} // namespace


// =====================================================================
// === CONSTRUCTEUR & DESTRUCTEUR ======================================
// =====================================================================


GPetManager::GPetManager(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::GPetManager)
{
    ui->setupUi(this);


    // ===================== ARDUINO (atelier 4) =====================
    int ret = A.connect_arduino();       // lancer la connexion a l'Arduino
    switch (ret) {
    case 0:  qDebug() << "arduino is available and connected to :" << A.getarduino_port_name(); break;
    case 1:  qDebug() << "arduino is available but not connected to :" << A.getarduino_port_name(); break;
    case -1: qDebug() << "arduino is not available"; break;
    }
    // le slot lireArduino() est lance a chaque reception de donnees de l'Arduino
    // ---------------- MODULE RENDEZ-VOUS : initialisation ----------------
    configurerPageRendezVous();
    configurerCalendrierRdv();       // metier avance : calendrier deplacable
    fermerFormulaireRdv();           // le formulaire n'apparait qu'apres « + Ajouter »
    viderDetailsRdv();               // les details n'apparaissent qu'au clic sur un rendez-vous
    rafraichirRdv();                 // Read : affichage de la liste au lancement

    configurerNavigation();          // titre de la page et etat du bouton
}

GPetManager::~GPetManager()
{
    delete ui;
    delete m_modeleRdv;            // modele du tableau
}



bool GPetManager::eventFilter(QObject *objet, QEvent *evenement)
{
    /* ---- Métier avancé Rendez-vous : glisser-déposer du calendrier ----
     * On suit le bouton de la souris du clic jusqu'au relâchement :
     * presser sur une case prend le rendez-vous, bouger au-delà du seuil
     * commence le glissement, relâcher sur un autre jour déclenche la
     * replanification. La fenêtre ne décide de rien : elle appelle
     * Rendezvous::replanifier() et affiche la réponse. */
    if (objet == ui->tableCalendrierRdv->viewport()) {
        QTableWidget *grille = ui->tableCalendrierRdv;

        if (evenement->type() == QEvent::MouseButtonPress) {
            const auto *me = static_cast<QMouseEvent *>(evenement);
            QTableWidgetItem *cellule = grille->itemAt(me->pos());
            const bool deplacable = cellule && cellule->data(Qt::UserRole + 2).toBool();
            m_rdvGlisseRdv = deplacable ? cellule->data(Qt::UserRole).toInt() : 0;
            m_dateGlisseRdv = cellule ? cellule->data(Qt::UserRole + 1).toDate() : QDate();
            m_pressePosRdv = me->pos();
            m_glisseEnCoursRdv = false;
            return false;                       // le clic sélectionne la case normalement
        }

        if (evenement->type() == QEvent::MouseMove) {
            const auto *me = static_cast<QMouseEvent *>(evenement);
            if (!(me->buttons() & Qt::LeftButton) || m_rdvGlisseRdv <= 0)
                return false;
            if (!m_glisseEnCoursRdv
                && (me->pos() - m_pressePosRdv).manhattanLength() < QApplication::startDragDistance())
                return false;                   // simple tremblement de la main : ce n'est pas un glissement

            if (!m_glisseEnCoursRdv) {
                m_glisseEnCoursRdv = true;
                grille->viewport()->setCursor(Qt::ClosedHandCursor);
            }
            survolerCaseCalendrierRdv(grille->itemAt(me->pos()));
            return true;                        // on empêche la sélection de suivre la souris
        }

        if (evenement->type() == QEvent::MouseButtonRelease && m_glisseEnCoursRdv) {
            const auto *me = static_cast<QMouseEvent *>(evenement);
            QTableWidgetItem *cible = grille->itemAt(me->pos());
            const QDate arrivee = cible ? cible->data(Qt::UserRole + 1).toDate() : QDate();
            const int id = m_rdvGlisseRdv;

            survolerCaseCalendrierRdv(nullptr);          // on rend son fond à la case visée
            grille->viewport()->unsetCursor();
            m_glisseEnCoursRdv = false;
            m_rdvGlisseRdv = 0;

            if (!arrivee.isValid())
                messageCalendrierRdv(QString::fromUtf8("Déposez le rendez-vous sur un jour du mois."),
                                     true);
            else if (arrivee == m_dateGlisseRdv)
                messageCalendrierRdv(QString());         // reposé où il était : rien à dire
            else
                /* Différé : on ne reconstruit pas la grille pendant que Qt
                 * traite encore l'événement de la souris. */
                QTimer::singleShot(0, this, [this, id, arrivee]() { deplacerRdvVers(id, arrivee); });
            return true;
        }
    }

    return QMainWindow::eventFilter(objet, evenement);
}
// Icône dessinée stockée dans les ressources (dossier icones/)
QIcon GPetManager::icone(const QString &nom)
{
    return QIcon(":/icones/" + nom + ".png");
}


// =====================================================================
// === NAVIGATION ======================================================
// =====================================================================
/* Ce projet ne porte qu'un module, donc qu'une page. La barre laterale
 * et le titre sont conserves pour que la fenetre reste celle du projet
 * complet, mais il n'y a plus de changement de page a gerer. */
void GPetManager::configurerNavigation()
{
    ui->SWModules->setCurrentIndex(PAGE_MODULE);
    ui->lblIconeTitre->setPixmap(icone("calendar_teal").pixmap(64, 64));
    ui->lblTitre->setText("Rendez-vous");
    ui->btnRendezVous->setChecked(true);

    armerArduinoRdv();          // le bouton de la carte suit l'etat de la page
}


// =====================================================================
// === MODULE RENDEZ-VOUS ==============================================
// =====================================================================
// 💡 Étudiant(e) responsable du module Rendez-vous écrit ici

/* ------------------------------------------------------------------
 *  Page Rendez-vous : configuration
 * ------------------------------------------------------------------ */
void GPetManager::configurerPageRendezVous()
{
    // Listes (remplies sans déclencher les slots automatiques)
    {
        const QSignalBlocker b1(ui->cmbStatutRdv), b2(ui->cmbTriRdv), b3(ui->cmbStatutFormRdv), b4(ui->cmbMotifRdv);
        ui->cmbStatutRdv->addItem("Tous");
        ui->cmbStatutRdv->addItems(Rendezvous::statutsDisponibles());
        ui->cmbTriRdv->addItems(Rendezvous::criteresTri());
        ui->cmbStatutFormRdv->addItems(Rendezvous::statutsDisponibles());
        ui->cmbMotifRdv->addItems(Rendezvous::motifsDisponibles());
    }

    // Calendrier et heure
    ui->dateRdv->setDisplayFormat("dd/MM/yyyy");
    ui->dateRdv->setCalendarPopup(true);
    ui->timeRdv->setDisplayFormat("HH:mm");

    remplirListeEmployesRdv();          // liste déroulante « Employé » (table EMPLOYE)

    // Figures des statistiques, placées dans les zones prévues dans le .ui
    m_barresJoursRdv = new BarresRdv(ui->zoneJoursRdv);
    auto *layJours = new QVBoxLayout(ui->zoneJoursRdv);
    layJours->setContentsMargins(0, 0, 0, 0);
    layJours->addWidget(m_barresJoursRdv);

    m_barresHeuresRdv = new BarresRdv(ui->zoneHeuresRdv);
    auto *layHeures = new QVBoxLayout(ui->zoneHeuresRdv);
    layHeures->setContentsMargins(0, 0, 0, 0);
    layHeures->addWidget(m_barresHeuresRdv);

    m_camembertRdv = new CamembertRdv(ui->zoneCamembertRdv);
    auto *layCamembertRdv = new QVBoxLayout(ui->zoneCamembertRdv);
    layCamembertRdv->setContentsMargins(0, 0, 0, 0);
    layCamembertRdv->addWidget(m_camembertRdv);

    // Contrôle de saisie : seuls des chiffres dans les champs ID
    ui->txtIdRdv->setValidator(new QIntValidator(1, 99999999, this));
    ui->txtAnimalRdv->setValidator(new QIntValidator(1, 99999999, this));

    // Largeurs minimales réduites : la barre d'outils se compresse au lieu de dépasser de l'écran
    ui->txtRechercheRdv->setMinimumWidth(170);
    ui->cmbStatutRdv->setMinimumWidth(120);
    ui->cmbTriRdv->setMinimumWidth(170);
    ui->btnAjouterRdv->setMinimumWidth(110);
    ui->tableRdv->setMinimumWidth(0);

    // Icône de recherche dans le champ
    ui->txtRechercheRdv->addAction(icone("search_grey"), QLineEdit::LeadingPosition);

    // Tableau (QTableView : la vue ; les données viennent du modèle)
    QTableView *t = ui->tableRdv;
    t->verticalHeader()->setDefaultSectionSize(46);
    t->setItemDelegateForColumn(5, new StatutRdvDelegate(t));
    auto *actions = new ActionsRdvDelegate(t);
    actions->surAction = [this](int ligne, int action) {
        // différé : on évite de détruire le modèle pendant le traitement du clic
        QTimer::singleShot(0, this, [this, ligne, action]() { actionSurLigneRdv(ligne, action); });
    };
    t->setItemDelegateForColumn(6, actions);
}

// Recharge le tableau : au lancement, après chaque ajout / modification / suppression,
// et à chaque changement de recherche, de statut ou de tri
void GPetManager::rafraichirRdv()
{
    QAbstractItemModel *nouveau = r.rechercher(ui->txtRechercheRdv->text(),
                                               ui->cmbStatutRdv->currentText(),
                                               ui->cmbTriRdv->currentIndex());
    if (!r.erreur().isEmpty()) {            // la requête a échoué : on le dit au lieu d'afficher un tableau vide
        static QString dejaVue;
        if (r.erreur() != dejaVue) {
            dejaVue = r.erreur();
            QMessageBox::warning(this, "Rendez-vous : lecture impossible", r.erreur());
        }
    }
    ui->tableRdv->setModel(nouveau);
    delete m_modeleRdv;                     // on détruit l'ancien modèle (sinon fuite de mémoire)
    m_modeleRdv = nouveau;

    QHeaderView *h = ui->tableRdv->horizontalHeader();
    for (int col : {0, 1, 2, 3, 5, 6})
        h->setSectionResizeMode(col, QHeaderView::Fixed);
    h->setSectionResizeMode(4, QHeaderView::Stretch);        // la colonne « Motif » prend la place restante
    ui->tableRdv->setColumnWidth(0, 85);                     // ID RDV
    ui->tableRdv->setColumnWidth(1, 100);                    // Date
    ui->tableRdv->setColumnWidth(2, 65);                     // Heure
    ui->tableRdv->setColumnWidth(3, 85);                     // ID Animal
    ui->tableRdv->setColumnWidth(5, 120);                    // Statut
    ui->tableRdv->setColumnWidth(6, 95);                     // Actions
    ui->tableRdv->clearSelection();
}

void GPetManager::on_txtRechercheRdv_textChanged(const QString &) { rafraichirRdv(); }
void GPetManager::on_cmbStatutRdv_currentIndexChanged(int) { rafraichirRdv(); }
void GPetManager::on_cmbTriRdv_currentIndexChanged(int) { rafraichirRdv(); }

/* ------------------------------------------------------------------
 *  Read : détails d'un rendez-vous (clic sur une ligne du tableau)
 * ------------------------------------------------------------------ */
void GPetManager::viderDetailsRdv()
{
    m_detailsRdv = Rendezvous();
    ui->frameDetailsRdv->setVisible(false);
    ui->lblTitreDetailsRdv->setText("Détails du rendez-vous");
    /* La liste reprend sa place, sauf si le calendrier l'occupe déjà : les
     * détails ont pu être ouverts depuis une case du calendrier. */
    if (!ui->frameCalendrierRdv->isVisible())
        ui->tableRdv->setVisible(true);
    armerArduinoRdv();                      // plus de rendez-vous ouvert : bouton inactif
}

void GPetManager::afficherDetailsRdv(int id)
{
    if (!r.charger(id)) {
        QMessageBox::warning(this, "Erreur", r.erreur());
        return;
    }
    m_detailsRdv = r;

    ui->lblDetVal0Rdv->setText(Rendezvous::formaterId(r.getId()));
    ui->lblDetVal1Rdv->setText(Rendezvous::formaterDate(r.getDate()));
    ui->lblDetVal2Rdv->setText(r.getHeure());
    ui->lblDetVal3Rdv->setText(r.getStatut());
    const CouleursStatutRdv cs = couleursStatutRdv(r.getStatut());
    ui->lblDetVal3Rdv->setAlignment(Qt::AlignCenter);
    ui->lblDetVal3Rdv->setStyleSheet(QString("background-color: %1; color: %2; border-radius: 10px;"
                                             "font-weight: bold; font-size: 13px; padding: 2px 8px;")
                                         .arg(cs.fond, cs.texte));
    ui->lblDetVal4Rdv->setText(QString::number(r.getIdAnimal()));
    ui->lblDetVal5Rdv->setText(r.getNomAnimal());
    ui->lblDetVal6Rdv->setText(r.getMotif());
    // employé qui a pris le rendez-vous : nom récupéré par charger() (jointure sur EMPLOYE)
    ui->lblDetVal7Rdv->setText(r.getNomEmploye().isEmpty()
                                   ? QString("—")
                                   : QString("%1 (%2)").arg(r.getNomEmploye(),
                                                            Rendezvous::formaterIdEmploye(r.getIdEmploye())));
    /* Les détails remplacent la liste au lieu de se serrer en dessous : ils
     * disposent ainsi de toute la largeur, et le bouton « Fermer » ramène au
     * tableau. C'est déjà le fonctionnement du calendrier de ce module. */
    ui->lblTitreDetailsRdv->setText("Détails du rendez-vous "
                                    + Rendezvous::formaterId(r.getId()));
    ui->tableRdv->setVisible(false);
    ui->frameDetailsRdv->setVisible(true);   // visible seulement après un clic sur un rendez-vous
    armerArduinoRdv();                       // le bouton de la carte devient actif
}

void GPetManager::on_tableRdv_clicked(const QModelIndex &index)
{
    if (!m_modeleRdv || !index.isValid() || index.column() == 6)    // colonne Actions : gérée par le delegate
        return;
    afficherDetailsRdv(m_modeleRdv->data(m_modeleRdv->index(index.row(), 0), Qt::EditRole).toInt());
}

/* ------------------------------------------------------------------
 *  Formulaire « Ajouter un rendez-vous » / « Modifier le rendez-vous »
 * ------------------------------------------------------------------ */
// Valeurs proposées pour un nouveau rendez-vous : aujourd'hui, prochaine heure pleine
void GPetManager::viderFormulaireRdv()
{
    m_modeRdv = ModeFormulaireRdv::Ajout;
    m_idEnCoursRdv = 0;
    ui->txtIdRdv->clear();
    ui->txtIdRdv->setReadOnly(false);
    ui->txtIdRdv->setPlaceholderText(QString("Ex : %1").arg(Rendezvous::prochainId()));
    ui->txtAnimalRdv->clear();

    const QTime maintenant = QTime::currentTime();
    ui->dateRdv->setMinimumDate(QDate::currentDate());      // pas de date passée à la création
    if (maintenant.hour() < 23) {
        ui->dateRdv->setDate(QDate::currentDate());
        ui->timeRdv->setTime(QTime(maintenant.hour() + 1, 0));
    } else {
        ui->dateRdv->setDate(QDate::currentDate().addDays(1));
        ui->timeRdv->setTime(QTime(9, 0));
    }
    ui->cmbMotifRdv->setCurrentIndex(0);
    ui->cmbStatutFormRdv->setCurrentIndex(0);
    remplirListeEmployesRdv();                  // la liste suit les employés présents en base
    ui->cmbEmployeRdv->setCurrentIndex(0);      // « — Choisir un employé — »
    ui->lblTitreFormRdv->setText("Ajouter un rendez-vous");
}

void GPetManager::fermerFormulaireRdv()
{
    viderFormulaireRdv();
    ui->frameFormRdv->setVisible(false);
}

void GPetManager::on_btnAjouterRdv_clicked()            // « + Ajouter » : ouvre le formulaire
{
    ui->frameStatsRdv->setVisible(false);       // un seul panneau à la fois dans la colonne
    viderFormulaireRdv();
    ui->tableRdv->clearSelection();
    ui->frameFormRdv->setVisible(true);
    ui->txtIdRdv->setFocus();
}

void GPetManager::on_btnAnnulerRdv_clicked()
{
    fermerFormulaireRdv();
    ui->tableRdv->clearSelection();
}

// Icône crayon : charge le rendez-vous dans le formulaire
void GPetManager::ouvrirEditionRdv(int id)
{
    if (!r.charger(id)) {
        QMessageBox::warning(this, "Erreur", r.erreur());
        return;
    }
    m_modeRdv = ModeFormulaireRdv::Modification;
    m_idEnCoursRdv = id;
    ui->frameStatsRdv->setVisible(false);       // un seul panneau à la fois dans la colonne
    ui->txtIdRdv->setText(QString::number(id));
    ui->txtIdRdv->setReadOnly(true);                         // la clé primaire n'est saisie qu'à l'ajout
    ui->dateRdv->setMinimumDate(QDate(2000, 1, 1));
    ui->dateRdv->setDate(r.getDate());
    ui->timeRdv->setTime(QTime::fromString(r.getHeure(), "HH:mm"));
    ui->txtAnimalRdv->setText(QString::number(r.getIdAnimal()));
    ui->cmbMotifRdv->setCurrentText(r.getMotif());
    ui->cmbStatutFormRdv->setCurrentText(r.getStatut());
    remplirListeEmployesRdv();
    {   // on présélectionne l'employé enregistré pour ce rendez-vous
        const int position = ui->cmbEmployeRdv->findData(r.getIdEmploye());
        ui->cmbEmployeRdv->setCurrentIndex(position >= 0 ? position : 0);
    }
    ui->lblTitreFormRdv->setText("Modifier le rendez-vous " + Rendezvous::formaterId(id));
    ui->frameFormRdv->setVisible(true);
    ui->dateRdv->setFocus();
}

void GPetManager::on_btnEnregistrerRdv_clicked()
{
    // Objet Rendezvous créé avec le constructeur à partir des champs du formulaire
    const bool edition = (m_modeRdv == ModeFormulaireRdv::Modification);
    r = Rendezvous(edition ? m_idEnCoursRdv : ui->txtIdRdv->text().toInt(),
                   ui->dateRdv->date(),
                   ui->timeRdv->time().toString("HH:mm"),
                   ui->cmbStatutFormRdv->currentText(),
                   ui->cmbMotifRdv->currentText(),
                   ui->txtAnimalRdv->text().toInt());
    // employé qui a pris le rendez-vous (0 = aucun choix : refusé par le contrôle de saisie)
    r.setIdEmploye(ui->cmbEmployeRdv->currentData().toInt());

    if (!edition) {
        if (r.ajouter()) {
            rafraichirRdv();
            fermerFormulaireRdv();
            QMessageBox::information(this, "Succès",
                                     QString("Rendez-vous %1 ajouté.").arg(Rendezvous::formaterId(r.getId())));
        } else {
            QMessageBox::warning(this, "Ajout impossible", r.erreur());
        }
    } else {
        if (r.modifier()) {
            const int idModifie = r.getId();
            rafraichirRdv();
            if (ui->frameDetailsRdv->isVisible() && m_detailsRdv.getId() == idModifie)
                afficherDetailsRdv(idModifie);                // détails déjà ouverts : on les met à jour
            fermerFormulaireRdv();
            QMessageBox::information(this, "Succès", "Rendez-vous modifié.");
        } else {
            QMessageBox::warning(this, "Modification impossible", r.erreur());
        }
    }
}

/* ------------------------------------------------------------------
 *  Icônes crayon (modifier) et poubelle (supprimer) de la colonne « Actions »
 * ------------------------------------------------------------------ */
void GPetManager::actionSurLigneRdv(int ligne, int action)
{
    if (!m_modeleRdv)
        return;
    const int id = m_modeleRdv->data(m_modeleRdv->index(ligne, 0), Qt::EditRole).toInt();
    ui->tableRdv->selectRow(ligne);

    if (action == 0)
        ouvrirEditionRdv(id);
    else
        supprimerRdv(id);
}

void GPetManager::supprimerRdv(int id)
{
    const auto rep = QMessageBox::question(this, "Confirmation",
                                           QString("Supprimer le rendez-vous %1 ?").arg(Rendezvous::formaterId(id)));
    if (rep != QMessageBox::Yes)
        return;

    if (r.supprimer(id)) {
        if (m_idEnCoursRdv == id)
            fermerFormulaireRdv();
        const bool etaitAffiche = (m_detailsRdv.getId() == id);
        rafraichirRdv();
        if (etaitAffiche)
            viderDetailsRdv();
        QMessageBox::information(this, "Succès", "Rendez-vous supprimé.");
    } else {
        QMessageBox::warning(this, "Suppression impossible", r.erreur());
    }
}

/* ------------------------------------------------------------------
 *  Bouton « Exporter » : PDF des détails du rendez-vous affiché
 * ------------------------------------------------------------------ */
/* Bouton « Fermer » du cadre des détails : il sert aussi bien quand le
 * rendez-vous a été ouvert depuis la liste que depuis le calendrier. */
void GPetManager::on_btnFermerDetailsRdv_clicked()
{
    viderDetailsRdv();
    ui->tableRdv->clearSelection();
    /* clearSelection() ne déplace pas la cellule courante : sans ce verrou,
     * itemSelectionChanged() repartirait vers afficherDetailsRdv() et les
     * détails se rouvriraient aussitôt après avoir été fermés. */
    QSignalBlocker verrou(ui->tableCalendrierRdv);
    ui->tableCalendrierRdv->setCurrentItem(nullptr);
    ui->tableCalendrierRdv->clearSelection();
}

void GPetManager::on_btnExporterRdv_clicked()
{
    if (m_detailsRdv.getId() <= 0) {
        QMessageBox::warning(this, "Export", "Cliquez d'abord sur un rendez-vous du tableau.");
        return;
    }

    const QString chemin = QFileDialog::getSaveFileName(
        this, "Exporter le rendez-vous",
        QDir::homePath() + "/rendez-vous_" + Rendezvous::formaterId(m_detailsRdv.getId()) + ".pdf",
        "Fichiers PDF (*.pdf)");
    if (chemin.isEmpty())
        return;

    QFile fichier(chemin);
    if (!fichier.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, "Erreur", "Impossible de créer le PDF.");
        return;
    }

    QPdfWriter pdf(&fichier);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setResolution(300);
    QPainter painter(&pdf);

    int y = 300;
    painter.setFont(QFont("Segoe UI", 18, QFont::Bold));
    painter.setPen(QColor("#2A8C86"));
    painter.drawText(200, y, "Pet Manager - Rendez-vous " + Rendezvous::formaterId(m_detailsRdv.getId()));
    y += 300;

    const QStringList lignes = {
                                 "Date : " + Rendezvous::formaterDate(m_detailsRdv.getDate()),
                                 "Heure : " + m_detailsRdv.getHeure(),
                                 "Statut : " + m_detailsRdv.getStatut(),
                                 "ID animal : " + QString::number(m_detailsRdv.getIdAnimal()),
                                 "Animal : " + m_detailsRdv.getNomAnimal(),
                                 "Motif : " + m_detailsRdv.getMotif()};
    painter.setFont(QFont("Segoe UI", 12));
    painter.setPen(Qt::black);
    for (const QString &l : lignes) {
        painter.drawText(200, y, l);
        y += 160;
    }
    painter.end();
    fichier.close();
    QMessageBox::information(this, "Succès", "PDF exporté avec succès.");
    QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
}

/* Remplit la liste déroulante « Employé » à partir de la table EMPLOYE.
 * Le texte affiché est « E003 - Ben Ali Sami », la valeur enregistrée est l'ID (ici 3).
 * Le premier choix (valeur 0) n'est pas un employé : le contrôle de saisie le refuse. */
void GPetManager::remplirListeEmployesRdv()
{
    const int idChoisi = ui->cmbEmployeRdv->currentData().toInt();   // on garde la sélection en cours

    const QSignalBlocker b(ui->cmbEmployeRdv);
    ui->cmbEmployeRdv->clear();
    ui->cmbEmployeRdv->addItem("— Choisir un employé —", 0);

    const QList<EmployeChoixRdv> employes = Rendezvous::employesDisponibles();
    for (const EmployeChoixRdv &e : employes)
        ui->cmbEmployeRdv->addItem(e.libelle, e.id);

    const int position = ui->cmbEmployeRdv->findData(idChoisi);
    ui->cmbEmployeRdv->setCurrentIndex(position >= 0 ? position : 0);
}

/* MÉTIER (module Rendez-vous) : statistiques.
 * Le panneau s'ouvre dans la page, comme le formulaire d'ajout : le bouton
 * « Statistiques » l'affiche et masque le formulaire, et inversement.
 * Le calcul est fait par Rendezvous::statistiques() ; ici on ne fait que
 * l'afficher sous forme de figures (barres des jours, barres des tranches
 * horaires, camembert des motifs). */
void GPetManager::on_btnStatsRdv_clicked()
{
    fermerFormulaireRdv();                       // un seul panneau à la fois
    afficherStatistiquesRdv();                   // chiffres recalculés à chaque ouverture
    ui->frameStatsRdv->setVisible(true);
}

void GPetManager::on_btnFermerStatsRdv_clicked()
{
    ui->frameStatsRdv->setVisible(false);
}

void GPetManager::afficherStatistiquesRdv()
{
    if (!m_barresJoursRdv || !m_barresHeuresRdv || !m_camembertRdv)
        return;                     // sécurité : les figures ne sont pas encore construites

    m_statsRdv = Rendezvous::statistiques();
    const StatistiquesRendezvous &s = m_statsRdv;

    // ---- Aucun rendez-vous ----
    if (s.total == 0) {
        ui->lblStatsResumeRdv->setText("Aucun rendez-vous enregistré pour le moment.");
        m_barresJoursRdv->definirDonnees({});
        m_barresHeuresRdv->definirDonnees({});
        m_camembertRdv->definirDonnees({});
        ui->lblStatsResumeFinRdv->clear();
        return;
    }

    // ---- Résumé ----
    ui->lblStatsResumeRdv->setText(QString("<b>%1</b> rendez-vous enregistré(s)").arg(s.total));

    // ---- Les trois figures ----
    m_barresJoursRdv->definirDonnees(s.parJour);
    m_barresHeuresRdv->definirDonnees(s.parTranche);
    m_camembertRdv->definirDonnees(s.parMotif);

    // ---- Lecture des résultats, en une phrase ----
    QString bilan;
    if (!s.jourLePlusDemande.isEmpty())
        bilan += QString("Jour le plus demandé : <b>%1</b>. ").arg(s.jourLePlusDemande);
    if (!s.trancheLaPlusDemandee.isEmpty())
        bilan += QString("Tranche horaire la plus demandée : <b>%1</b>. ").arg(s.trancheLaPlusDemandee);
    if (!s.motifDominant.isEmpty())
        bilan += QString("Motif dominant : <b>%1</b>.").arg(s.motifDominant);
    ui->lblStatsResumeFinRdv->setText(bilan);
}

void GPetManager::on_btnExporterStatsRdv_clicked()
{
    exporterStatistiquesRdv();
}

/* MÉTIER (module Rendez-vous) : export PDF des statistiques.
 * Le document reprend le résumé, les trois figures et le détail chiffré. */
void GPetManager::exporterStatistiquesRdv()
{
    const StatistiquesRendezvous &s = m_statsRdv;
    if (s.total == 0) {
        QMessageBox::warning(this, "Export", "Aucun rendez-vous enregistré : il n'y a rien à exporter.");
        return;
    }

    const QString chemin = QFileDialog::getSaveFileName(
        this, "Exporter les statistiques",
        QDir::homePath() + "/statistiques_rendezvous_" + QDate::currentDate().toString("yyyyMMdd") + ".pdf",
        "Fichiers PDF (*.pdf)");
    if (chemin.isEmpty())
        return;

    QFile fichier(chemin);
    if (!fichier.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, "Erreur", "Impossible de créer le PDF.");
        return;
    }

    QPdfWriter pdf(&fichier);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setResolution(300);
    QPainter painter(&pdf);

    int y = 300;
    painter.setFont(QFont("Segoe UI", 18, QFont::Bold));
    painter.setPen(QColor("#2A8C86"));
    painter.drawText(200, y, "Pet Manager - Statistiques des rendez-vous");
    y += 180;

    painter.setFont(QFont("Segoe UI", 10));
    painter.setPen(QColor("#6B8080"));
    painter.drawText(200, y, "Document généré le " + QDate::currentDate().toString("dd/MM/yyyy"));
    y += 260;

    // ---- Résumé chiffré ----
    painter.setFont(QFont("Segoe UI", 12));
    painter.setPen(Qt::black);
    const QStringList resume = {
        QString("Nombre total de rendez-vous : %1").arg(s.total),
        QString("Jour le plus demandé : %1").arg(s.jourLePlusDemande.isEmpty() ? "—" : s.jourLePlusDemande),
        QString("Tranche horaire la plus demandée : %1").arg(s.trancheLaPlusDemandee.isEmpty() ? "—" : s.trancheLaPlusDemandee),
        QString("Motif dominant : %1").arg(s.motifDominant.isEmpty() ? "—" : s.motifDominant)};
    for (const QString &l : resume) {
        painter.drawText(200, y, l);
        y += 160;
    }
    y += 120;

    // Figures construites pour l'occasion : l'export ne dépend pas du panneau affiché
    BarresRdv figureJours;
    figureJours.definirDonnees(s.parJour);
    BarresRdv figureHeures;
    figureHeures.definirDonnees(s.parTranche);
    CamembertRdv figureMotifs;
    figureMotifs.definirDonnees(s.parMotif);

    const int largeurImage = pdf.width() - 400;
    auto dessinerFigure = [&](const QString &titre, const QPixmap &image, int hauteurSource) {
        if (y > pdf.height() - 2000) {                 // on continue sur une nouvelle page
            pdf.newPage();
            y = 300;
        }
        painter.setFont(QFont("Segoe UI", 13, QFont::Bold));
        painter.setPen(QColor("#2A8C86"));
        painter.drawText(200, y, titre);
        y += 120;
        const int hauteur = largeurImage * hauteurSource / 1500;
        painter.drawPixmap(QRect(200, y, largeurImage, hauteur), image);
        y += hauteur + 220;
    };

    dessinerFigure("Jours les plus demandés", figureJours.image(QSize(1500, 500)), 500);
    dessinerFigure("Heures les plus demandées", figureHeures.image(QSize(1500, 500)), 500);
    dessinerFigure("Répartition des rendez-vous", figureMotifs.image(QSize(1500, 700)), 700);

    // ---- Détail chiffré ----
    if (y > pdf.height() - 2200) {
        pdf.newPage();
        y = 300;
    }
    auto ecrireListe = [&](const QString &titre, const QVector<LigneStatRdv> &lignes) {
        painter.setFont(QFont("Segoe UI", 13, QFont::Bold));
        painter.setPen(QColor("#2A8C86"));
        painter.drawText(200, y, titre);
        y += 150;
        painter.setFont(QFont("Segoe UI", 11));
        painter.setPen(Qt::black);
        for (const LigneStatRdv &l : lignes) {
            if (y > pdf.height() - 300) {
                pdf.newPage();
                y = 300;
            }
            painter.drawText(200, y, QString("%1 : %2 rendez-vous — %3 %")
                                         .arg(l.libelle).arg(l.nombre).arg(l.pourcentage));
            y += 150;
        }
        y += 120;
    };
    ecrireListe("Détail par jour", s.parJour);
    ecrireListe("Détail par tranche horaire", s.parTranche);
    ecrireListe("Détail par motif", s.parMotif);

    painter.end();
    fichier.close();
    QMessageBox::information(this, "Succès", "Statistiques exportées avec succès.");
    QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
}

/* ##################################################################
 *  MÉTIER AVANCÉ : CALENDRIER DYNAMIQUE — la vue
 *
 *  Le tableau est une grille de sept colonnes (lundi à dimanche). Chaque
 *  case porte un jour et les rendez-vous de ce jour. L'utilisateur attrape
 *  une case et la dépose sur un autre jour : c'est une replanification.
 *
 *  Aucune classe n'est créée pour cela. Le glisser-déposer est celui de
 *  Qt, et le dépôt est intercepté par eventFilter(), qui existait déjà.
 *  Toute la décision appartient à Rendezvous::replanifier().
 * ################################################################## */

// Couleur de fond d'une case selon le statut du rendez-vous qu'elle porte
static QColor fondCaseCalendrierRdv(const QString &statut)
{
    if (statut == QString::fromUtf8("En attente")) return QColor("#FFF4E5");
    if (statut == QString::fromUtf8("Annulé"))     return QColor("#FDECEF");
    if (statut == QString::fromUtf8("Terminé"))    return QColor("#F1F5F9");
    return QColor("#E8F7F0");                                   // Confirmé
}

void GPetManager::configurerCalendrierRdv()
{
    QTableWidget *t = ui->tableCalendrierRdv;

    t->setColumnCount(7);
    t->setHorizontalHeaderLabels(Rendezvous::joursSemaine());
    t->horizontalHeader()->setHighlightSections(false);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    t->horizontalHeader()->setFixedHeight(38);
    t->setRowCount(6);                                   // six semaines couvrent tous les mois
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->verticalHeader()->setVisible(false);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setSelectionBehavior(QAbstractItemView::SelectItems);
    t->setFocusPolicy(Qt::NoFocus);
    for (int l = 0; l < 6; ++l)
        t->setRowHeight(l, 58);

    /* L'apparence vient de la feuille de style de la page (comme tableRdv),
     * et non d'un setStyleSheet ici : sans quoi le tableau du calendrier
     * jurerait avec le reste du module. Seul le fond du viewport reste à
     * forcer, sinon le thème sombre de Windows traverse les cases. */
    t->viewport()->setAutoFillBackground(false);

    /* Glisser-déposer piloté à la main, dans eventFilter() : on suit le
     * bouton de la souris du clic jusqu'au relâchement. Le QDrag de Qt
     * dépendait de trop de réglages invisibles (drapeaux des cellules,
     * configuration du viewport, ordre des appels) pour être fiable ici.
     * La décision, elle, reste à Rendezvous::replanifier(). */
    t->viewport()->installEventFilter(this);
    t->viewport()->setMouseTracking(true);

    m_anneeCalendrierRdv = QDate::currentDate().year();
    m_moisCalendrierRdv = QDate::currentDate().month();
}

/* Case (ligne, colonne) -> date, ou date invalide si la case est vide.
 * La première case de la grille est le lundi de la semaine du 1er du mois. */
QDate GPetManager::dateDeLaCase(int ligne, int colonne) const
{
    if (ligne < 0 || colonne < 0 || m_moisCalendrierRdv < 1)
        return QDate();

    const QDate premier(m_anneeCalendrierRdv, m_moisCalendrierRdv, 1);
    if (!premier.isValid())
        return QDate();

    const int decalage = premier.dayOfWeek() - 1;        // lundi = 0 ... dimanche = 6
    const int jour = ligne * 7 + colonne - decalage + 1;
    if (jour < 1 || jour > premier.daysInMonth())
        return QDate();                                   // case hors du mois
    return QDate(m_anneeCalendrierRdv, m_moisCalendrierRdv, jour);
}

void GPetManager::messageCalendrierRdv(const QString &texte, bool erreur)
{
    static const QString legende =
        QString::fromUtf8("Attrapez un rendez-vous et déposez-le sur un autre jour pour le "
                          "replanifier. L'heure ne change pas.");
    if (texte.isEmpty()) {
        ui->lblInfoCalendrierRdv->setText(
            QString::fromUtf8("<span style=\"color:#6B7280\">%1</span>").arg(legende));
        return;
    }
    ui->lblInfoCalendrierRdv->setText(
        QString::fromUtf8("<b style=\"color:%1\">%2</b><br>"
                          "<span style=\"color:#6B7280\">%3</span>")
            .arg(erreur ? "#B91C1C" : "#1F6F6B", texte, legende));
}

void GPetManager::afficherCalendrierRdv()
{
    QTableWidget *t = ui->tableCalendrierRdv;
    const QVector<QVariantMap> rdv =
        Rendezvous::calendrierDuMois(m_anneeCalendrierRdv, m_moisCalendrierRdv);

    ui->lblMoisRdv->setText(
        QString::fromUtf8("<b style=\"font-size:15px\">%1</b>")
            .arg(Rendezvous::libelleMois(m_anneeCalendrierRdv, m_moisCalendrierRdv)));

    // Les rendez-vous regroupés par jour du mois
    QMap<int, QStringList> textes;
    QMap<int, QString> statuts;
    QMap<int, int> premierId;
    for (const QVariantMap &l : rdv) {
        const QDate d = l.value("date").toDate();
        if (!d.isValid())
            continue;
        const int jour = d.day();
        textes[jour] << l.value("libelle").toString();
        if (!premierId.contains(jour)) {
            premierId[jour] = l.value("id").toInt();
            statuts[jour] = l.value("statut").toString();
        }
    }

    const QDate aujourdhui = QDate::currentDate();
    m_ligneSurvoleeRdv = -1;              // les anciennes cellules vont disparaître
    m_colonneSurvoleeRdv = -1;
    t->clearContents();

    for (int ligne = 0; ligne < t->rowCount(); ++ligne) {
        for (int colonne = 0; colonne < 7; ++colonne) {
            const QDate d = dateDeLaCase(ligne, colonne);
            QTableWidgetItem *cellule = new QTableWidgetItem;

            if (!d.isValid()) {                            // case hors du mois : inerte
                cellule->setFlags(Qt::NoItemFlags);
                cellule->setBackground(QColor("#FAFAFA"));
                t->setItem(ligne, colonne, cellule);
                continue;
            }

            const int jour = d.day();
            const QStringList liste = textes.value(jour);
            QString texte = QString::number(jour);
            if (!liste.isEmpty()) {
                texte += "\n" + liste.first();
                if (liste.size() > 1)
                    texte += QString::fromUtf8("\n+ %1 autre(s)").arg(liste.size() - 1);
            }
            cellule->setText(texte);
            cellule->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);

            /* L'identifiant du rendez-vous voyage avec la case : c'est lui
             * qu'on retrouvera au dépôt. Un jour sans rendez-vous n'est pas
             * déplaçable, mais il peut recevoir. */
            const int id = premierId.value(jour, 0);
            cellule->setData(Qt::UserRole, id);
            cellule->setData(Qt::UserRole + 1, d);

            cellule->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            // Déplaçable ? C'est le métier qui le dit, pas l'affichage
            cellule->setData(Qt::UserRole + 2,
                             id > 0 && Rendezvous::deplacable(statuts.value(jour)));

            cellule->setBackground(id > 0 ? fondCaseCalendrierRdv(statuts.value(jour))
                                          : QColor("#FFFFFF"));
            if (d == aujourdhui) {
                QFont f = cellule->font();
                f.setBold(true);
                cellule->setFont(f);
                cellule->setForeground(QColor("#1F6F6B"));
            }
            if (!liste.isEmpty())
                cellule->setToolTip(liste.join("\n"));

            t->setItem(ligne, colonne, cellule);
        }
    }
    messageCalendrierRdv(QString());
}

/* Met en évidence la case sous le curseur pendant le glissement, et
 * restaure le fond de la précédente. Sans ce repère visuel, l'utilisateur
 * ne sait pas où il va déposer. */
void GPetManager::survolerCaseCalendrierRdv(QTableWidgetItem *cible)
{
    QTableWidget *t = ui->tableCalendrierRdv;

    if (m_ligneSurvoleeRdv >= 0) {
        if (QTableWidgetItem *ancien = t->item(m_ligneSurvoleeRdv, m_colonneSurvoleeRdv))
            ancien->setBackground(m_fondSurvoleRdv);
        m_ligneSurvoleeRdv = -1;
        m_colonneSurvoleeRdv = -1;
    }
    if (!cible)
        return;

    const QDate d = cible->data(Qt::UserRole + 1).toDate();
    if (!d.isValid())
        return;                                  // case hors du mois : rien à viser

    m_ligneSurvoleeRdv = cible->row();
    m_colonneSurvoleeRdv = cible->column();
    m_fondSurvoleRdv = cible->background();
    cible->setBackground(QColor("#BFE3DB"));

    messageCalendrierRdv(QString::fromUtf8("Déposer le %1 sur le %2 ?")
                             .arg(Rendezvous::formaterId(m_rdvGlisseRdv),
                                  Rendezvous::formaterDate(d)));
}

void GPetManager::on_btnCalendrierRdv_clicked()
{
    fermerFormulaireRdv();
    ui->frameStatsRdv->setVisible(false);          // un seul panneau à la fois
    viderDetailsRdv();                             // et le titre des détails repart à zéro
    ui->tableRdv->setVisible(false);               // le calendrier prend toute la largeur
    afficherCalendrierRdv();
    ui->frameCalendrierRdv->setVisible(true);
}

void GPetManager::on_btnFermerCalendrierRdv_clicked()
{
    ui->frameCalendrierRdv->setVisible(false);
    viderDetailsRdv();      // ferme les détails ouverts depuis une case et remet la liste
}

void GPetManager::on_btnMoisPrecedentRdv_clicked()
{
    const QDate d = QDate(m_anneeCalendrierRdv, m_moisCalendrierRdv, 1).addMonths(-1);
    m_anneeCalendrierRdv = d.year();
    m_moisCalendrierRdv = d.month();
    afficherCalendrierRdv();
}

void GPetManager::on_btnMoisSuivantRdv_clicked()
{
    const QDate d = QDate(m_anneeCalendrierRdv, m_moisCalendrierRdv, 1).addMonths(1);
    m_anneeCalendrierRdv = d.year();
    m_moisCalendrierRdv = d.month();
    afficherCalendrierRdv();
}

void GPetManager::on_btnAujourdhuiRdv_clicked()
{
    m_anneeCalendrierRdv = QDate::currentDate().year();
    m_moisCalendrierRdv = QDate::currentDate().month();
    afficherCalendrierRdv();
}

// Cliquer sur une case affiche les détails du rendez-vous qu'elle porte
void GPetManager::on_tableCalendrierRdv_itemSelectionChanged()
{
    QTableWidgetItem *cellule = ui->tableCalendrierRdv->currentItem();
    if (!cellule)
        return;
    const int id = cellule->data(Qt::UserRole).toInt();
    if (id > 0)
        afficherDetailsRdv(id);
}

/* Le dépôt : on demande à la classe Rendezvous si le déplacement est
 * licite. La fenêtre n'applique aucune règle, elle affiche la réponse. */
void GPetManager::deplacerRdvVers(int idRdv, const QDate &nouvelleDate)
{
    if (idRdv <= 0 || !nouvelleDate.isValid())
        return;

    if (!r.replanifier(idRdv, nouvelleDate)) {
        messageCalendrierRdv(r.erreur(), true);        // refusé : rien n'a bougé en base
        afficherCalendrierRdv();                       // la case revient à sa place
        return;
    }

    rafraichirRdv();                                   // le tableau suit
    afficherCalendrierRdv();
    if (ui->frameDetailsRdv->isVisible() && m_detailsRdv.getId() == idRdv)
        afficherDetailsRdv(idRdv);
    messageCalendrierRdv(QString::fromUtf8("Rendez-vous %1 replanifié au %2.")
                             .arg(Rendezvous::formaterId(idRdv),
                                  Rendezvous::formaterDate(nouvelleDate)));
}


// === ARDUINO (atelier 4) : reception commune =========================
// =====================================================================
// Chaque ligne recue de l'Arduino est envoyee au module concerne
// selon son debut : ce projet ne traite que les messages de son module.
void GPetManager::lireArduino()
{
    bufferArduino += A.read_from_arduino();
    while (bufferArduino.contains('\n')) {                 // une ligne complete
        const int pos = bufferArduino.indexOf('\n');
        const QString trame = QString::fromUtf8(bufferArduino.left(pos)).trimmed();
        bufferArduino.remove(0, pos + 1);
        if (trame.isEmpty()) continue;

        qDebug() << "Arduino -> Qt :" << trame;
        if (trame.startsWith("RDV;"))
            traiterArduinoRdv(trame);
    }
}

// OUTPUT : Qt -> Arduino (une ligne terminee par \n)
void GPetManager::envoyerArduino(const QString &message)
{
    /* Le port peut tomber en cours de route : cable USB qui bouge, carte
     * qui se re-enumere. Qt parle alors dans le vide et ne recoit plus
     * rien (« Couldn't write to serial! »). On le rouvre avant d'ecrire. */
    QSerialPort *port = A.getserial();
    if (!port->isOpen()) {
        port->clearError();
        if (A.connect_arduino() == 0)
            qDebug() << "Arduino : port rouvert" << A.getarduino_port_name();
        else
            qDebug() << "Arduino : port toujours indisponible";
        /* La reouverture redemarre la carte (signal DTR) : ce message-ci
         * se perd pendant son demarrage, le suivant passera. */
    }

    qDebug() << "Qt -> Arduino :" << message;
    A.write_to_arduino((message + "\n").toUtf8());
}

// =====================================================================

// === MODULE RENDEZ-VOUS : demi-scenario Arduino (bouton poussoir) ====
// =====================================================================
//  Carte propre au module, un seul composant : un bouton sur D2.
//    Qt -> carte   RDV;ON  / RDV;OFF    le bouton est actif, ou non
//    carte -> Qt   RDV;CLIC;n           n appuis comptés dans la même salve
//
//  La carte ne connaît ni les statuts ni les motifs : elle compte, Qt
//  décide (Rendezvous::statutSelonClics).

/* Le bouton n'est actif que si un rendez-vous est ouvert sur la page
 * Rendez-vous : sans cela un appui malencontreux changerait le statut
 * d'un rendez-vous que personne ne regarde. */
void GPetManager::armerArduinoRdv()
{
    const bool actif = (ui->SWModules->currentIndex() == PAGE_MODULE)
                       && ui->frameDetailsRdv->isVisible()
                       && m_detailsRdv.getId() > 0;
    envoyerArduino(actif ? "RDV;ON" : "RDV;OFF");
}

void GPetManager::traiterArduinoRdv(const QString &trame)
{
    const QStringList p = trame.split(';');
    if (p.size() != 3 || p[1] != "CLIC")
        return;

    const int id = m_detailsRdv.getId();
    if (id <= 0) {                      // aucun rendez-vous ouvert : la carte se désarme
        envoyerArduino("RDV;OFF");
        return;
    }

    const int clics = p[2].toInt();
    const QString nouveau = Rendezvous::statutSelonClics(m_detailsRdv.getMotif(), clics);

    Rendezvous rdv;
    if (!rdv.changerStatut(id, nouveau)) {
        QMessageBox::warning(this, "Carte Rendez-vous", rdv.erreur());
        return;
    }

    rafraichirRdv();                    // la liste reprend le nouveau statut
    if (ui->frameCalendrierRdv->isVisible()) {
        // le calendrier aussi, sans que le changement de sélection
        // ne relance l'affichage des détails
        QSignalBlocker verrou(ui->tableCalendrierRdv);
        afficherCalendrierRdv();
    }
    afficherDetailsRdv(id);             // le cadre affiche la nouvelle pastille

    statusBar()->showMessage(QString("Carte Rendez-vous : %1 clic(s), %2 passe en « %3 »")
                                 .arg(clics)
                                 .arg(Rendezvous::formaterId(id), nouveau),
                             6000);
}

// =====================================================================
