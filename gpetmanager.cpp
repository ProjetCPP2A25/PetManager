#include "gpetmanager.h"
#include "ui_gpetmanager.h"
#include <QDateTime>
#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "employespage.h"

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

static const int PAGE_RENDEZVOUS = 2;
static const int PAGE_STOCK = 3;
static const int PAGE_COMMANDES = 4;
static const int PAGE_ALERTES = 8;

// Colonnes du modèle renvoyé par Produit::afficher()
enum ColonneStock { COL_ID = 0, COL_NOM, COL_BADGE_CAT, COL_QTE, COL_SEUIL, COL_EXPIRATION,
                    COL_EMPLACEMENT, COL_BADGE_STATUT, COL_ACTIONS, COL_CATEGORIE, COL_STATUT,
                    COL_PRIX };

// Largeur des colonnes : 0 = la colonne prend la place libre
static void largeursColonnes(QTableView *t, const QList<int> &largeurs)
{
    for (int c = 0; c < largeurs.size(); ++c) {
        if (largeurs[c] == 0) {
            t->horizontalHeader()->setSectionResizeMode(c, QHeaderView::Stretch);
        } else {
            t->horizontalHeader()->setSectionResizeMode(c, QHeaderView::Fixed);
            t->setColumnWidth(c, largeurs[c]);
        }
    }
}

// --- Module Commandes : couleurs du statut et délégués du tableau ---
namespace {

// Couleurs du badge de statut (fond, texte)
struct CouleursStatutCommande { QString fond, texte; };
CouleursStatutCommande couleursStatutCommande(const QString &statut)
{
    if (statut == "Livrée")  return {"#D1FAE5", "#065F46"};
    if (statut == "Annulée") return {"#FEE2E2", "#991B1B"};
    return {"#DBEAFE", "#1D4ED8"};                            // Commandée
}

/* Colonne « Statut » : badge arrondi coloré */
class StatutCommandeDelegate : public QStyledItemDelegate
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
        const CouleursStatutCommande cs = couleursStatutCommande(statut);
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

/* Colonne « Actions » : crayon (modifier), poubelle (supprimer) et PDF (exporter),
 * cliquables directement sur la ligne, sans ouvrir les détails au préalable. */
class ActionsCommandeDelegate : public QStyledItemDelegate
{
public:
    std::function<void(int ligne, int action)> surAction;   // 0 = crayon, 1 = poubelle, 2 = PDF
    using QStyledItemDelegate::QStyledItemDelegate;

    static constexpr int TAILLE = 22;
    static constexpr int ESPACE = 14;
    static constexpr int NB_ICONES = 3;

    // Zone de l'icône i, centrée dans la cellule (dessin et clic utilisent la même zone)
    static QRect zone(const QRect &cellule, int i)
    {
        const int total = NB_ICONES * TAILLE + (NB_ICONES - 1) * ESPACE;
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

        static const QPixmap icones[NB_ICONES] = {QPixmap(":/icones/pen.png"),
                                                  QPixmap(":/icones/delete.png"),
                                                  QPixmap(":/icones/pdf.png")};
        p->save();
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        for (int i = 0; i < NB_ICONES; ++i)
            p->drawPixmap(zone(opt.rect, i), icones[i]);
        p->restore();
    }

    bool editorEvent(QEvent *e, QAbstractItemModel *, const QStyleOptionViewItem &opt,
                     const QModelIndex &idx) override
    {
        if (e->type() == QEvent::MouseButtonRelease) {
            const auto *me = static_cast<QMouseEvent *>(e);
            for (int i = 0; i < NB_ICONES; ++i) {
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
    QObject::connect(A.getserial(), SIGNAL(readyRead()), this, SLOT(lireArduino()));
    connect(A.getserial(), &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError erreur) {
        if (erreur != QSerialPort::NoError && m_employesPage)
            m_employesPage->setArduinoDisponible(false);
    });
    // ---------------- MODULE STOCK : initialisation ----------------
    timerToast = new QTimer(this);
    timerToast->setSingleShot(true);
    connect(timerToast, &QTimer::timeout, this, [this]() { if (toast) toast->hide(); });

    // Métier 1 : surveillance automatique à intervalle régulier
    timerSurveillance = new QTimer(this);
    connect(timerSurveillance, &QTimer::timeout, this, [this]() {
        Ptmp.actualiserStatuts();
        rafraichir();
        verifierStock(true);
    });

    configurerNavigation();
    configurerTableau();
    configurerFormulaire();
    configurerPageAlertes();
    configurerGraphiques();
    chargerParametres();
    chargerFournisseurs();

    // ---------------- MODULE EMPLOYES : page intégrée ----------------
    m_employesPage = new EmployesPage(ui->pageEmployes);
    ui->lbl_pageEmployes->hide();
    if (QLayout *layoutEmployes = ui->pageEmployes->layout())
        layoutEmployes->addWidget(m_employesPage);
    m_employesPage->setArduinoDisponible(A.getserial()->isOpen());

    // Panneau IA vide au démarrage
    ui->frameAlt1Stock->hide();
    ui->frameAlt2Stock->hide();
    ui->lblAltPourStock->setText(Produit::iaConfiguree() ? "IA Gemini prête"
                                                           : "Moteur local (aucune clé API configurée)");
    ui->lblAucuneSuggestionIAStock->show();

    Ptmp.actualiserStatuts();      // statuts à jour (produits expirés depuis hier...)
    viderFormulaire();

    // Appel de la méthode afficher() via l'attribut Ptmp (Read)
    ui->tableStock->setModel(Ptmp.afficher());
    rafraichir();

    // Recherche (nom ou ID) et tri
    connect(ui->txtRechercheStock, &QLineEdit::textChanged, this, &GPetManager::afficherTableau);
    connect(ui->cmbTriStock, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &GPetManager::afficherTableau);
    connect(ui->lblAffichageStock, &QLabel::linkActivated, this, [this](const QString &) {
        demanderAlternatives(ui->txtRechercheStock->text(), QString(), -1);
    });

    // Double-clic sur une ligne = charger le produit dans le formulaire
    connect(ui->tableStock, &QTableView::doubleClicked, this, [this](const QModelIndex &index) {
        chargerDansFormulaire(ui->tableStock->model()->index(index.row(), COL_ID).data().toInt());
    });

    // Statut recalculé pendant la saisie
    connect(ui->spinQuantiteStock, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &GPetManager::mettreAJourStatutFormulaire);
    connect(ui->spinSeuilStock, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &GPetManager::mettreAJourStatutFormulaire);
    connect(ui->dateExpirationStock, &QDateEdit::dateChanged,
            this, &GPetManager::mettreAJourStatutFormulaire);

    connect(ui->btnNotif, &QPushButton::clicked, this, &GPetManager::afficherNotifications);
    connect(ui->btnVoirToutStock,      &QPushButton::clicked, this, [this]() { changerPage(PAGE_ALERTES); });
    connect(ui->btnOuvrirReapproStock, &QPushButton::clicked, this, [this]() { changerPage(PAGE_ALERTES); });
    connect(ui->btnRetourStock,        &QPushButton::clicked, this, [this]() { changerPage(PAGE_STOCK); });
    connect(ui->txtBesoinIAStock, &QLineEdit::returnPressed, this, &GPetManager::on_btnDemanderIAStock_clicked);

    // Les deux réglages de la barre sont enregistrés dès qu'ils changent
    auto reglageSurveillance = [this]() {
        Produit::enregistrerSurveillance(ui->spinIntervalleStock->value(), ui->spinFacteurStock->value());
        timerSurveillance->start(ui->spinIntervalleStock->value() * 60 * 1000);
        afficherSousSeuil();
    };
    connect(ui->spinIntervalleStock, QOverload<int>::of(&QSpinBox::valueChanged), this, reglageSurveillance);
    connect(ui->spinFacteurStock,    QOverload<int>::of(&QSpinBox::valueChanged), this, reglageSurveillance);

    // Clic sur une carte « alternative » = afficher ce produit dans le formulaire
    for (QFrame *carte : {ui->frameAlt1Stock, ui->frameAlt2Stock}) {
        carte->installEventFilter(this);
        for (QLabel *lbl : carte->findChildren<QLabel*>())
            lbl->setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    // ---------------- MODULE ANIMAUX : initialisation ----------------
    // L'interface du module Animaux est construite directement dans la page « Animaux »
    // (plus d'embarquement d'une fenêtre séparée). La connexion Oracle est déjà ouverte
    // par main() : le module la réutilise (une seule classe : Connection).
    configurerPageAnimaux();

    // ---------------- MODULE RENDEZ-VOUS : initialisation ----------------
    configurerPageRendezVous();
    configurerCalendrierRdv();       // métier avancé : calendrier déplaçable
    fermerFormulaireRdv();           // le formulaire n'apparaît qu'après « + Ajouter »
    viderDetailsRdv();               // les détails n'apparaissent qu'au clic sur un rendez-vous
    rafraichirRdv();                 // Read : affichage de la liste au lancement

    // ---------------- MODULE COMMANDES : initialisation ----------------
    configurerPageCommandes();
    fermerFormulaireCommande();      // le formulaire n'apparaît qu'après « + Ajouter »
    viderDetailsCommande();          // les détails n'apparaissent qu'au clic sur une commande
    rafraichirCommandes();           // Read : affichage de la liste au lancement

        // ---------------- MODULE FOURNISSEURS : initialisation ----------------
    Fournisseur::initialiserTables();
    configurerPageFournisseurs();
    rafraichirFournisseurs();

    // ---------------- MODULE EMPLOYES : initialisation ----------------
}

// Contrôle automatique du stock au démarrage (métier 1)
void GPetManager::demarrerSurveillance()
{
    QTimer::singleShot(800, this, [this]() { verifierStock(true); });
}

GPetManager::~GPetManager()
{
    delete ui;
    delete m_modeleCommandes;      // module Commandes : modèle du tableau
    delete m_modeleFournisseurs;   // module Fournisseurs : modèle du tableau
    fermerPortArduino();
    delete m_modeleRdv;            // module Rendez-vous : modèle du tableau
}

bool GPetManager::eventFilter(QObject *objet, QEvent *evenement)
{
    // Les graphiques suivent la taille de leur zone
    if (evenement->type() == QEvent::Resize
        && objet == ui->widgetCamembertStock)
        dessinerGraphiques();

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

    if (evenement->type() == QEvent::MouseButtonPress) {
        int k = -1;
        if (objet == ui->frameAlt1Stock) k = 0;
        else if (objet == ui->frameAlt2Stock) k = 1;
        if (k >= 0 && k < suggestionsIA.size()) {
            const int id = suggestionsIA[k].idProduit;
            QTimer::singleShot(0, this, [this, id]() { chargerDansFormulaire(id); });
            return true;
        }
    }
    return QMainWindow::eventFilter(objet, evenement);
}

// =====================================================================
// === SLOTS GÉNÉRAUX (NAVIGATION ENTRE PAGES) =========================
// =====================================================================
// 💡 Navigation commune à tous les modules

void GPetManager::configurerNavigation()
{
    // Ordre = ordre des pages du QStackedWidget
    boutonsNav = {ui->btnAccueil, ui->btnAnimaux, ui->btnRendezVous, ui->btnStock,
                  ui->btnCommandes, ui->btnFournisseurs, ui->btnEmployes, ui->btnParametres};

    for (int i = 0; i < boutonsNav.size(); ++i)
        connect(boutonsNav[i], &QPushButton::clicked, this, [this, i]() { changerPage(i); });

    // Pastille rouge sur la cloche
    badgeNotif = new QLabel(ui->btnNotif);
    badgeNotif->setGeometry(22, 2, 18, 18);
    badgeNotif->setAlignment(Qt::AlignCenter);
    badgeNotif->setAttribute(Qt::WA_TransparentForMouseEvents);
    badgeNotif->setStyleSheet("background:#E53935; color:white; border-radius:9px;"
                              "font-size:10px; font-weight:bold;");

    changerPage(PAGE_STOCK);
}

void GPetManager::changerPage(int index)
{
    const QStringList titres = {"Accueil", "Animaux", "Rendez-vous", "Gestion de stock",
                                "Commandes", "Fournisseurs", "Employés", "Paramètres",
                                "Alertes de réapprovisionnement"};
    const QStringList icones = {"home", "paw", "calendar", "box", "cart", "truck", "users", "gear", "mail"};

    ui->SWModules->setCurrentIndex(index);
    ui->lblIconeTitre->setPixmap(icone(icones[index] + "_teal").pixmap(64, 64));
    ui->lblTitre->setText(titres[index]);
    // La page des alertes fait partie du module Stock
    boutonsNav[index == PAGE_ALERTES ? PAGE_STOCK : index]->setChecked(true);

    /* Arduino : l'écran suit la page ouverte, et n'affiche jamais le menu d'un
     * module que l'utilisateur n'a pas devant les yeux.
     *   page Commandes          -> le total des commandes livrées
     *   page Stock et ses alertes -> on rend la main au module Stock (menu A / B)
     *   toute autre page        -> veille */
    if (index == PAGE_COMMANDES)
        majArduinoCommandes();
    else if (index == PAGE_STOCK || index == PAGE_ALERTES)
        envoyerArduino("CMD;STK");
    else
        envoyerArduino("CMD;OFF");

    armerArduinoRdv();      // carte Rendez-vous : le bouton suit la page lui aussi
}

// =====================================================================
// === MODULE STOCK ====================================================
// =====================================================================
// 💡 Étudiante responsable du module Stock (Chahed Matoussi) travaille ici uniquement

// ---------------------------------------------------------------------
//                         CONFIGURATION
// ---------------------------------------------------------------------

void GPetManager::preparerTableau(QAbstractItemView *vue)
{
    QTableView *t = qobject_cast<QTableView*>(vue);
    if (!t) return;
    t->verticalHeader()->setVisible(false);
    t->verticalHeader()->setDefaultSectionSize(42);
    t->horizontalHeader()->setFixedHeight(38);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    t->horizontalHeader()->setStretchLastSection(false);
    t->horizontalHeader()->setHighlightSections(false);
    t->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    t->setWordWrap(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setFocusPolicy(Qt::NoFocus);
}

void GPetManager::configurerTableau()
{
    preparerTableau(ui->tableStock);
    ui->tableStock->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableStock->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->tableStock->setToolTip("Double-cliquez sur une ligne pour afficher le produit dans le formulaire");

    // Métier basique 2 : tri selon la date d'expiration
    ui->cmbTriStock->addItems({"Aucun tri",
                               "Date d'expiration : la plus proche d'abord",
                               "Date d'expiration : la plus lointaine d'abord"});
    // Métier basique 1 : recherche selon le nom
    ui->txtRechercheStock->setPlaceholderText("Rechercher un produit par nom...");
    ui->txtRechercheStock->setClearButtonEnabled(true);
    ui->txtRechercheStock->addAction(icone("search_grey"), QLineEdit::LeadingPosition);
    ui->lblAffichageStock->setTextFormat(Qt::RichText);
    ui->lblAffichageStock->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
}

void GPetManager::configurerFormulaire()
{
    ui->cmbCategorieStock->addItem("Sélectionner une catégorie");
    ui->cmbCategorieStock->addItems(Produit::categories());

    // Listes déroulantes : délégué standard pour que le texte des options
    // s'affiche correctement avec la feuille de style
    for (QComboBox *combo : findChildren<QComboBox*>())
        combo->setItemDelegate(new QStyledItemDelegate(combo));

    ui->lblAvatar->setPixmap(icone("user_teal").pixmap(26, 26));

    // Contrôle de saisie dès la frappe
    ui->txtNomStock->setValidator(new QRegularExpressionValidator(
        QRegularExpression("^[\\p{L}0-9 '()./%+,-]{0,50}$"), this));
    ui->txtNomStock->setMaxLength(50);
    ui->txtEmplacementStock->setValidator(new QRegularExpressionValidator(
        QRegularExpression("^[\\p{L}0-9 '()./,-]{0,30}$"), this));
    ui->txtEmplacementStock->setMaxLength(30);

    ui->spinIdStock->setRange(1, 99999999);
    ui->spinQuantiteStock->setRange(0, 100000);
    ui->spinSeuilStock->setRange(0, 100000);

    ui->dateExpirationStock->setCalendarPopup(true);
    ui->dateExpirationStock->setDisplayFormat("dd/MM/yyyy");
    ui->dateExpirationStock->setDate(QDate::currentDate().addMonths(6));

    ui->spinPrixStock->setDecimals(3);
    ui->spinPrixStock->setRange(0, 100000);
    ui->spinPrixStock->setSuffix(" TND");
}

void GPetManager::configurerPageAlertes()
{
    ui->spinIntervalleStock->setRange(1, 1440);
    ui->spinIntervalleStock->setSuffix(" min");
    ui->spinFacteurStock->setRange(1, 10);
    ui->spinFacteurStock->setSuffix(" × seuil");
    ui->spinSmtpPortStock->setRange(1, 65535);

    // Produits ayant atteint le seuil
    QTableWidget *s = ui->tableSousSeuilStock;
    s->setColumnCount(10);
    s->setHorizontalHeaderLabels({"ID", "Produit", "Catégorie", "Quantité", "Seuil min.",
                                  "Qté recommandée", "Montant estimé", "Fournisseur",
                                  "Dernière alerte", "Actions"});
    preparerTableau(s);
    s->setSelectionMode(QAbstractItemView::NoSelection);
    largeursColonnes(s, {55, 0, 125, 85, 90, 135, 130, 140, 150, 80});

    // Historique des e-mails
    QTableWidget *h = ui->tableHistoriqueStock;
    h->setColumnCount(5);
    h->setHorizontalHeaderLabels({"Date", "Destinataire", "Produits signalés", "Type", "Résultat"});
    preparerTableau(h);
    h->setSelectionMode(QAbstractItemView::NoSelection);
    largeursColonnes(h, {150, 240, 0, 120, 130});

    // Analyse détaillée de l'IA (page Stock)
    QTableWidget *ia = ui->tableSuggestionsIAStock;
    ia->setColumnCount(7);
    ia->setHorizontalHeaderLabels({"Alternative", "Catégorie", "Stock", "Pertinence",
                                   "Pourquoi cette alternative ?", "Avantages et précautions", "Décision"});
    preparerTableau(ia);
    ia->setSelectionMode(QAbstractItemView::NoSelection);
    ia->setWordWrap(true);
    largeursColonnes(ia, {190, 125, 70, 110, 0, 0, 190});
    ia->hide();
}

void GPetManager::configurerGraphiques()
{
    // Chaque graphique est une image (QPainter) affichée dans un QLabel qui remplit sa zone
    auto placer = [this](QWidget *zone) {
        QLabel *lbl = new QLabel(zone);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        QVBoxLayout *l = new QVBoxLayout(zone);
        l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(lbl);
        zone->installEventFilter(this);       // redessiner quand la zone change de taille
        return lbl;
    };
    graphCategories = placer(ui->widgetCamembertStock);

    ui->scrollStock->viewport()->setAutoFillBackground(false);
    ui->scrollReappro->viewport()->setAutoFillBackground(false);
}

void GPetManager::chargerParametres()
{
    const ConfigEmail c = Produit::configurationEmail();
    ui->txtSmtpServeurStock->setText(c.serveur);
    ui->spinSmtpPortStock->setValue(c.port);
    ui->txtSmtpUtilisateurStock->setText(c.utilisateur);
    ui->txtSmtpMotDePasseStock->setText(c.motDePasse);
    ui->txtDestinataireStock->setText(c.destinataire);   // EMAIL du responsable (table EMPLOYE)
    ui->chkAlerteAutoStock->setChecked(Produit::envoiAutomatique());
    ui->txtCleIAStock->setText(Produit::cleApiIA());
    ui->txtModeleIAStock->setText(Produit::modeleIA());

    // Valeurs placées sans déclencher l'enregistrement
    ui->spinIntervalleStock->blockSignals(true);
    ui->spinFacteurStock->blockSignals(true);
    ui->spinIntervalleStock->setValue(Produit::intervalleMinutes());
    ui->spinFacteurStock->setValue(Produit::facteurStockCible());
    ui->spinIntervalleStock->blockSignals(false);
    ui->spinFacteurStock->blockSignals(false);

    timerSurveillance->start(Produit::intervalleMinutes() * 60 * 1000);
}

void GPetManager::chargerFournisseurs()
{
    // Le fournisseur n'est pas un attribut de STOCK (MR commun) : il est retrouvé
    // grâce à la catégorie du produit (FOURNISSEUR.TYPEPRODUIT = STOCK.CATEGORIE)
    fournisseurs = Ptmp.fournisseurParProduit();
}

// =====================================================================
//                         AFFICHAGE (READ)
// =====================================================================

void GPetManager::rafraichir()
{
    fournisseurs = Ptmp.fournisseurParProduit();   // les fournisseurs ont pu changer
    afficherTableau();
    mettreAJourCartes();
    mettreAJourAlertes();
    mettreAJourGraphiques();
    afficherSousSeuil();
    afficherHistorique();
    if (!ui->txtDestinataireStock->hasFocus())   // ne pas écraser une saisie en cours
        ui->txtDestinataireStock->setText(Produit::emailResponsableStock());   // EMPLOYE.EMAIL
}

// Le modèle est redemandé à la classe Produit après chaque ajout, modification
// ou suppression : l'affichage est donc toujours actualisé.
void GPetManager::afficherTableau()
{
    QTableView *t = ui->tableStock;
    QAbstractItemModel *ancienModele = t->model();
    QItemSelectionModel *ancienneSelection = t->selectionModel();

    QSqlQueryModel *model = Ptmp.afficher(ui->txtRechercheStock->text(), ui->cmbTriStock->currentIndex());
    while (model->canFetchMore()) model->fetchMore();     // toutes les lignes
    t->setModel(model);
    delete ancienneSelection;
    delete ancienModele;

    decorerTableau();
}

// Badges colorés et boutons d'action placés dans les colonnes prévues
void GPetManager::decorerTableau()
{
    QTableView *t = ui->tableStock;
    QAbstractItemModel *m = t->model();
    if (!m) return;

    for (int c = COL_CATEGORIE; c <= COL_PRIX; ++c)
        t->setColumnHidden(c, true);
    largeursColonnes(t, {45, 0, 120, 75, 80, 95, 110, 105, 130});

    int disponibles = 0;
    const int lignes = m->rowCount();
    for (int r = 0; r < lignes; ++r) {
        const int id = m->index(r, COL_ID).data().toInt();
        const QString categorie = m->index(r, COL_CATEGORIE).data().toString();
        const QString statut = m->index(r, COL_STATUT).data().toString();
        if (statut != "Rupture" && statut != "Expire") ++disponibles;

        QString fond, couleur;
        couleursCategorie(categorie, fond, couleur);
        t->setIndexWidget(m->index(r, COL_BADGE_CAT), creerBadge(categorie, fond, couleur));
        t->setIndexWidget(m->index(r, COL_BADGE_STATUT),
                          creerBadge(Produit::libelleStatut(statut), couleurStatut(statut), "white"));
        t->setIndexWidget(m->index(r, COL_ACTIONS), creerActions(id));
    }
    ajusterHauteur(t, lignes);

    const QString filtre = ui->txtRechercheStock->text().trimmed();
    const QString lienIA = " — <a href='ia' style='color:#2A8C86; font-weight:bold'>"
                           "demander une alternative à l'IA</a>";
    if (lignes == 0 && !filtre.isEmpty())
        ui->lblAffichageStock->setText("Aucun produit ne correspond à « " + filtre.toHtmlEscaped() + " »" + lienIA);
    else if (!filtre.isEmpty() && disponibles == 0)
        ui->lblAffichageStock->setText("Les produits trouvés sont indisponibles" + lienIA);
    else
        ui->lblAffichageStock->setText(QString("Affichage de %1 sur %2 produits")
                                           .arg(lignes).arg(Ptmp.nombreProduits()));
}

void GPetManager::mettreAJourCartes()
{
    ui->lblValeurTotalStock->setText(QString::number(Ptmp.nombreProduits()));
    ui->lblValeurReapproStock->setText(QString::number(Ptmp.nombreSousSeuil()));
    ui->lblValeurStock->setText(QLocale(QLocale::French).toString(Ptmp.valeurStock(), 'f', 0) + " TND");
}

void GPetManager::mettreAJourAlertes()
{
    const QList<Produit> liste = Ptmp.listeSousSeuil();

    ui->lblAlerteBadgeStock->setText(QString::number(liste.size()));
    badgeNotif->setText(QString::number(liste.size()));
    badgeNotif->setVisible(!liste.isEmpty());

    const QList<QLabel*> noms  = {ui->lblAlerte1Stock, ui->lblAlerte2Stock, ui->lblAlerte3Stock};
    const QList<QLabel*> infos = {ui->lblQte1Stock, ui->lblQte2Stock, ui->lblQte3Stock};

    for (int i = 0; i < 3; ++i) {
        if (i < liste.size()) {
            const Produit &p = liste[i];
            const QString couleur = p.getQuantite() == 0 ? "#E53935" : "#F5A623";
            noms[i]->setText(QString("<span style='color:%1'>●</span> %2")
                                 .arg(couleur, raccourcir(p.getNom(), 30).toHtmlEscaped()));
            noms[i]->setToolTip(QString("%1\nQuantité : %2 (seuil %3)\nQuantité recommandée : %4")
                                    .arg(p.getNom()).arg(p.getQuantite()).arg(p.getSeuilMin())
                                    .arg(Produit::quantiteRecommandee(p.getQuantite(), p.getSeuilMin(),
                                                                      ui->spinFacteurStock->value())));
            infos[i]->setText(QString("%1 / %2").arg(p.getQuantite()).arg(p.getSeuilMin()));
            noms[i]->show();
            infos[i]->show();
        } else if (i == 0) {
            noms[0]->setText("<span style='color:#2E8B57; font-weight:bold'>Tout est sous contrôle</span>");
            noms[0]->setToolTip(QString());
            noms[0]->show();
            infos[0]->hide();
        } else {
            noms[i]->hide();
            infos[i]->hide();
        }
    }
}

// Métier basique 4 : répartition des produits par catégorie (table STOCK)
void GPetManager::mettreAJourGraphiques()
{
    // Répartition des produits par catégorie
    const QMap<QString, int> parCategorie = Ptmp.repartitionParCategorie();
    const QStringList categories = Produit::categories();
    categoriesNombres.clear();
    for (const QString &c : categories) categoriesNombres << parCategorie.value(c, 0);

    dessinerGraphiques();
}

// ---------------------------------------------------------------------
//  Dessin des graphiques (QPainter) : chaque graphique est une image
//  affichée dans un QLabel, redessinée quand les données ou la taille changent.
// ---------------------------------------------------------------------

// Image vide (transparente) de la taille de la zone, nette sur les écrans haute densité
static QPixmap nouvelleImage(const QSize &taille, qreal ratio)
{
    QPixmap image(taille * ratio);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    return image;
}

// Répartition par catégorie : anneau + légende
static QPixmap dessinerCamembert(const QSize &taille, qreal ratio, const QFont &police,
                                 const QStringList &noms, const QList<double> &valeurs,
                                 const QList<QColor> &couleurs, const QString &unite)
{
    QPixmap image = nouvelleImage(taille, ratio);
    const double largeur = taille.width(), hauteur = taille.height();
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = police;
    f.setPointSize(8);
    p.setFont(f);

    double total = 0;
    for (double v : valeurs) total += v;
    if (total <= 0) {
        p.setPen(QColor("#6B8080"));
        p.drawText(QRectF(0, 0, largeur, hauteur), Qt::AlignCenter, "Aucune donnée");
        return image;
    }

    const double d = std::max(10.0, std::min(hauteur - 10.0, largeur * 0.5));
    const QRectF cercle(8, (hauteur - d) / 2, d, d);

    int angle = 90 * 16;
    for (int i = 0; i < valeurs.size(); ++i) {
        const int span = -qRound(valeurs[i] / total * 360.0 * 16);
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(couleurs[i % couleurs.size()]);
        p.drawPie(cercle, angle, span);
        angle += span;
    }

    // Trou central + total
    const double r = d * 0.30;
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(cercle.center(), r, r);
    QFont fb = f;
    fb.setBold(true);
    p.setFont(fb);
    p.setPen(QColor("#17363A"));
    p.drawText(QRectF(cercle.center().x() - r, cercle.center().y() - r, 2 * r, 2 * r),
               Qt::AlignCenter, QString::number(total, 'f', 0) + "\n" + unite);

    // Légende
    p.setFont(f);
    const double x = cercle.right() + 14;
    double y = hauteur / 2.0 - noms.size() * 36 / 2.0;
    for (int i = 0; i < noms.size() && i < valeurs.size(); ++i) {
        p.setPen(Qt::NoPen);
        p.setBrush(couleurs[i % couleurs.size()]);
        p.drawRoundedRect(QRectF(x, y + 3, 10, 10), 2, 2);
        p.setPen(QColor("#1E3A3A"));
        p.drawText(QPointF(x + 16, y + 12), noms[i]);
        p.setPen(QColor("#6B8080"));
        const int pct = qRound(valeurs[i] / total * 100);
        p.drawText(QPointF(x + 16, y + 27), QString("%1 (%2 %)").arg(valeurs[i], 0, 'f', 0).arg(pct));
        y += 36;
    }
    return image;
}

void GPetManager::dessinerGraphiques()
{
    if (!graphCategories) return;
    const qreal ratio = devicePixelRatioF();

    const QSize tailleCat = ui->widgetCamembertStock->size();
    if (tailleCat.width() > 0 && tailleCat.height() > 0)
        graphCategories->setPixmap(dessinerCamembert(tailleCat, ratio, font(), Produit::categories(),
                                                     categoriesNombres,
                                                     {QColor("#43A047"), QColor("#E53935"), QColor("#1E88E5")},
                                                     "produits"));
}

// =====================================================================
//                         FORMULAIRE / CRUD
// =====================================================================

// Lecture + contrôle de saisie. Retourne false (et prévient l'utilisateur) si invalide.
bool GPetManager::lireFormulaire(Produit &p, bool nouveau)
{
    const int id = nouveau ? ui->spinIdStock->value() : idEnEdition;
    const QString categorie = ui->cmbCategorieStock->currentIndex() > 0
                                  ? ui->cmbCategorieStock->currentText() : QString();

    p = Produit(id, ui->txtNomStock->text(), categorie, ui->spinQuantiteStock->value(),
                ui->spinSeuilStock->value(), ui->spinPrixStock->value(),
                ui->dateExpirationStock->date(), ui->txtEmplacementStock->text());

    QStringList erreurs = p.controleSaisie(nouveau);
    if (nouveau && Ptmp.existe(id))
        erreurs << QString("L'ID %1 est déjà utilisé par un autre produit.").arg(id);
    if (!p.getNom().isEmpty() && Ptmp.nomExiste(p.getNom(), nouveau ? -1 : id))
        erreurs << "Un produit portant ce nom existe déjà.";

    if (!erreurs.isEmpty()) {
        QMessageBox::warning(this, "Contrôle de saisie",
                             "Veuillez corriger les champs suivants :\n\n• " + erreurs.join("\n• "));
        return false;
    }
    return true;
}

void GPetManager::on_btnEnregistrerStock_clicked()
{
    // Récupération des informations saisies + instanciation d'un objet Produit
    Produit P;
    if (!lireFormulaire(P, true)) return;

    bool test = P.ajouter();   // insérer le produit dans la table STOCK

    if (test) {
        rafraichir();          // Refresh (Actualiser)
        QMessageBox::information(nullptr, QObject::tr("Succès"),
                                 QObject::tr("Ajout effectué.\nLe produit « %1 » a été ajouté au stock.")
                                     .arg(P.getNom()), QMessageBox::Ok);
        viderFormulaire();
        verifierStock(true);   // métier 1 : le nouveau produit est-il déjà sous le seuil ?
    } else {
        QMessageBox::critical(nullptr, QObject::tr("Échec"),
                              QObject::tr("Ajout non effectué.\n") + P.derniereErreur(), QMessageBox::Ok);
    }
}

void GPetManager::on_btnModifierStock_clicked()
{
    if (idEnEdition < 0) {
        QMessageBox::information(this, "Modifier",
                                 "Choisissez d'abord un produit (crayon ou double-clic sur une ligne).");
        return;
    }
    Produit P;
    if (!lireFormulaire(P, false)) return;

    bool test = P.modifier();

    if (test) {
        rafraichir();
        QMessageBox::information(nullptr, QObject::tr("Succès"),
                                 QObject::tr("Modification effectuée."), QMessageBox::Ok);
        viderFormulaire();
        verifierStock(true);
    } else {
        QMessageBox::critical(nullptr, QObject::tr("Échec"),
                              QObject::tr("Modification non effectuée.\n") + P.derniereErreur(),
                              QMessageBox::Ok);
    }
}

void GPetManager::on_btnSupprimerStock_clicked()
{
    int id = idEnEdition >= 0 ? idEnEdition : idSelectionne();
    if (id < 0) {
        QMessageBox::information(this, "Supprimer",
            "Sélectionnez un produit dans le tableau, ou chargez-le avec le bouton Modifier (crayon).");
        return;
    }
    supprimerProduit(id);
}

void GPetManager::supprimerProduit(int id)
{
    Produit p;
    if (!p.chargerParId(id)) {
        QMessageBox::warning(this, "Supprimer", QString("Le produit d'ID %1 n'existe pas.").arg(id));
        return;
    }
    if (QMessageBox::question(this, "Supprimer",
            "Voulez-vous vraiment supprimer « " + p.getNom() + " » (ID " + QString::number(id) + ") ?")
        != QMessageBox::Yes)
        return;

    bool test = Ptmp.supprimer(id);   // appel de la méthode supprimer() via l'attribut Ptmp

    if (test) {
        if (idEnEdition == id) viderFormulaire();
        rafraichir();
        QMessageBox::information(nullptr, QObject::tr("Succès"),
                                 QObject::tr("Suppression effectuée."), QMessageBox::Ok);
    } else {
        QMessageBox::critical(nullptr, QObject::tr("Échec"),
                              QObject::tr("Suppression non effectuée.\n") + Ptmp.derniereErreur(),
                              QMessageBox::Ok);
    }
}

void GPetManager::on_btnAnnulerStock_clicked()
{
    viderFormulaire();
    ui->tableStock->clearSelection();
}

int GPetManager::idSelectionne() const
{
    const QModelIndexList lignes = ui->tableStock->selectionModel()
                                       ? ui->tableStock->selectionModel()->selectedRows()
                                       : QModelIndexList();
    if (lignes.isEmpty()) return -1;
    return ui->tableStock->model()->index(lignes.first().row(), COL_ID).data().toInt();
}

void GPetManager::chargerDansFormulaire(int id)
{
    Produit p;
    if (!p.chargerParId(id)) return;

    changerPage(PAGE_STOCK);
    ui->spinIdStock->setValue(p.getIdProduit());
    ui->txtNomStock->setText(p.getNom());
    ui->cmbCategorieStock->setCurrentText(p.getCategorie());
    ui->spinQuantiteStock->setValue(p.getQuantite());
    ui->spinSeuilStock->setValue(p.getSeuilMin());
    ui->spinPrixStock->setValue(p.getPrixUnitaire());
    ui->dateExpirationStock->setDate(p.getDateExpiration());
    ui->txtEmplacementStock->setText(p.getEmplacement());

    idEnEdition = id;
    mettreAJourModeFormulaire();
    mettreAJourStatutFormulaire();
    ui->scrollStock->verticalScrollBar()->setValue(0);
    ui->txtNomStock->setFocus();

    // Produit indisponible : l'IA propose directement des alternatives
    const QString statut = Produit::calculerStatut(p.getQuantite(), p.getSeuilMin(), p.getDateExpiration());
    if (statut == "Rupture" || statut == "Expire")
        demanderAlternatives(p.getNom(), p.getCategorie(), id);
}

// Mode "Ajout" : Enregistrer actif, ID modifiable.
// Mode "Modification" : Modifier et Annuler actifs, ID verrouillé (clé primaire).
void GPetManager::mettreAJourModeFormulaire()
{
    const bool edition = (idEnEdition >= 0);
    ui->btnEnregistrerStock->setEnabled(!edition);
    ui->btnModifierStock->setEnabled(edition);
    ui->btnAnnulerStock->setEnabled(edition);
    ui->spinIdStock->setEnabled(!edition);

    if (edition)
        ui->lblFormTitreStock->setText("Modifier : " + raccourcir(ui->txtNomStock->text(), 22));
    else
        ui->lblFormTitreStock->setText("Ajouter un produit");
}

void GPetManager::mettreAJourStatutFormulaire()
{
    const QString statut = Produit::calculerStatut(ui->spinQuantiteStock->value(), ui->spinSeuilStock->value(),
                                                   ui->dateExpirationStock->date());
    ui->txtStatutStock->setText(Produit::libelleStatut(statut));
    ui->txtStatutStock->setStyleSheet(QString("QLineEdit { background:#F4F7F7; font-weight:bold; color:%1; }")
                                          .arg(couleurStatut(statut)));
}

void GPetManager::viderFormulaire()
{
    ui->spinIdStock->setValue(Ptmp.prochainId());
    ui->txtNomStock->clear();
    ui->cmbCategorieStock->setCurrentIndex(0);
    ui->spinQuantiteStock->setValue(0);
    ui->spinSeuilStock->setValue(0);
    ui->spinPrixStock->setValue(0);
    ui->dateExpirationStock->setDate(QDate::currentDate().addMonths(6));
    ui->txtEmplacementStock->clear();
    idEnEdition = -1;
    mettreAJourModeFormulaire();
    mettreAJourStatutFormulaire();
}

// Sortie de stock (utilisation d'un produit) = UPDATE de la quantité.
// Produit indisponible ou quantité insuffisante -> l'IA propose des alternatives.
void GPetManager::sortieDeStock(int id)
{
    Produit p;
    if (!p.chargerParId(id)) return;

    const QString statut = Produit::calculerStatut(p.getQuantite(), p.getSeuilMin(), p.getDateExpiration());
    if (statut == "Rupture" || statut == "Expire") {
        afficherToast("ia_teal", "Produit indisponible",
                      "« " + p.getNom() + " » est " + (statut == "Expire" ? "expiré" : "en rupture")
                          + " : l'IA recherche des alternatives.", "#2A8C86");
        demanderAlternatives(p.getNom(), p.getCategorie(), id);
        return;
    }

    bool ok = false;
    const int q = QInputDialog::getInt(this, "Sortie de stock",
        QString("Quantité utilisée pour « %1 » (en stock : %2) :").arg(p.getNom()).arg(p.getQuantite()),
        1, 1, 100000, 1, &ok);
    if (!ok) return;

    if (q > p.getQuantite()) {
        afficherToast("ia_teal", "Stock insuffisant",
                      QString("Seulement %1 unité(s) de « %2 » : l'IA recherche des alternatives.")
                          .arg(p.getQuantite()).arg(p.getNom()), "#F5A623");
        demanderAlternatives(p.getNom(), p.getCategorie(), id);
        return;
    }

    if (Ptmp.retirerQuantite(id, q)) {
        rafraichir();
        afficherToast("check_green", "Sortie de stock enregistrée",
                      QString("%1 unité(s) de « %2 » retirée(s) du stock.")
                          .arg(q).arg(p.getNom()), "#2E8B57");
        verifierStock(true);      // métier 1 : le seuil est-il atteint ?
    } else {
        QMessageBox::critical(this, "Échec", "Sortie de stock non effectuée.\n" + Ptmp.derniereErreur());
    }
}

// =====================================================================
//          MÉTIER 1 : ALERTE AUTOMATIQUE DE RÉAPPROVISIONNEMENT
// =====================================================================

// Surveillance : appelée au démarrage, après chaque Create/Update/sortie
// de stock et à intervalle régulier (timer).
void GPetManager::verifierStock(bool automatique)
{
    const QList<Produit> sousSeuil = Ptmp.listeSousSeuil();
    Produit::actualiserSuivi(sousSeuil);
    const QList<Produit> nouveaux = Produit::produitsNonSignales(sousSeuil);
    afficherSousSeuil();

    if (nouveaux.isEmpty()) {
        if (!automatique)
            afficherToast("check_green", "Contrôle du stock",
                          sousSeuil.isEmpty() ? QString("Aucun produit n'a atteint son seuil minimal.")
                                              : QString("Tous les produits sous le seuil ont déjà été signalés."),
                          "#2E8B57");
        return;
    }

    auto voir = [this]() { changerPage(PAGE_ALERTES); };
    const QString resume = QString("%1 produit(s) ont atteint le seuil minimal.").arg(nouveaux.size());

    if (automatique && (!Produit::envoiAutomatique() || echecEnvoiAuto)) {
        afficherToast("warning_orange", "Réapprovisionnement nécessaire", resume, "#F5A623", "Voir", voir);
        return;
    }
    if (!Produit::configurationComplete(Produit::configurationEmail())) {
        afficherToast("warning_orange", "Alerte e-mail non configurée",
                      resume + " Renseignez les paramètres SMTP et l'e-mail du responsable du stock (table des employés).", "#F5A623",
                      "Configurer", voir);
        return;
    }
    envoyerAlerte(nouveaux, automatique);
}

bool GPetManager::envoyerAlerte(const QList<Produit> &produits, bool automatique)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString erreur;
    const bool ok = Produit::envoyerAlerte(produits, fournisseurs, automatique, erreur);
    QApplication::restoreOverrideCursor();

    afficherSousSeuil();
    afficherHistorique();

    if (ok) {
        echecEnvoiAuto = false;
        afficherToast("mail_teal", "Alerte e-mail envoyée",
                      QString("%1 produit(s) signalé(s) à %2.")
                          .arg(produits.size()).arg(Produit::configurationEmail().destinataire), "#2A8C86");
    } else if (automatique) {
        echecEnvoiAuto = true;
        afficherToast("warning_red", "Échec de l'alerte e-mail", erreur, "#E53935",
                      "Paramètres", [this]() { changerPage(PAGE_ALERTES); });
    } else {
        QMessageBox::critical(this, "Échec de l'envoi", "L'alerte n'a pas pu être envoyée :\n\n" + erreur);
    }
    return ok;
}

void GPetManager::on_btnVerifierStock_clicked()
{
    Ptmp.actualiserStatuts();
    rafraichir();
    verifierStock(false);
}

void GPetManager::on_btnEnvoyerAlerteStock_clicked()
{
    const QList<Produit> liste = Ptmp.listeSousSeuil();
    if (liste.isEmpty()) {
        QMessageBox::information(this, "Alerte e-mail", "Aucun produit n'a atteint son seuil minimal.");
        return;
    }
    if (!Produit::configurationComplete(Produit::configurationEmail())) {
        QMessageBox::warning(this, "Alerte e-mail",
                             "Renseignez puis enregistrez les paramètres e-mail (serveur, expéditeur, "
                             "mot de passe d'application et e-mail du responsable).");
        ui->txtSmtpUtilisateurStock->setFocus();
        return;
    }
    envoyerAlerte(liste, false);
}

void GPetManager::afficherSousSeuil()
{
    const QList<Produit> liste = Ptmp.listeSousSeuil();
    const int facteur = ui->spinFacteurStock->value();
    const QList<Produit> nonSignales = Produit::produitsNonSignales(liste);

    QTableWidget *t = ui->tableSousSeuilStock;
    t->setRowCount(0);
    t->setRowCount(liste.size());
    double total = 0;
    for (int l = 0; l < liste.size(); ++l) {
        const Produit &p = liste[l];
        const int qte = Produit::quantiteRecommandee(p.getQuantite(), p.getSeuilMin(), facteur);
        total += qte * p.getPrixUnitaire();

        t->setItem(l, 0, new QTableWidgetItem(QString::number(p.getIdProduit())));
        t->setItem(l, 1, new QTableWidgetItem(iconeCategorie(p.getCategorie()), p.getNom()));
        QString fond, couleur;
        couleursCategorie(p.getCategorie(), fond, couleur);
        t->setCellWidget(l, 2, creerBadge(p.getCategorie(), fond, couleur));
        QTableWidgetItem *itQte = new QTableWidgetItem(QString::number(p.getQuantite()));
        itQte->setForeground(QColor(p.getQuantite() == 0 ? "#C62828" : "#E08A00"));
        t->setItem(l, 3, itQte);
        t->setItem(l, 4, new QTableWidgetItem(QString::number(p.getSeuilMin())));
        t->setCellWidget(l, 5, creerBadge(QString::number(qte) + " unités", "#E4F2F1", "#1F7A6E"));
        t->setItem(l, 6, new QTableWidgetItem(QLocale(QLocale::French).toString(qte * p.getPrixUnitaire(), 'f', 3)
                                              + " TND"));
        t->setItem(l, 7, new QTableWidgetItem(fournisseurs.value(p.getIdProduit(), "Non renseigné")));
        const QDateTime derniere = Produit::derniereAlerte(p.getIdProduit());
        t->setItem(l, 8, new QTableWidgetItem(derniere.isValid() ? derniere.toString("dd/MM/yyyy HH:mm")
                                                                 : QString("En attente")));

        QWidget *actions = new QWidget;
        QHBoxLayout *lay = new QHBoxLayout(actions);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(2);
        QPushButton *btnEdit = creerBoutonIcone("pencil_orange", "Modifier ce produit (réapprovisionner)");
        QPushButton *btnIA   = creerBoutonIcone("ia_teal", "Alternatives proposées par l'IA");
        lay->addWidget(btnEdit);
        lay->addWidget(btnIA);
        lay->addStretch();
        const int id = p.getIdProduit();
        const QString nom = p.getNom(), categorie = p.getCategorie();
        connect(btnEdit, &QPushButton::clicked, this, [this, id]() { chargerDansFormulaire(id); });
        connect(btnIA, &QPushButton::clicked, this, [this, id, nom, categorie]() {
            changerPage(PAGE_STOCK);
            demanderAlternatives(nom, categorie, id);
        });
        t->setCellWidget(l, 9, actions);
    }
    ajusterHauteur(t, liste.size());
    t->setVisible(!liste.isEmpty());
    ui->lblAucunSousSeuilStock->setVisible(liste.isEmpty());
    ui->btnEnvoyerAlerteStock->setEnabled(!liste.isEmpty());

    ui->lblCompteursStock->setText(
        QString("<b>%1</b> produit(s) au seuil minimal · <b>%2</b> déjà signalé(s) · "
                "<b style='color:#E08A00'>%3</b> en attente d'alerte · Montant estimé : <b>%4 TND</b> · "
                "Envoi automatique : <b>%5</b>")
            .arg(liste.size()).arg(liste.size() - nonSignales.size()).arg(nonSignales.size())
            .arg(QLocale(QLocale::French).toString(total, 'f', 3))
            .arg(Produit::envoiAutomatique() ? QString("activé") : QString("désactivé")));
}

void GPetManager::afficherHistorique()
{
    const QList<EntreeHistorique> liste = Produit::historiqueAlertes();
    QTableWidget *t = ui->tableHistoriqueStock;
    t->setRowCount(0);
    t->setRowCount(liste.size());
    for (int l = 0; l < liste.size(); ++l) {
        const EntreeHistorique &e = liste[l];
        t->setItem(l, 0, new QTableWidgetItem(e.date.toString("dd/MM/yyyy HH:mm")));
        t->setItem(l, 1, new QTableWidgetItem(e.destinataire));
        QTableWidgetItem *itProduits = new QTableWidgetItem(e.produits);
        itProduits->setToolTip(e.produits);
        t->setItem(l, 2, itProduits);
        t->setItem(l, 3, new QTableWidgetItem(e.automatique ? "Automatique" : "Manuel"));
        QWidget *badge = creerBadge(e.succes ? "Envoyé" : "Échec",
                                    e.succes ? "#2E8B57" : "#E53935", "white");
        badge->setToolTip(e.detail);
        t->setCellWidget(l, 4, badge);
    }
    ajusterHauteur(t, liste.size());
    t->setVisible(!liste.isEmpty());
    ui->lblAucuneAlerteStock->setVisible(liste.isEmpty());
    ui->btnViderHistoriqueStock->setEnabled(!liste.isEmpty());
}

ConfigEmail GPetManager::lireConfigEmail() const
{
    ConfigEmail c;
    c.serveur      = ui->txtSmtpServeurStock->text().trimmed();
    c.port         = ui->spinSmtpPortStock->value();
    c.utilisateur  = ui->txtSmtpUtilisateurStock->text().trimmed();
    c.motDePasse   = ui->txtSmtpMotDePasseStock->text().remove(' ');   // Gmail l'affiche par blocs
    c.destinataire = ui->txtDestinataireStock->text().trimmed();   // enregistré dans EMPLOYE.EMAIL
    return c;
}

void GPetManager::on_btnEnregistrerConfigStock_clicked()
{
    const ConfigEmail c = lireConfigEmail();
    static const QRegularExpression regEmail("^[\\w.+-]+@[\\w-]+(\\.[\\w-]+)+$");

    QStringList erreurs;
    if (!c.utilisateur.isEmpty() && !regEmail.match(c.utilisateur).hasMatch())
        erreurs << "L'e-mail de l'expéditeur est invalide.";
    if (c.serveur.isEmpty())
        erreurs << "Le serveur SMTP est obligatoire.";

    // E-mail du responsable du stock : enregistré dans la base (EMPLOYE.EMAIL)
    const bool emailModifie = (c.destinataire != Produit::emailResponsableStock());
    if (emailModifie) {
        if (c.destinataire.isEmpty())
            erreurs << "L'e-mail du responsable du stock est obligatoire.";
        else if (!regEmail.match(c.destinataire).hasMatch())
            erreurs << "L'e-mail du responsable du stock est invalide.";
    }
    if (!erreurs.isEmpty()) {
        QMessageBox::warning(this, "Contrôle de saisie", "• " + erreurs.join("\n• "));
        return;
    }
    if (emailModifie) {
        QString erreurBd;
        if (!Produit::enregistrerEmailResponsable(c.destinataire, erreurBd)) {
            QMessageBox::warning(this, "E-mail du responsable", erreurBd);
            return;
        }
    }

    Produit::enregistrerParametres(c, ui->chkAlerteAutoStock->isChecked(), ui->spinIntervalleStock->value(),
                                   ui->spinFacteurStock->value(), ui->txtCleIAStock->text(),
                                   ui->txtModeleIAStock->text());
    timerSurveillance->start(ui->spinIntervalleStock->value() * 60 * 1000);
    echecEnvoiAuto = false;
    afficherSousSeuil();
    afficherToast("check_green", "Paramètres enregistrés",
                  Produit::configurationComplete(c) ? QString("L'alerte e-mail est prête.")
                                  : QString("Paramètres e-mail encore incomplets."),
                  "#2E8B57");
}

void GPetManager::on_btnTesterEmailStock_clicked()
{
    const ConfigEmail c = lireConfigEmail();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString erreur;
    const bool ok = Produit::envoyerTest(c, erreur);
    QApplication::restoreOverrideCursor();

    if (ok)
        QMessageBox::information(this, "Test réussi",
                                 "Un e-mail de test a été envoyé à " + c.destinataire + ".");
    else
        QMessageBox::critical(this, "Test échoué", erreur);
}

void GPetManager::on_btnViderHistoriqueStock_clicked()
{
    if (QMessageBox::question(this, "Historique", "Vider l'historique des alertes e-mail ?")
        != QMessageBox::Yes)
        return;
    Produit::viderHistoriqueAlertes();
    afficherHistorique();
}

// =====================================================================
//       MÉTIER 2 : SUGGESTION INTELLIGENTE DE PRODUITS ALTERNATIFS (IA)
// =====================================================================

void GPetManager::on_btnDemanderIAStock_clicked()
{
    const QString besoin = ui->txtBesoinIAStock->text().trimmed();
    if (besoin.length() < 3) {
        QMessageBox::information(this, "Assistant IA",
                                 "Décrivez le produit recherché (au moins 3 caractères), "
                                 "par exemple : « vermifuge pour chat ».");
        ui->txtBesoinIAStock->setFocus();
        return;
    }
    demanderAlternatives(besoin, QString(), -1);
}

void GPetManager::demanderAlternatives(const QString &besoin, const QString &categorie, int idExclu)
{
    if (besoin.trimmed().isEmpty() || iaEnCours) return;
    besoinIA = besoin.trimmed();

    ui->txtBesoinIAStock->setText(besoinIA);
    ui->lblAltPourStock->setText("Analyse en cours pour : " + raccourcir(besoinIA, 26));
    ui->btnDemanderIAStock->setEnabled(false);
    ui->frameAlt1Stock->hide();
    ui->frameAlt2Stock->hide();
    ui->lblAucuneAltStock->setText(Produit::iaConfiguree() ? "L'IA analyse le catalogue…"
                                                           : "Recherche locale…");
    ui->lblAucuneAltStock->show();

    // Tout le travail (lecture du catalogue STOCK + appel de l'IA) est fait par la classe Produit
    iaEnCours = true;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString conseil, avertissement;
    bool viaIA = false;
    const QList<SuggestionIA> suggestions =
        Ptmp.suggererAlternatives(besoinIA, categorie, idExclu, conseil, viaIA, avertissement);
    QApplication::restoreOverrideCursor();
    iaEnCours = false;

    afficherSuggestionsIA(suggestions, conseil, viaIA, avertissement);
}

void GPetManager::afficherSuggestionsIA(const QList<SuggestionIA> &suggestions, const QString &conseil,
                                        bool viaIA, const QString &avertissement)
{
    suggestionsIA = suggestions;
    ui->btnDemanderIAStock->setEnabled(true);
    ui->lblAltPourStock->setText("Pour : " + raccourcir(besoinIA, 24)
                                 + (viaIA ? "  ·  IA Gemini" : "  ·  moteur local"));

    // ---- Panneau compact (2 cartes) ----
    const QList<QFrame*> cadres = {ui->frameAlt1Stock, ui->frameAlt2Stock};
    const QList<QLabel*> icones = {ui->lblAltIcone1Stock, ui->lblAltIcone2Stock};
    const QList<QLabel*> noms   = {ui->lblAltNom1Stock, ui->lblAltNom2Stock};
    const QList<QLabel*> scores = {ui->lblAltCat1Stock, ui->lblAltCat2Stock};
    const QList<QLabel*> infos  = {ui->lblAltQte1Stock, ui->lblAltQte2Stock};
    for (int k = 0; k < 2; ++k) {
        if (k < suggestions.size()) {
            const SuggestionIA &s = suggestions[k];
            const QString couleur = s.pertinence >= 75 ? "#2E8B57" : (s.pertinence >= 50 ? "#E08A00" : "#6B8080");
            icones[k]->setPixmap(iconeCategorie(s.categorie).pixmap(28, 28));
            noms[k]->setText(raccourcir(s.nom, 26));
            scores[k]->setText(QString("<span style='color:%1; font-weight:bold'>Pertinence : %2 %</span>")
                                   .arg(couleur).arg(s.pertinence));
            infos[k]->setText(QString("Stock : %1 · %2").arg(s.quantite).arg(s.categorie));
            cadres[k]->setToolTip(s.raison + "\n\n" + s.avantages);
            cadres[k]->show();
        } else {
            cadres[k]->hide();
        }
    }
    ui->lblAucuneAltStock->setText("Aucune alternative pertinente n'est disponible en stock.");
    ui->lblAucuneAltStock->setVisible(suggestions.isEmpty());

    // ---- Analyse détaillée (justifications) ----
    QString texte = "<b>Besoin analysé :</b> " + besoinIA.toHtmlEscaped();
    if (!conseil.isEmpty())
        texte += "<br><b>" + QString(viaIA ? "Conseil de l'IA" : "Remarque") + " :</b> " + conseil.toHtmlEscaped();
    if (!avertissement.isEmpty())
        texte += "<br><span style='color:#C62828'><b>IA indisponible :</b> " + avertissement.toHtmlEscaped()
                 + "</span>";
    texte += "<br><span style='color:#6B8080'>Ces propositions sont une aide : la décision finale "
             "reste à l'utilisateur.</span>";
    ui->lblConseilIAStock->setText(texte);

    QTableWidget *t = ui->tableSuggestionsIAStock;
    t->setRowCount(0);
    t->setRowCount(suggestions.size());
    for (int l = 0; l < suggestions.size(); ++l) {
        const SuggestionIA &s = suggestions[l];
        t->setItem(l, 0, new QTableWidgetItem(iconeCategorie(s.categorie), s.nom));
        QString fond, couleur;
        couleursCategorie(s.categorie, fond, couleur);
        t->setCellWidget(l, 1, creerBadge(s.categorie, fond, couleur));
        t->setItem(l, 2, new QTableWidgetItem(QString::number(s.quantite)));
        const QString fondScore = s.pertinence >= 75 ? "#2E8B57" : (s.pertinence >= 50 ? "#F5A623" : "#90A4A4");
        t->setCellWidget(l, 3, creerBadge(QString::number(s.pertinence) + " %", fondScore, "white"));
        t->setItem(l, 4, new QTableWidgetItem(s.raison));
        t->setItem(l, 5, new QTableWidgetItem(s.avantages));

        QWidget *decision = new QWidget;
        QHBoxLayout *lay = new QHBoxLayout(decision);
        lay->setContentsMargins(4, 0, 4, 0);
        lay->setSpacing(6);
        QPushButton *btnUtiliser = new QPushButton("Utiliser");
        QPushButton *btnVoir = new QPushButton("Voir");
        btnUtiliser->setToolTip("Sortie de stock de ce produit à la place du produit demandé");
        btnVoir->setToolTip("Afficher ce produit dans le formulaire");
        btnUtiliser->setStyleSheet("QPushButton{background:#2A8C86;color:white;border:none;border-radius:6px;"
                                   "padding:6px 10px;font-weight:bold;} QPushButton:hover{background:#237872;}");
        btnVoir->setStyleSheet("QPushButton{background:white;color:#2A8C86;border:1px solid #2A8C86;"
                               "border-radius:6px;padding:5px 10px;} QPushButton:hover{background:#E6F2F1;}");
        for (QPushButton *b : {btnUtiliser, btnVoir}) {
            b->setCursor(Qt::PointingHandCursor);
            lay->addWidget(b);
        }
        lay->addStretch();
        const int id = s.idProduit;
        connect(btnUtiliser, &QPushButton::clicked, this, [this, id]() {
            QTimer::singleShot(0, this, [this, id]() { sortieDeStock(id); });
        });
        connect(btnVoir, &QPushButton::clicked, this, [this, id]() { chargerDansFormulaire(id); });
        t->setCellWidget(l, 6, decision);
    }
    t->setVisible(!suggestions.isEmpty());
    // Hauteur des lignes calculée une fois le tableau affiché (largeur réelle connue)
    QTimer::singleShot(0, this, [t]() {
        t->resizeRowsToContents();
        int hauteur = 38 + 4;
        for (int l = 0; l < t->rowCount(); ++l) {
            t->setRowHeight(l, std::max(t->rowHeight(l) + 12, 48));
            hauteur += t->rowHeight(l);
        }
        t->setFixedHeight(hauteur);
    });
    ui->lblAucuneSuggestionIAStock->setVisible(suggestions.isEmpty());
    ui->lblAucuneSuggestionIAStock->setText("Aucune alternative pertinente n'est disponible en stock pour ce besoin.");

    if (!avertissement.isEmpty())
        afficherToast("warning_orange", "IA indisponible : moteur local utilisé", avertissement, "#F5A623");
}

// =====================================================================
//                         NOTIFICATIONS
// =====================================================================

void GPetManager::afficherNotifications()
{
    QMenu menu(this);
    menu.setStyleSheet("QMenu{background:white;border:1px solid #E0E8E8;padding:6px;}"
                       "QMenu::item{padding:7px 16px;color:#1E3A3A;}"
                       "QMenu::item:selected{background:#E6F2F1;}"
                       "QMenu::item:disabled{color:#6B8080;}"
                       "QMenu::separator{height:1px;background:#E0E8E8;margin:4px 8px;}");

    const QList<Produit> liste = Ptmp.listeSousSeuil();
    if (liste.isEmpty())
        menu.addAction(icone("check_green"), "Aucune alerte : le stock est sous contrôle")->setEnabled(false);

    for (const Produit &p : liste) {
        const int id = p.getIdProduit();
        const QString nomIcone = p.getQuantite() == 0 ? "warning_red" : "warning_orange";
        QAction *act = menu.addAction(icone(nomIcone),
            QString("%1  —  stock : %2 / seuil : %3").arg(p.getNom()).arg(p.getQuantite()).arg(p.getSeuilMin()));
        connect(act, &QAction::triggered, this, [this, id]() { chargerDansFormulaire(id); });
    }
    menu.addSeparator();
    QAction *ouvrir = menu.addAction(icone("mail_teal"), "Ouvrir les alertes de réapprovisionnement");
    connect(ouvrir, &QAction::triggered, this, [this]() { changerPage(PAGE_ALERTES); });

    menu.exec(ui->btnNotif->mapToGlobal(QPoint(0, ui->btnNotif->height())));
}

// =====================================================================
//                         NOTIFICATION "TOAST"
// =====================================================================

void GPetManager::afficherToast(const QString &nomIcone, const QString &titre, const QString &message,
                                const QString &couleur, const QString &texteBouton,
                                std::function<void()> action)
{
    if (toast) toast->deleteLater();

    QFrame *cadre = new QFrame(ui->centralwidget);
    cadre->setObjectName("toast");
    cadre->setStyleSheet(QString("#toast { background:white; border:1px solid #E0E8E8;"
                                 "border-left:6px solid %1; border-radius:10px; }").arg(couleur));
    QGraphicsDropShadowEffect *ombre = new QGraphicsDropShadowEffect(cadre);
    ombre->setBlurRadius(24);
    ombre->setOffset(0, 4);
    ombre->setColor(QColor(0, 0, 0, 60));
    cadre->setGraphicsEffect(ombre);

    QHBoxLayout *lay = new QHBoxLayout(cadre);
    lay->setContentsMargins(14, 12, 10, 12);
    lay->setSpacing(12);

    QLabel *lblIcone = new QLabel;
    lblIcone->setPixmap(GPetManager::icone(nomIcone).pixmap(28, 28));
    lblIcone->setFixedSize(28, 28);
    QLabel *lblTexte = new QLabel(QString("<b style='color:#17363A; font-size:13px'>%1</b><br>"
                                          "<span style='color:#5F7373; font-size:12px'>%2</span>")
                                      .arg(titre.toHtmlEscaped(), message.toHtmlEscaped()));
    lblTexte->setWordWrap(true);
    lay->addWidget(lblIcone);
    lay->addWidget(lblTexte, 1);

    if (!texteBouton.isEmpty() && action) {
        QPushButton *btn = new QPushButton(texteBouton);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setStyleSheet(QString("QPushButton{background:%1;color:white;border:none;border-radius:6px;"
                                   "padding:7px 12px;font-weight:bold;}"
                                   "QPushButton:hover{background:#17363A;}").arg(couleur));
        connect(btn, &QPushButton::clicked, this, [this, action]() {
            if (toast) toast->hide();
            QTimer::singleShot(0, this, action);
        });
        lay->addWidget(btn);
    }

    QPushButton *fermer = new QPushButton("×");
    fermer->setFixedSize(26, 26);
    fermer->setCursor(Qt::PointingHandCursor);
    fermer->setStyleSheet("QPushButton{border:none;background:transparent;color:#6B8080;font-size:14px;}"
                          "QPushButton:hover{color:#17363A;}");
    connect(fermer, &QPushButton::clicked, cadre, &QWidget::hide);
    lay->addWidget(fermer, 0, Qt::AlignTop);

    cadre->setFixedWidth(470);
    cadre->adjustSize();
    cadre->move(ui->centralwidget->width() - cadre->width() - 28,
                ui->centralwidget->height() - cadre->height() - 28);
    cadre->show();
    cadre->raise();

    toast = cadre;
    timerToast->start(texteBouton.isEmpty() ? 5000 : 9000);
}

// =====================================================================
//                         OUTILS D'AFFICHAGE
// =====================================================================

void GPetManager::ajusterHauteur(QAbstractItemView *vue, int lignes, int hauteurLigne)
{
    const int visibles = std::max(1, std::min(lignes, 10));
    vue->setFixedHeight(38 + visibles * hauteurLigne + 4);   // 38 = hauteur de l'en-tête
}

// Icône dessinée stockée dans les ressources (dossier icones/)
QIcon GPetManager::icone(const QString &nom)
{
    return QIcon(":/icones/" + nom + ".png");
}

QIcon GPetManager::iconeCategorie(const QString &categorie) const
{
    if (categorie == "Alimentation") return icone("bowl_green");
    if (categorie == "Médicament")   return icone("pill_red");
    return icone("tag_blue");
}

void GPetManager::couleursCategorie(const QString &categorie, QString &fond, QString &couleur)
{
    if (categorie == "Alimentation")    { fond = "#DFF3E6"; couleur = "#2E7D32"; }
    else if (categorie == "Médicament") { fond = "#FDE3E3"; couleur = "#C62828"; }
    else                                { fond = "#E3EEFB"; couleur = "#1565C0"; }
}

QString GPetManager::couleurStatut(const QString &statutBD)
{
    if (statutBD == "Disponible") return "#2E8B57";
    if (statutBD == "Stock bas")  return "#F5A623";
    return "#E53935";                         // Rupture / Expiré
}

QWidget *GPetManager::creerBadge(const QString &texte, const QString &fond, const QString &couleur)
{
    QWidget *w = new QWidget;
    QHBoxLayout *lay = new QHBoxLayout(w);
    lay->setContentsMargins(4, 0, 4, 0);

    QLabel *lbl = new QLabel(texte);
    lbl->setAlignment(Qt::AlignCenter);
    lbl->setFixedHeight(24);
    lbl->setStyleSheet(QString("background-color:%1; color:%2; border-radius:12px;"
                               "padding:0 10px; font-size:11px; font-weight:bold;")
                           .arg(fond, couleur));
    lay->addWidget(lbl);
    lay->addStretch();
    return w;
}

QPushButton *GPetManager::creerBoutonIcone(const QString &nomIcone, const QString &infobulle)
{
    QPushButton *b = new QPushButton;
    b->setIcon(icone(nomIcone));
    b->setToolTip(infobulle);
    b->setFixedSize(28, 28);
    b->setIconSize(QSize(18, 18));
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet("QPushButton{border:none;background:transparent;}"
                     "QPushButton:hover{background:#E6F2F1;border-radius:6px;}");
    return b;
}

QWidget *GPetManager::creerActions(int id)
{
    QWidget *w = new QWidget;
    QHBoxLayout *lay = new QHBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(2);

    QPushButton *btnSortie = creerBoutonIcone("sortie_teal", "Sortie de stock (utilisation)");
    QPushButton *btnEdit   = creerBoutonIcone("pencil_orange", "Modifier");
    QPushButton *btnIA     = creerBoutonIcone("ia_teal", "Alternatives proposées par l'IA");
    QPushButton *btnSuppr  = creerBoutonIcone("trash_red", "Supprimer");
    for (QPushButton *b : {btnSortie, btnEdit, btnIA, btnSuppr}) lay->addWidget(b);
    lay->addStretch();

    connect(btnEdit, &QPushButton::clicked, this, [this, id]() { chargerDansFormulaire(id); });
    connect(btnIA, &QPushButton::clicked, this, [this, id]() {
        Produit p;
        if (p.chargerParId(id)) demanderAlternatives(p.getNom(), p.getCategorie(), id);
    });
    // Ces actions reconstruisent le tableau : on les lance juste après le clic
    connect(btnSortie, &QPushButton::clicked, this, [this, id]() {
        QTimer::singleShot(0, this, [this, id]() { sortieDeStock(id); });
    });
    connect(btnSuppr, &QPushButton::clicked, this, [this, id]() {
        QTimer::singleShot(0, this, [this, id]() { supprimerProduit(id); });
    });
    return w;
}

// =====================================================================
//    MÉTIER BASIQUE 3 : FICHE DE COMMANDE DE RÉAPPROVISIONNEMENT (EXCEL)
// =====================================================================

void GPetManager::genererFicheCommande()
{
    const QList<Produit> liste = Ptmp.listeSousSeuil();   // produits à réapprovisionner
    if (liste.isEmpty()) {
        QMessageBox::information(this, "Fiche de commande",
                                 "Aucun produit n'a atteint son seuil minimal : rien à commander.");
        return;
    }

    const QString numero = Produit::numeroCommande();
    const QString dossier = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString chemin = QFileDialog::getSaveFileName(this, "Enregistrer la fiche de commande",
                                                  dossier + "/Fiche_commande_" + numero + ".xlsx",
                                                  "Classeur Excel (*.xlsx)");
    if (chemin.isEmpty()) return;
    if (!chemin.endsWith(".xlsx", Qt::CaseInsensitive)) chemin += ".xlsx";

    QString erreur;
    if (!Produit::genererFicheCommande(chemin, liste, fournisseurs, ui->spinFacteurStock->value(), numero, erreur)) {
        QMessageBox::critical(this, "Fiche de commande", "La fiche n'a pas pu être générée :\n" + erreur);
        return;
    }
    if (QMessageBox::question(this, "Fiche de commande",
            QString("La fiche %1 a été générée (%2 produit(s)) :\n%3\n\nVoulez-vous l'ouvrir dans Excel ?")
                .arg(numero).arg(liste.size()).arg(chemin)) == QMessageBox::Yes)
        QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
}

void GPetManager::on_btnExcelStock_clicked()
{
    genererFicheCommande();
}

void GPetManager::on_btnExcelSuggestionsStock_clicked()
{
    genererFicheCommande();
}

// =====================================================================
// =====================================================================
// === MODULE ANIMAUX ==================================================
// =====================================================================
// 💡 Module Animaux

static const char *STATUT_OK_ANIMAL = "En bonne sant\u00e9";

// âge en mois (jamais négatif)
static int ageMoisAnimal(const QDate &d)
{
    const QDate t = QDate::currentDate();
    int m = (t.year() - d.year()) * 12 + t.month() - d.month();
    if (t.day() < d.day()) --m;
    return qMax(0, m);
}

bool GPetManager::estEnBonneSante(const Animal &a)
{
    return a.statut == QString::fromUtf8(STATUT_OK_ANIMAL);
}

QString GPetManager::ageText(const QDate &d)
{
    QDate t = QDate::currentDate();
    int months = (t.year() - d.year()) * 12 + t.month() - d.month();
    if (t.day() < d.day()) months--;
    if (months < 12) return QString("%1 mois").arg(qMax(0, months));
    int y = months / 12;
    const QString plural = y > 1 ? "s" : "";
    return QString("%1 an%2").arg(y).arg(plural);
}

QPixmap GPetManager::avatar(const Animal &a, int size)
{
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(0, 0, size, size, size * 0.22, size * 0.22);
    p.setClipPath(clip);
    QPixmap src;
    if (!a.photo.isEmpty() && src.load(a.photo)) {
        QPixmap s = src.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawPixmap((size - s.width()) / 2, (size - s.height()) / 2, s);
    } else {
        QColor c = a.espece == "Chien" ? QColor("#F3D9B1")
                   : a.espece == "Chat"  ? QColor("#D5D9DE") : QColor("#E7DDF2");
        p.fillRect(0, 0, size, size, c);
        QFont f = p.font();
        f.setPixelSize(int(size * 0.55));
        p.setFont(f);
        QString e = a.espece == "Chien" ? QStringLiteral("\U0001F436")
                    : a.espece == "Chat"  ? QStringLiteral("\U0001F431") : QStringLiteral("\U0001F430");
        p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, e);
    }
    return out;
}

QLabel *GPetManager::badgeAnimal(const QString &text, const QString &bg, const QString &fg)
{
    auto *l = new QLabel(text);
    l->setStyleSheet(QString("background:%1; color:%2; border-radius:9px;"
                             "padding:3px 10px; font-size:11px; font-weight:600;")
                     .arg(bg, fg));
    return l;
}

QWidget *GPetManager::wrapAnimal(QWidget *w, Qt::Alignment al)
{
    auto *c = new QWidget;
    auto *l = new QHBoxLayout(c);
    l->setContentsMargins(4, 0, 4, 0);
    l->addWidget(w, 0, al);
    return c;
}


// ============================================================ READ depuis Oracle
void GPetManager::chargerAnimaux()
{
    m_animals = Animal::afficher();        // la requête SELECT est dans la classe Animal
    if (m_animals.isEmpty() && !Animal::derniereErreur().isEmpty()
        && QSqlDatabase::database().isOpen())
        QMessageBox::warning(this, "Lecture des animaux", Animal::derniereErreur());
}

// ============================================================ construction de la page Animaux
void GPetManager::configurerPageAnimaux()
{
    chargerAnimaux();

    auto *wrapper = new QWidget;
    wrapper->setObjectName("animauxContent");
    auto *root = new QHBoxLayout(wrapper);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(buildCenter(), 1);
    root->addWidget(buildDetail());

    ui->lbl_pageAnimaux->hide();                       // texte provisoire remplacé par l'interface
    if (QLayout *lay = ui->pageAnimaux->layout()) {
        lay->setContentsMargins(0, 0, 0, 0);
        lay->addWidget(wrapper);
    }

    applyStyleAnimaux();
    refreshTable();
    updateDashboard();
    if (!m_animals.isEmpty()) {
        m_table->selectRow(0);
        showDetail(0);
    } else {
        clearDetail();
    }
}


QWidget *GPetManager::buildAIAskWidget()
{
    auto *box = new QFrame;
    box->setObjectName("aiCard");
    auto *lay = new QVBoxLayout(box);
    lay->setContentsMargins(14, 10, 14, 10);
    lay->setSpacing(8);
    auto *top = new QHBoxLayout;
    auto *lblIcon = new QLabel("\u2728  <b>PetAI Ask</b> - Assistant Interactif");
    lblIcon->setStyleSheet("font-size: 13px; color: #1F5F54;");
    top->addWidget(lblIcon);
    top->addStretch();
    m_aiInput = new QLineEdit;
    m_aiInput->setPlaceholderText("\U0001F4A1 Posez une question (ex: 'Qui est sous surveillance ?', 'Quels chiens ont un vaccin \u00e0 renouveler ?')...");
    m_aiInput->setMinimumHeight(36);
    auto *btnAsk = new QPushButton("Demander");
    btnAsk->setObjectName("primary");
    btnAsk->setFixedHeight(36);
    btnAsk->setCursor(Qt::PointingHandCursor);
    m_aiBtn = btnAsk;
    auto *inputLay = new QHBoxLayout;
    inputLay->addWidget(m_aiInput, 1);
    inputLay->addWidget(btnAsk);
    m_aiResponseLbl = new QLabel("\U0001F4AC Posez une question \u00e0 l'IA pour obtenir une analyse en temps r\u00e9el sur la base de donn\u00e9es.");
    m_aiResponseLbl->setStyleSheet("color: #4A5A5A; font-size: 12px; font-style: italic;");
    m_aiResponseLbl->setWordWrap(true);
    m_aiResponseLbl->setTextFormat(Qt::RichText);
    m_aiResponseLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addLayout(top);
    lay->addLayout(inputLay);
    lay->addWidget(m_aiResponseLbl);
    connect(btnAsk, &QPushButton::clicked, this, &GPetManager::traiterQuestionIA);
    connect(m_aiInput, &QLineEdit::returnPressed, this, &GPetManager::traiterQuestionIA);
    return box;
}

// PetAI Ask : la logique (prompt, appel API Gemini, moteur local de secours) est dans Animal (animal.cpp)
void GPetManager::traiterQuestionIA()
{
    const QString question = m_aiInput->text().trimmed();
    if (question.isEmpty() || !m_aiInput->isEnabled()) return;

    // pendant l'appel réseau : on bloque la saisie pour éviter un second envoi
    m_aiInput->setEnabled(false);
    if (m_aiBtn) m_aiBtn->setEnabled(false);
    m_aiResponseLbl->setText("\u23F3 <b>PetAI</b> r\u00e9fl\u00e9chit...");

    const Animal::ReponseIA r = Animal::questionnerIA(question, m_animals);

    QString html = "\U0001F916 <b>PetAI</b> : " + r.texte;
    if (r.viaIA)
        html += "<br><span style='color:#2A8C86; font-size:11px;'>IA Gemini</span>";
    else {
        html += "<br><span style='color:#8A6D3B; font-size:11px;'>moteur local";
        if (!r.avertissement.isEmpty()) html += " \u2014 " + r.avertissement.toHtmlEscaped();
        html += "</span>";
    }
    m_aiResponseLbl->setText(html);

    m_aiInput->setEnabled(true);
    if (m_aiBtn) m_aiBtn->setEnabled(true);
    m_aiInput->setFocus();
}

// ============================================================ STATISTIQUES : cartes KPI
ClickableFrame *GPetManager::buildKpiCard(const QString &title, const QString &icon, const QString &color,
                                         QLabel *&valLbl, QLabel *&subLbl)
{
    auto *card = new ClickableFrame;
    card->setObjectName("kpi");
    auto *l = new QVBoxLayout(card);
    l->setContentsMargins(16, 12, 16, 12);
    l->setSpacing(2);
    auto *top = new QHBoxLayout;
    auto *t = new QLabel(title);
    t->setStyleSheet("font-size:10px; font-weight:800; letter-spacing:1px; color:#6A7B80;");
    auto *ic = new QLabel(icon);
    ic->setStyleSheet("font-size:16px;");
    top->addWidget(t);
    top->addStretch();
    top->addWidget(ic);
    valLbl = new QLabel("0");
    valLbl->setStyleSheet(QString("font-size:28px; font-weight:900; color:%1;").arg(color));
    subLbl = new QLabel;
    subLbl->setStyleSheet("font-size:11px; color:#5B706B;");
    subLbl->setWordWrap(true);
    l->addLayout(top);
    l->addWidget(valLbl);
    l->addWidget(subLbl);
    return card;
}

// ============================================================ STATISTIQUES : panneau principal
QWidget *GPetManager::buildStatsPanel()
{
    auto *panel = new QWidget;
    auto *lay = new QVBoxLayout(panel);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(14);

    // ---- titre + export PDF
    auto *head = new QHBoxLayout;
    auto *title = new QLabel("\U0001F4CA  Tableau de bord statistique");
    title->setObjectName("sectionTitle");
    auto *btnPdf = new QPushButton("\u2B07  Exporter le rapport PDF");
    btnPdf->setObjectName("secondary");
    btnPdf->setCursor(Qt::PointingHandCursor);
    head->addWidget(title);
    head->addStretch();
    head->addWidget(btnPdf);
    lay->addLayout(head);

    // ---- 4 cartes KPI (certaines sont cliquables : elles ouvrent la liste filtrée)
    auto *k1 = buildKpiCard("TOTAL ANIMAUX", "\U0001F43E", "#2F7F73", m_kpiTotal, m_kpiTotalSub);
    auto *k2 = buildKpiCard("\u00c2GE MOYEN", "\U0001F382", "#2563EB", m_kpiAge, m_kpiAgeSub);
    auto *k3 = buildKpiCard("SOUS SURVEILLANCE", "\u26A0", "#C0392B", m_kpiAlert, m_kpiAlertSub);
    auto *k4 = buildKpiCard("FEMELLES / M\u00c2LES", "\u26A5", "#9333EA", m_kpiSex, m_kpiSexSub);
    k4->setObjectName("kpiStatic");          // carte non cliquable
    k4->setCursor(Qt::ArrowCursor);
    auto *kpis = new QHBoxLayout;
    kpis->setSpacing(12);
    for (ClickableFrame *k : {k1, k2, k3, k4}) kpis->addWidget(k, 1);
    lay->addLayout(kpis);

    connect(k1, &ClickableFrame::clicked, this, [this] {
        resetFilters();
        showPage(0);
    });
    connect(k2, &ClickableFrame::clicked, this, [this] {            // -> va sur le doyen
        if (m_animals.isEmpty()) return;
        int old = 0;
        for (int i = 1; i < m_animals.size(); ++i)
            if (m_animals[i].naissance < m_animals[old].naissance) old = i;
        resetFilters();
        showPage(0);
        m_table->selectRow(old);
        showDetail(old);
        m_table->scrollToItem(m_table->item(old, 0));
    });
    connect(k3, &ClickableFrame::clicked, this, [this] { filtrerParStatut(2); });

    // ---- graphique (cercle / courbe) + jauge de santé
    auto *chartCard = new QFrame;
    chartCard->setObjectName("panelCard");
    auto *cl = new QVBoxLayout(chartCard);
    cl->setContentsMargins(18, 14, 18, 12);
    cl->setSpacing(8);
    auto *ch = new QHBoxLayout;
    m_chartTitle = new QLabel("R\u00e9partition par esp\u00e8ce");
    m_chartTitle->setObjectName("cardTitle");
    auto *segCircle = new QPushButton("Cercle");
    auto *segCurve = new QPushButton("Courbe");
    for (QPushButton *b : {segCircle, segCurve}) {
        b->setObjectName("seg");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
    }
    segCircle->setChecked(true);
    auto *grp = new QButtonGroup(chartCard);
    grp->setExclusive(true);
    grp->addButton(segCircle, 0);
    grp->addButton(segCurve, 1);
    ch->addWidget(m_chartTitle);
    ch->addStretch();
    ch->addWidget(segCircle);
    ch->addWidget(segCurve);
    cl->addLayout(ch);
    m_chartStack = new QStackedWidget;
    m_donut = new DonutChart;
    m_line = new LineChart;
    m_chartStack->addWidget(m_donut);
    m_chartStack->addWidget(m_line);
    cl->addWidget(m_chartStack, 1);
    auto choisirGraphique = [this](int id) {
        m_chartStack->setCurrentIndex(id);
        m_chartTitle->setText(id == 0 ? "R\u00e9partition par esp\u00e8ce" : "Naissances par ann\u00e9e");
    };
    connect(segCircle, &QPushButton::clicked, this, [=] { choisirGraphique(0); });
    connect(segCurve,  &QPushButton::clicked, this, [=] { choisirGraphique(1); });
    connect(m_donut, &DonutChart::sliceClicked, this, &GPetManager::filtrerParEspece);

    auto *gaugeCard = new QFrame;
    gaugeCard->setObjectName("panelCard");
    auto *gl = new QVBoxLayout(gaugeCard);
    gl->setContentsMargins(18, 14, 18, 14);
    gl->setSpacing(6);
    auto *gt = new QLabel("Score de sant\u00e9 du cheptel");
    gt->setObjectName("cardTitle");
    m_gauge = new GaugeWidget;
    m_gaugeCaption = new QLabel;
    m_gaugeCaption->setAlignment(Qt::AlignCenter);
    m_gaugeCaption->setStyleSheet("font-size:12px; color:#5B706B;");
    gl->addWidget(gt);
    gl->addWidget(m_gauge, 1);
    gl->addWidget(m_gaugeCaption);

    auto *mid = new QHBoxLayout;
    mid->setSpacing(12);
    mid->addWidget(chartCard, 3);
    mid->addWidget(gaugeCard, 2);
    lay->addLayout(mid);

    // ---- analyses intelligentes
    auto *insCard = new QFrame;
    insCard->setObjectName("panelCard");
    auto *il = new QVBoxLayout(insCard);
    il->setContentsMargins(18, 14, 18, 14);
    il->setSpacing(4);
    auto *it = new QLabel("\U0001F4A1  Analyses intelligentes");
    it->setObjectName("cardTitle");
    m_insights = new QLabel;
    m_insights->setTextFormat(Qt::RichText);
    m_insights->setWordWrap(true);
    m_insights->setStyleSheet("font-size:12px; color:#33454B;");
    il->addWidget(it);
    il->addWidget(m_insights);
    lay->addWidget(insCard);

    connect(btnPdf, &QPushButton::clicked, this, &GPetManager::exporterRapportPdf);
    return panel;
}

QWidget *GPetManager::buildStatsPage()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("QScrollArea { background: transparent; }");
    scroll->viewport()->setAutoFillBackground(false);
    auto *container = new QWidget;
    container->setAutoFillBackground(false);
    auto *lay = new QVBoxLayout(container);
    lay->setContentsMargins(0, 0, 4, 10);
    lay->setSpacing(14);
    lay->addWidget(buildStatsPanel());
    lay->addWidget(buildAIAskWidget());
    lay->addStretch();
    scroll->setWidget(container);
    return scroll;
}

// ============================================================ STATISTIQUES : analyses automatiques
QVector<Insight> GPetManager::buildInsights() const
{
    QVector<Insight> out;
    const int total = m_animals.size();
    if (total == 0) return out;
    auto add = [&out](const QString &level, const QString &html) { out.append(Insight{level, html}); };
    auto plural = [](const QString &sp, int n) { return sp.toLower() + (n > 1 ? "s" : ""); };

    QMap<QString, int> cnt;
    QMap<QString, double> sumW;
    QStringList surveillance;
    int seniors = 0, femelles = 0, iOld = 0, iYoung = 0, iHeavy = 0;
    double totalW = 0;
    for (int i = 0; i < total; ++i) {
        const Animal &a = m_animals[i];
        cnt[a.espece] += 1;
        sumW[a.espece] += a.poids;
        totalW += a.poids;
        if (!estEnBonneSante(a)) surveillance << "<b>" + a.nom.toHtmlEscaped() + "</b>";
        if (ageMoisAnimal(a.naissance) >= 84) ++seniors;
        if (a.sexe == "Femelle") ++femelles;
        if (a.naissance < m_animals[iOld].naissance) iOld = i;
        if (a.naissance > m_animals[iYoung].naissance) iYoung = i;
        if (a.poids > m_animals[iHeavy].poids) iHeavy = i;
    }

    // 1) espèce dominante
    QString best;
    int bestN = 0;
    for (auto it = cnt.constBegin(); it != cnt.constEnd(); ++it)
        if (it.value() > bestN) { bestN = it.value(); best = it.key(); }
    add("info", QString("Esp\u00e8ce dominante : <b>%1</b>, soit %2 animal(aux) sur %3 (%4&nbsp;%).")
                    .arg(plural(best, 2)).arg(bestN).arg(total).arg(qRound(100.0 * bestN / total)));

    // 2) doyen / plus jeune
    const Animal &old = m_animals[iOld];
    QString t = QString("Doyen : <b>%1</b> (%2, %3)")
                    .arg(old.nom.toHtmlEscaped(), old.espece, ageText(old.naissance));
    if (total > 1) {
        const Animal &young = m_animals[iYoung];
        t += QString(" &middot; Plus jeune : <b>%1</b> (%2, %3)")
                 .arg(young.nom.toHtmlEscaped(), young.espece, ageText(young.naissance));
    }
    add("info", t + ".");

    // 3) poids le plus élevé
    const Animal &heavy = m_animals[iHeavy];
    add("info", QString("Poids le plus \u00e9lev\u00e9 : <b>%1</b> (%2 kg) &middot; moyenne g\u00e9n\u00e9rale : %3 kg.")
                    .arg(heavy.nom.toHtmlEscaped()).arg(heavy.poids, 0, 'f', 1).arg(totalW / total, 0, 'f', 1));

    // 4) écarts de poids par rapport à la moyenne de l'espèce (+25 %)
    int flagged = 0;
    for (const Animal &a : m_animals) {
        const int n = cnt.value(a.espece);
        if (n < 2 || flagged >= 3) continue;
        const double avg = sumW.value(a.espece) / n;
        if (avg > 0 && a.poids > avg * 1.25) {
            ++flagged;
            add("warn", QString("\u00c9cart de poids notable : <b>%1</b> p\u00e8se %2 kg, soit +%3&nbsp;%"
                                " par rapport \u00e0 la moyenne des %4 (%5 kg).")
                            .arg(a.nom.toHtmlEscaped()).arg(a.poids, 0, 'f', 1)
                            .arg(qRound((a.poids / avg - 1.0) * 100.0))
                            .arg(plural(a.espece, 2)).arg(avg, 0, 'f', 1));
        }
    }

    // 5) santé
    if (!surveillance.isEmpty())
        add("warn", QString("%1 animal(aux) sous surveillance : %2.")
                        .arg(surveillance.size()).arg(surveillance.join(", ")));
    else
        add("ok", "Aucun animal sous surveillance : le cheptel est en bonne sant\u00e9.");

    // 6) seniors
    if (seniors > 0)
        add("warn", QString("%1 animal(aux) ont 7 ans ou plus : un bilan g\u00e9riatrique est recommand\u00e9.").arg(seniors));

    // 7) sexe
    add("info", QString("R\u00e9partition par sexe : <b>%1</b> femelle(s) et <b>%2</b> m\u00e2le(s).")
                    .arg(femelles).arg(total - femelles));
    return out;
}

// ============================================================ STATISTIQUES : mise à jour de tout le tableau de bord
void GPetManager::updateDashboard()
{
    majAlertes();
    const int total = m_animals.size();
    const QDate today = QDate::currentDate();

    QMap<QString, int> bySpecies;
    QMap<int, int> byYear;
    int alertes = 0, femelles = 0, sumMonths = 0, iOld = 0;
    double sumW = 0;
    for (int i = 0; i < total; ++i) {
        const Animal &a = m_animals[i];
        bySpecies[a.espece] += 1;
        byYear[a.naissance.year()] += 1;
        if (!estEnBonneSante(a)) ++alertes;
        if (a.sexe == "Femelle") ++femelles;
        sumMonths += ageMoisAnimal(a.naissance);
        sumW += a.poids;
        if (a.naissance < m_animals[iOld].naissance) iOld = i;
    }

    // ---- cartes KPI
    m_kpiTotal->setText(QString::number(total));
    m_kpiAlert->setText(QString::number(alertes));
    m_kpiAlert->setStyleSheet(QString("font-size:28px; font-weight:900; color:%1;")
                                  .arg(alertes > 0 ? "#C0392B" : "#2E9E6B"));
    if (total == 0) {
        m_kpiTotalSub->setText("Aucun animal enregistr\u00e9");
        m_kpiAge->setText("\u2014");
        m_kpiAgeSub->setText("");
        m_kpiAlertSub->setText("");
        m_kpiSex->setText("\u2014");
        m_kpiSexSub->setText("");
    } else {
        m_kpiTotalSub->setText(QString("Poids moyen : %1 kg \u00b7 cliquer pour tout voir").arg(sumW / total, 0, 'f', 1));
        m_kpiAge->setText(QString::number(sumMonths / 12.0 / total, 'f', 1) + " ans");
        m_kpiAgeSub->setText(QString("Doyen : %1 (%2) \u00b7 cliquer pour l'ouvrir")
                                 .arg(m_animals[iOld].nom, ageText(m_animals[iOld].naissance)));
        m_kpiAlertSub->setText(alertes > 0
                                   ? QString::number(qRound(100.0 * alertes / total)) + " % du cheptel \u00b7 cliquer pour filtrer"
                                   : "Tout va bien");
        m_kpiSex->setText(QString("%1 \u2640 \u00b7 %2 \u2642").arg(femelles).arg(total - femelles));
        m_kpiSexSub->setText(QString::number(qRound(100.0 * femelles / total)) + " % de femelles");
    }

    // ---- cercle : répartition par espèce
    QVector<ChartSlice> slices;
    slices.append(ChartSlice{"Chien", "Chiens", double(bySpecies.value("Chien")), QColor("#D97706")});
    slices.append(ChartSlice{"Chat", "Chats", double(bySpecies.value("Chat")), QColor("#2563EB")});
    slices.append(ChartSlice{"Lapin", "Lapins", double(bySpecies.value("Lapin")), QColor("#9333EA")});
    m_donut->setData(slices, total > 1 ? "animaux" : "animal");

    // ---- courbe : naissances par année (les années sans naissance comptent 0)
    QVector<ChartPoint> pts;
    if (!byYear.isEmpty()) {
        const int y0 = byYear.firstKey();
        const int y1 = qMax(byYear.lastKey(), today.year());
        for (int y = y0; y <= y1; ++y)
            pts.append(ChartPoint{QString::number(y), double(byYear.value(y, 0))});
    }
    m_line->setData(pts);

    // ---- jauge : score de santé = % d'animaux en bonne santé
    if (total == 0) {
        m_gauge->setValue(0, false);
        m_gaugeCaption->setText("Aucune donn\u00e9e");
    } else {
        m_gauge->setValue(qRound(100.0 * (total - alertes) / total), true);
        m_gaugeCaption->setText(QString("%1 sur %2 en bonne sant\u00e9").arg(total - alertes).arg(total));
    }

    // ---- analyses intelligentes
    const QVector<Insight> ins = buildInsights();
    if (ins.isEmpty()) {
        m_insights->setText("<i>Ajoutez des animaux pour obtenir des analyses automatiques.</i>");
    } else {
        QString html;
        for (const Insight &in : ins) {
            const QString col = in.level == "warn" ? "#D97706" : in.level == "ok" ? "#2E9E6B" : "#2563EB";
            html += "<p style='margin:5px 0;'><span style='color:" + col + ";'>&#9679;</span>&nbsp; " + in.html + "</p>";
        }
        m_insights->setText(html);
    }
}

// ============================================================ STATISTIQUES : actions de navigation
void GPetManager::filtrerParEspece(const QString &espece)
{
    {
        QSignalBlocker b1(m_search);
        QSignalBlocker b2(m_filterStatut);
        m_search->clear();
        m_filterStatut->setCurrentIndex(0);
    }
    const int idx = m_filterEspece->findText(espece);
    m_filterEspece->setCurrentIndex(idx >= 0 ? idx : 0);   // déclenche applyFilter()
    applyFilter();
    showPage(0);
    statusBar()->showMessage("Liste filtr\u00e9e : " + espece, 4000);
}

void GPetManager::filtrerParStatut(int index)
{
    {
        QSignalBlocker b1(m_search);
        QSignalBlocker b2(m_filterEspece);
        m_search->clear();
        m_filterEspece->setCurrentIndex(0);
    }
    m_filterStatut->setCurrentIndex(index);                // déclenche applyFilter()
    applyFilter();
    showPage(0);
    statusBar()->showMessage(index == 2 ? "Liste filtr\u00e9e : animaux sous surveillance"
                                        : "Filtres r\u00e9initialis\u00e9s", 4000);
}

// ============================================================ STATISTIQUES : export du rapport PDF
void GPetManager::exporterRapportPdf()
{
    if (m_animals.isEmpty()) {
        QMessageBox::information(this, "Rapport", "Ajoutez au moins un animal pour g\u00e9n\u00e9rer un rapport.");
        return;
    }
    const QString def = QDir::homePath() + "/rapport_animaux_"
                        + QDate::currentDate().toString("yyyyMMdd") + ".pdf";
    const QString path = QFileDialog::getSaveFileName(this, "Exporter le rapport statistique", def,
                                                      "Fichier PDF (*.pdf)");
    if (path.isEmpty()) return;

    const int total = m_animals.size();
    int alertes = 0, femelles = 0;
    double sumW = 0;
    for (const Animal &a : m_animals) {
        if (!estEnBonneSante(a)) ++alertes;
        if (a.sexe == "Femelle") ++femelles;
        sumW += a.poids;
    }
    const int score = qRound(100.0 * (total - alertes) / total);

    QTextDocument doc;

    auto kpi = [](const QString &label, const QString &value, const QString &color) {
        return "<td bgcolor='#EAF6F3' align='center'><span style='font-size:8pt; color:#6A7B80;'>" + label
               + "</span><br><b style='font-size:18pt; color:" + color + ";'>" + value + "</b></td>";
    };

    QString h;
    h += "<html><body style=\"font-family:'Segoe UI',Arial,sans-serif; color:#243238; font-size:10pt;\">";
    h += "<h1 style='color:#1F5F54; font-size:20pt; margin-bottom:0;'>Pet Manager &mdash; Rapport statistique</h1>";
    h += "<p style='color:#6A7B80; margin-top:2px;'>G\u00e9n\u00e9r\u00e9 le "
         + QDateTime::currentDateTime().toString("dd/MM/yyyy 'à' HH:mm") + "</p>";

    h += "<table width='100%' cellspacing='6' cellpadding='8'><tr>";
    h += kpi("TOTAL ANIMAUX", QString::number(total), "#2F7F73");
    h += kpi("POIDS MOYEN", QString::number(sumW / total, 'f', 1) + " kg", "#2563EB");
    h += kpi("SOUS SURVEILLANCE", QString::number(alertes), alertes > 0 ? "#C0392B" : "#2E9E6B");
    h += kpi("SCORE DE SANT\u00c9", QString::number(score) + " %", score >= 80 ? "#2E9E6B" : score >= 50 ? "#D97706" : "#C0392B");
    h += "</tr></table>";

    h += "<h2 style='color:#1F5F54;'>R\u00e9partition par esp\u00e8ce</h2>";
    h += "<p><img src='donut.png' width='520'></p>";
    h += "<h2 style='color:#1F5F54;'>Naissances par ann\u00e9e</h2>";
    h += "<p><img src='line.png' width='520'></p>";

    h += "<h2 style='color:#1F5F54;'>Analyses intelligentes</h2><ul>";
    for (const Insight &in : buildInsights()) h += "<li>" + in.html + "</li>";
    h += "</ul>";

    h += "<h2 style='color:#1F5F54;'>Liste des animaux</h2>";
    h += "<table width='100%' cellspacing='0' cellpadding='5'>";
    h += "<tr bgcolor='#2F7F73'>";
    for (const QString &c : {"ID", "Nom", "Esp\u00e8ce", "Race", "Sexe", "\u00c2ge", "Poids", "Statut"})
        h += "<td><b><font color='white'>" + c + "</font></b></td>";
    h += "</tr>";
    int row = 0;
    for (const Animal &a : m_animals) {
        h += QString("<tr bgcolor='%1'>").arg(row++ % 2 ? "#F4FAF9" : "#FFFFFF");
        h += "<td>" + a.id + "</td><td><b>" + a.nom.toHtmlEscaped() + "</b></td><td>" + a.espece + "</td><td>"
             + a.race.toHtmlEscaped() + "</td><td>" + a.sexe + "</td><td>" + ageText(a.naissance) + "</td><td>"
             + QString::number(a.poids, 'f', 1) + " kg</td><td>"
             + (estEnBonneSante(a) ? "<font color='#2E7D52'>" : "<font color='#C0392B'>") + a.statut + "</font></td></tr>";
    }
    h += "</table></body></html>";
    doc.setHtml(h);
    doc.addResource(QTextDocument::ImageResource, QUrl("donut.png"),
                    m_donut->snapshot(QSize(560, 250)).toImage());
    doc.addResource(QTextDocument::ImageResource, QUrl("line.png"),
                    m_line->snapshot(QSize(560, 250)).toImage());

    {
        QPdfWriter pdf(path);
        pdf.setPageSize(QPageSize(QPageSize::A4));
        pdf.setPageMargins(QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter);
        pdf.setTitle("Rapport statistique - Pet Manager");
        pdf.setCreator("Pet Manager");
        doc.print(&pdf);
    }                                                      // le fichier est écrit ici
    statusBar()->showMessage("Rapport export\u00e9 : " + path, 6000);
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}


// ============================================================ navigation entre les pages
void GPetManager::showPage(int index)
{
    m_pages->setCurrentIndex(index);
    (index == 0 ? m_tabList : m_tabStats)->setChecked(true);
}

// ============================================================ centre : en-tête + 2 pages
QWidget *GPetManager::buildCenter()
{
    auto *wrapper = new QWidget;
    auto *root = new QVBoxLayout(wrapper);
    root->setContentsMargins(20, 16, 20, 10);
    root->setSpacing(12);

    // ---- en-tête (onglets + actions ; pas de titre dupliqué : l'app affiche déjà « Animaux » en haut)
    auto *head = new QHBoxLayout;

    m_tabList = new QPushButton("Liste des animaux");
    m_tabStats = new QPushButton("Statistiques");
    for (QPushButton *b : {m_tabList, m_tabStats}) {
        b->setObjectName("tab");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
    }
    m_tabList->setChecked(true);
    auto *tabGrp = new QButtonGroup(wrapper);
    tabGrp->setExclusive(true);
    tabGrp->addButton(m_tabList, 0);
    tabGrp->addButton(m_tabStats, 1);

    auto *btnAdd = new QPushButton("\uff0b Ajouter un animal");
    btnAdd->setObjectName("primary");
    btnAdd->setFixedHeight(42);
    btnAdd->setCursor(Qt::PointingHandCursor);

    head->addWidget(m_tabList);
    head->addWidget(m_tabStats);
    head->addStretch();
    m_btnAlertes = new QPushButton("\U0001F514  Alertes");
    m_btnAlertes->setObjectName("secondary");
    m_btnAlertes->setFixedHeight(42);
    m_btnAlertes->setCursor(Qt::PointingHandCursor);
    connect(m_btnAlertes, &QPushButton::clicked, this, &GPetManager::ouvrirAlertes);
    head->addWidget(m_btnAlertes);
    head->addWidget(btnAdd);
    root->addLayout(head);

    // ---- pages
    m_pages = new QStackedWidget;
    m_pages->addWidget(buildListPage());     // 0
    m_pages->addWidget(buildStatsPage());    // 1
    root->addWidget(m_pages, 1);

    connect(m_tabList,  &QPushButton::clicked, this, [this] { m_pages->setCurrentIndex(0); });
    connect(m_tabStats, &QPushButton::clicked, this, [this] { m_pages->setCurrentIndex(1); });
    connect(btnAdd, &QPushButton::clicked, this, [this] {
        showPage(0);
        clearForm();
        m_fNom->setFocus();
        QTimer::singleShot(0, this, [this] { m_listScroll->ensureWidgetVisible(m_form); });
    });
    return wrapper;
}

// ============================================================ page 1 : liste + formulaire
QWidget *GPetManager::buildListPage()
{
    m_listScroll = new QScrollArea;
    m_listScroll->setWidgetResizable(true);
    m_listScroll->setFrameShape(QFrame::NoFrame);
    m_listScroll->setStyleSheet("QScrollArea { background: transparent; }");
    m_listScroll->viewport()->setAutoFillBackground(false);
    auto *container = new QWidget;
    container->setAutoFillBackground(false);
    auto *lay = new QVBoxLayout(container);
    lay->setContentsMargins(0, 0, 4, 10);
    lay->setSpacing(14);

    // ---- barre de recherche / filtres / tri
    auto *bar = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText("\U0001F50d  Rechercher par NOM ou par ID (ex: ANI001)...");
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumHeight(38);
    m_filterEspece = new QComboBox;
    m_filterEspece->addItems({"Toutes les esp\u00e8ces", "Chien", "Chat", "Lapin"});
    m_filterEspece->setMinimumHeight(38);
    m_filterEspece->setFixedWidth(160);
    m_filterStatut = new QComboBox;
    m_filterStatut->addItems({"Tous les statuts", "En bonne sant\u00e9", "Surveillance"});
    m_filterStatut->setMinimumHeight(38);
    m_filterStatut->setFixedWidth(160);
    auto *btnSort = new QPushButton("\U0001F524  Trier par nom");
    btnSort->setObjectName("secondary");
    btnSort->setMinimumHeight(38);
    btnSort->setCursor(Qt::PointingHandCursor);
    m_btnReset = new QPushButton("\u2715  R\u00e9initialiser");
    m_btnReset->setObjectName("link");
    m_btnReset->setCursor(Qt::PointingHandCursor);
    m_btnReset->setVisible(false);
    bar->addWidget(m_search, 1);
    bar->addWidget(m_filterEspece);
    bar->addWidget(m_filterStatut);
    bar->addWidget(btnSort);
    bar->addWidget(m_btnReset);
    lay->addLayout(bar);

    // ---- tableau
    m_table = new QTableWidget(0, 10);
    m_table->setMinimumHeight(300);
    m_table->setHorizontalHeaderLabels({"ID", "Photo", "Nom", "Esp\u00e8ce", "Race", "Sexe", "\u00c2ge", "Poids", "Statut", "Actions"});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setShowGrid(false);
    m_table->setFrameShape(QFrame::NoFrame);
    auto *hh = m_table->horizontalHeader();
    hh->setSectionResizeMode(QHeaderView::Stretch);
    hh->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    hh->setSectionResizeMode(1, QHeaderView::Fixed);
    hh->setSectionResizeMode(9, QHeaderView::Fixed);
    m_table->setColumnWidth(1, 70);
    m_table->setColumnWidth(9, 90);
    lay->addWidget(m_table);

    m_count = new QLabel;
    m_count->setObjectName("muted");
    lay->addWidget(m_count);

    lay->addWidget(buildForm());
    m_listScroll->setWidget(container);

    connect(btnSort, &QPushButton::clicked, this, &GPetManager::trierParNom);
    connect(m_btnReset, &QPushButton::clicked, this, &GPetManager::resetFilters);
    connect(m_search, &QLineEdit::textChanged, this, &GPetManager::applyFilter);
    connect(m_filterEspece, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &GPetManager::applyFilter);
    connect(m_filterStatut, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &GPetManager::applyFilter);
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row) { if (row >= 0) showDetail(row); });
    return m_listScroll;
}

// ============================================================ formulaire
QWidget *GPetManager::buildForm()
{
    m_form = new QFrame;
    m_form->setObjectName("card");
    auto *g = new QGridLayout(m_form);
    g->setContentsMargins(16, 10, 16, 12);
    g->setHorizontalSpacing(12);
    g->setVerticalSpacing(4);
    m_formTitle = new QLabel("\U0001F43E  Ajouter un animal");
    m_formTitle->setObjectName("formTitle");
    g->addWidget(m_formTitle, 0, 0, 1, 4);
    auto *photoBtn = new QPushButton;
    photoBtn->setObjectName("photoBox");
    photoBtn->setFixedSize(130, 120);
    auto *pl = new QVBoxLayout(photoBtn);
    m_formPhoto = new QLabel("\U0001F4F7\nAjouter une photo\nJPG, PNG (max 5 Mo)");
    m_formPhoto->setAlignment(Qt::AlignCenter);
    m_formPhoto->setStyleSheet("font-size:10px; color:#4A5A5A; background:transparent;");
    pl->addWidget(m_formPhoto);
    g->addWidget(photoBtn, 1, 0, 5, 1, Qt::AlignTop);
    connect(photoBtn, &QPushButton::clicked, this, &GPetManager::choosePhoto);
    auto lbl = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setObjectName("fieldLabel");
        return l;
    };
    m_fNom = new QLineEdit;   m_fNom->setPlaceholderText("Ex: Luna");
    m_fEspece = new QComboBox; m_fEspece->addItems({"Chien", "Chat", "Lapin"});
    m_fEspece->setCurrentIndex(-1);
    m_fEspece->setPlaceholderText("S\u00e9lectionner une esp\u00e8ce");
    m_fRace = new QLineEdit;  m_fRace->setPlaceholderText("Ex: Golden Retriever");
    m_fSexe = new QComboBox;  m_fSexe->addItems({"Femelle", "M\u00e2le"});
    m_fSexe->setCurrentIndex(-1);
    m_fSexe->setPlaceholderText("S\u00e9lectionner un sexe");
    m_fDate = new QDateEdit(QDate::currentDate());
    m_fDate->setCalendarPopup(true);
    m_fDate->setDisplayFormat("dd/MM/yyyy");
    m_fDate->setMaximumDate(QDate::currentDate());
    m_fPoids = new QDoubleSpinBox;
    m_fPoids->setRange(0, 200); m_fPoids->setDecimals(1); m_fPoids->setSuffix(" kg");
    m_fDesc = new QTextEdit;
    m_fDesc->setPlaceholderText("Informations sur l'animal...");
    m_fDesc->setFixedHeight(52);
    m_fStatut = new QComboBox; m_fStatut->addItems({"En bonne sant\u00e9", "Surveillance"});
    g->addWidget(lbl("Nom *"), 1, 1);          g->addWidget(m_fNom, 2, 1);
    g->addWidget(lbl("Esp\u00e8ce *"), 1, 2);  g->addWidget(m_fEspece, 2, 2);
    g->addWidget(lbl("Race *"), 1, 3);         g->addWidget(m_fRace, 2, 3);
    g->addWidget(lbl("Sexe *"), 3, 1);         g->addWidget(m_fSexe, 4, 1);
    g->addWidget(lbl("Date de naissance *"), 3, 2); g->addWidget(m_fDate, 4, 2);
    g->addWidget(lbl("Poids (kg) *"), 3, 3);   g->addWidget(m_fPoids, 4, 3);
    g->addWidget(lbl("Description"), 5, 1, 1, 3);
    g->addWidget(m_fDesc, 6, 1, 1, 3);
    g->addWidget(lbl("Statut de sant\u00e9"), 7, 1);       g->addWidget(m_fStatut, 8, 1);
    auto *btnCancel = new QPushButton("Annuler");
    btnCancel->setObjectName("secondary");
    m_btnSave = new QPushButton("\U0001F4BE  Enregistrer");
    m_btnSave->setObjectName("primary");
    auto *hb = new QHBoxLayout;
    hb->addStretch();
    hb->addWidget(btnCancel);
    hb->addWidget(m_btnSave);
    g->addLayout(hb, 9, 1, 1, 3);
    g->setColumnStretch(1, 1); g->setColumnStretch(2, 1); g->setColumnStretch(3, 1);
    connect(btnCancel, &QPushButton::clicked, this, &GPetManager::clearForm);
    connect(m_btnSave, &QPushButton::clicked, this, &GPetManager::saveAnimal);
    return m_form;
}

// ============================================================ panneau détail
QWidget *GPetManager::buildDetail()
{
    auto *panel = new QFrame;
    panel->setObjectName("detail");
    panel->setFixedWidth(315);
    auto *lay = new QVBoxLayout(panel);
    lay->setContentsMargins(18, 18, 18, 16);
    lay->setSpacing(8);
    auto *head = new QLabel("FICHE ANIMAL");
    head->setObjectName("detailHead");
    lay->addWidget(head);
    auto *top = new QHBoxLayout;
    m_dPhoto = new QLabel;
    m_dPhoto->setFixedSize(100, 100);
    auto *col = new QVBoxLayout;
    m_dNom = new QLabel; m_dNom->setObjectName("detailName");
    m_dStatut = new QLabel;
    m_dId = new QLabel; m_dId->setObjectName("idChip");
    col->addStretch();
    col->addWidget(m_dNom);
    col->addWidget(m_dStatut, 0, Qt::AlignLeft);
    col->addWidget(m_dId, 0, Qt::AlignLeft);
    col->addStretch();
    top->addWidget(m_dPhoto);
    top->addLayout(col, 1);
    lay->addLayout(top);
    lay->addSpacing(4);
    auto row = [&](const QString &icon, const QString &label, QLabel *&value) {
        auto *h = new QHBoxLayout;
        auto *l = new QLabel(icon + "  " + label + " :");
        l->setObjectName("detailKey");
        value = new QLabel;
        value->setObjectName("detailVal");
        value->setWordWrap(true);
        h->addWidget(l);
        h->addWidget(value, 1);
        lay->addLayout(h);
    };
    row("\U0001F43E", "Esp\u00e8ce", m_dEspece);
    row("\U0001F9B4", "Race", m_dRace);
    row("\u26A5", "Sexe", m_dSexe);
    row("\U0001F4C5", "Date de naissance", m_dNaiss);
    row("\u2696", "Poids", m_dPoids);
    row("\u23F3", "\u00c2ge", m_dAge);
    auto *dt = new QLabel("Description");
    dt->setObjectName("detailSection");
    lay->addWidget(dt);
    m_dDesc = new QLabel;
    m_dDesc->setObjectName("descBox");
    m_dDesc->setWordWrap(true);
    m_dDesc->setMinimumHeight(52);
    m_dDesc->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    lay->addWidget(m_dDesc);
    auto *cscore = new QLabel("Score de sant\u00e9");
    cscore->setObjectName("detailSection");
    lay->addWidget(cscore);
    m_dScore = new QLabel;
    m_dScore->setWordWrap(true);
    m_dScore->setTextFormat(Qt::RichText);
    m_dScore->setStyleSheet("font-size:12px;");
    lay->addWidget(m_dScore);
    auto *ct = new QLabel("Temp\u00e9rature");
    ct->setObjectName("detailSection");
    lay->addWidget(ct);
    m_dTemp = new QLabel;
    m_dTemp->setWordWrap(true);
    m_dTemp->setTextFormat(Qt::RichText);
    m_dTemp->setStyleSheet("font-size:12px;");
    lay->addWidget(m_dTemp);
    lay->addStretch();
    auto *bTemp = new QPushButton("\U0001F321  Temp\u00e9rature");
    bTemp->setObjectName("secondary");
    bTemp->setCursor(Qt::PointingHandCursor);
    lay->addWidget(bTemp);
    connect(bTemp, &QPushButton::clicked, this, &GPetManager::ouvrirTemperature);
    auto *bCarnet = new QPushButton("\U0001F4D2  Carnet de sant\u00e9");
    bCarnet->setObjectName("secondary");
    bCarnet->setCursor(Qt::PointingHandCursor);
    lay->addWidget(bCarnet);
    connect(bCarnet, &QPushButton::clicked, this, &GPetManager::ouvrirCarnet);
    auto *bRation = new QPushButton("\U0001F37D  Ration");
    bRation->setObjectName("secondary");
    bRation->setCursor(Qt::PointingHandCursor);
    lay->addWidget(bRation);
    connect(bRation, &QPushButton::clicked, this, &GPetManager::ouvrirRation);
    auto *btns = new QHBoxLayout;
    auto *bEdit = new QPushButton("\u270e  Modifier");      bEdit->setObjectName("primary");
    auto *bDel  = new QPushButton("\U0001F5D1  Supprimer"); bDel->setObjectName("danger");
    bEdit->setCursor(Qt::PointingHandCursor);
    bDel->setCursor(Qt::PointingHandCursor);
    btns->addWidget(bEdit, 1);
    btns->addWidget(bDel, 1);
    lay->addLayout(btns);
    connect(bEdit, &QPushButton::clicked, this, [this] { int i = requireSelection(); if (i >= 0) editAnimal(m_animals[i].id); });
    connect(bDel, &QPushButton::clicked, this, [this] { int i = requireSelection(); if (i >= 0) deleteAnimal(m_animals[i].id); });
    return panel;
}

int GPetManager::indexOf(const QString &id) const
{
    for (int i = 0; i < m_animals.size(); ++i)
        if (m_animals[i].id == id) return i;
    return -1;
}

int GPetManager::currentIndex() const
{
    int r = m_table->currentRow();
    return (r >= 0 && r < m_animals.size()) ? r : -1;
}

int GPetManager::requireSelection()
{
    int i = currentIndex();
    if (i < 0)
        QMessageBox::information(this, "Aucune s\u00e9lection", "Veuillez d'abord s\u00e9lectionner un animal dans le tableau.");
    return i;
}

void GPetManager::majAlertes()
{
    if (!m_btnAlertes) return;
    int n = 0, aSurveiller = 0;
    for (const AlerteAnimal &a : Animal::alertes(m_animals)) {
        ++n;
        if (a.niveau == "warn") ++aSurveiller;
    }
    m_btnAlertes->setText(n > 0 ? QString("\U0001F514  Alertes (%1)").arg(n) : QString("\U0001F514  Alertes"));
    // rouge = au moins une alerte "à surveiller" (poids, bientôt senior)
    m_btnAlertes->setStyleSheet(aSurveiller > 0
        ? "QPushButton { background:#FBDADA; color:#C0392B; border:1px solid #F0B9B9; border-radius:8px; padding:0 14px; font-weight:700; }"
        : QString());
}

void GPetManager::ouvrirAlertes()
{
    AlertesDialog dlg(Animal::alertes(m_animals), this);
    dlg.exec();
}

// ============================================================ température : fenêtre de surveillance
void GPetManager::ouvrirTemperature()
{
    int i = requireSelection();
    if (i < 0) return;
    const QString id = m_animals[i].id;
    Animal maj;
    {
        TemperatureDialog dlg(m_animals[i], this);
        // Arduino : la fenêtre reçoit les mesures (TEMP;) via lireArduino() et pilote les LED de la carte
        dlg.setArduinoDisponible(A.getserial()->isOpen(), A.getarduino_port_name());
        connect(&dlg, &TemperatureDialog::envoyerArduino, this, &GPetManager::envoyerArduino);
        m_dlgTemp = &dlg;
        dlg.exec();
        m_dlgTemp = nullptr;
        maj = dlg.animal();
    }
    if (const int k0 = indexOf(id); k0 >= 0) m_animals[k0] = maj;
    // les mesures ont pu changer : on rafraîchit la fiche et le badge des alertes
    majAlertes();
    const int k = indexOf(id);
    if (k >= 0) showDetail(k);
}

// ============================================================ ration intelligente (Smart Feeding)
void GPetManager::ouvrirRation()
{
    int i = requireSelection();
    if (i < 0) return;
    RationDialog dlg(m_animals[i], this);   // calcul dans la classe Ration (animal.cpp), aucune requête ici
    dlg.exec();
}

// ============================================================ carnet de santé + score intelligent
void GPetManager::ouvrirCarnet()
{
    int i = requireSelection();
    if (i < 0) return;
    const QString id = m_animals[i].id;
    Animal maj;
    {
        CarnetDialog dlg(m_animals[i], this);
        dlg.exec();
        maj = dlg.animal();
    }
    if (const int k0 = indexOf(id); k0 >= 0) m_animals[k0] = maj;
    majAlertes();
    const int k = indexOf(id);
    if (k >= 0) showDetail(k);
}

// ============================================================ READ : afficher le tableau
void GPetManager::refreshTable()
{
    QSignalBlocker blocker(m_table);
    m_table->setRowCount(0);
    m_table->setRowCount(m_animals.size());
    for (int i = 0; i < m_animals.size(); ++i) {
        const Animal &a = m_animals[i];
        m_table->setRowHeight(i, 58);
        auto item = [](const QString &t) {
            auto *it = new QTableWidgetItem(t);
            it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            return it;
        };
        m_table->setItem(i, 0, item(a.id));
        auto *ph = new QLabel;
        ph->setPixmap(avatar(a, 44));
        ph->setAlignment(Qt::AlignCenter);
        m_table->setCellWidget(i, 1, ph);
        m_table->setItem(i, 2, item(a.nom));
        QString ico = a.espece == "Chien" ? "\U0001F436 " : a.espece == "Chat" ? "\U0001F431 " : "\U0001F430 ";
        m_table->setItem(i, 3, item(ico + a.espece));
        m_table->setItem(i, 4, item(a.race));
        bool f = a.sexe == "Femelle";
        m_table->setCellWidget(i, 5, wrapAnimal(badgeAnimal(a.sexe, f ? "#FBD5D5" : "#D6E8FA", f ? "#C0392B" : "#2C6CB0")));
        m_table->setItem(i, 6, item(ageText(a.naissance)));
        m_table->setItem(i, 7, item(QString::number(a.poids, 'g', 4) + " kg"));
        bool ok = estEnBonneSante(a);
        m_table->setCellWidget(i, 8, wrapAnimal(badgeAnimal(a.statut, ok ? "#D5F0DF" : "#FFF0BF", ok ? "#2E7D52" : "#B8860B")));

        // actions : modifier / supprimer (la consultation se fait en cliquant sur la ligne)
        auto *act = new QWidget;
        auto *al = new QHBoxLayout(act);
        al->setContentsMargins(0, 0, 0, 0);
        al->setSpacing(6);
        auto mkBtn = [&](const QString &t, const QString &obj, const QString &tip) {
            auto *b = new QToolButton;
            b->setText(t);
            b->setObjectName(obj);
            b->setToolTip(tip);
            b->setFixedSize(28, 28);
            b->setCursor(Qt::PointingHandCursor);
            al->addWidget(b);
            return b;
        };
        auto *be = mkBtn("\u270e", "actEdit", "Modifier");
        auto *bd = mkBtn("\U0001F5D1", "actDel", "Supprimer");
        const QString id = a.id;
        connect(be, &QToolButton::clicked, this, [this, id] {
            int k = indexOf(id); if (k >= 0) m_table->selectRow(k);
            editAnimal(id);
        });
        connect(bd, &QToolButton::clicked, this, [this, id] {
            int k = indexOf(id); if (k >= 0) m_table->selectRow(k);
            deleteAnimal(id);
        });
        m_table->setCellWidget(i, 9, act);
    }
    applyFilter();
}

// ============================================================ READ : rechercher / filtrer
void GPetManager::applyFilter()
{
    const QString q = m_search->text().trimmed().toLower();
    const QString esp = m_filterEspece->currentIndex() > 0 ? m_filterEspece->currentText() : QString();
    const int st = m_filterStatut->currentIndex();          // 0 = tous, 1 = bonne santé, 2 = surveillance
    int visible = 0;
    for (int i = 0; i < m_animals.size(); ++i) {
        const Animal &a = m_animals[i];
        const bool ok = estEnBonneSante(a);
        const bool match = (q.isEmpty() || a.nom.toLower().contains(q) || a.id.toLower().contains(q))
                           && (esp.isEmpty() || a.espece == esp)
                           && (st == 0 || (st == 1 && ok) || (st == 2 && !ok));
        m_table->setRowHidden(i, !match);
        if (match) ++visible;
    }
    m_count->setText(visible > 1 ? QString("%1 animaux trouv\u00e9s").arg(visible)
                                 : QString("%1 animal trouv\u00e9").arg(visible));
    m_btnReset->setVisible(!q.isEmpty() || !esp.isEmpty() || st != 0);   // visible seulement si un filtre est actif
}

void GPetManager::resetFilters()
{
    {
        QSignalBlocker b1(m_search);
        QSignalBlocker b2(m_filterEspece);
        QSignalBlocker b3(m_filterStatut);
        m_search->clear();
        m_filterEspece->setCurrentIndex(0);
        m_filterStatut->setCurrentIndex(0);
    }
    applyFilter();
}

// ============================================================ formulaire : remise à zéro (mode ajout)
void GPetManager::clearForm()
{
    m_editId.clear();
    m_photoPath.clear();
    m_formTitle->setText("\U0001F43E  Ajouter un animal");
    m_btnSave->setText("\U0001F4BE  Enregistrer");
    m_formPhoto->setPixmap(QPixmap());
    m_formPhoto->setText("\U0001F4F7\nAjouter une photo\nJPG, PNG (max 5 Mo)");
    m_fNom->clear(); m_fRace->clear();
    m_fEspece->setCurrentIndex(-1); m_fSexe->setCurrentIndex(-1);
    m_fStatut->setCurrentIndex(0);
    m_fDate->setDate(QDate::currentDate());
    m_fPoids->setValue(0);
    m_fDesc->clear();
}

// ============================================================ UPDATE (1/2) : charger l'animal dans le formulaire
void GPetManager::editAnimal(const QString &id)
{
    int i = indexOf(id);
    if (i < 0) return;
    const Animal &a = m_animals[i];
    m_editId = id;
    m_photoPath = a.photo;
    m_formTitle->setText("\u270e  Modifier l'animal " + a.id);
    m_btnSave->setText("\U0001F4BE  Mettre \u00e0 jour");
    m_fNom->setText(a.nom);
    m_fEspece->setCurrentText(a.espece);
    m_fRace->setText(a.race);
    m_fSexe->setCurrentText(a.sexe);
    m_fStatut->setCurrentText(a.statut);
    m_fDate->setDate(a.naissance);
    m_fPoids->setValue(a.poids);
    m_fDesc->setPlainText(a.description);
    QPixmap px;
    if (!a.photo.isEmpty() && px.load(a.photo))
        m_formPhoto->setPixmap(px.scaled(100, 90, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    else {
        m_formPhoto->setPixmap(QPixmap());
        m_formPhoto->setText("\U0001F4F7\nAjouter une photo\nJPG, PNG (max 5 Mo)");
    }
    showPage(0);                                             // le formulaire est sur la page "Liste"
    m_fNom->setFocus();
    QTimer::singleShot(0, this, [this] { m_listScroll->ensureWidgetVisible(m_form); });
}

// ============================================================ CREATE + UPDATE (2/2) : enregistrer
void GPetManager::saveAnimal()
{
    // 1) on remplit un objet Animal avec le formulaire
    int idx = m_editId.isEmpty() ? -1 : indexOf(m_editId);   // -1 = ajout, sinon = modification
    Animal a = idx >= 0 ? m_animals[idx] : Animal();
    a.nom = m_fNom->text().trimmed();
    a.espece = m_fEspece->currentIndex() < 0 ? QString() : m_fEspece->currentText();
    a.race = m_fRace->text().trimmed();
    a.sexe = m_fSexe->currentIndex() < 0 ? QString() : m_fSexe->currentText();
    a.statut = m_fStatut->currentText();
    a.naissance = m_fDate->date();
    a.poids = m_fPoids->value();
    a.description = m_fDesc->toPlainText().trimmed();
    a.photo = m_photoPath;

    // 2) contrôle de saisie (code C++ dans la classe Animal)
    QString err = a.controleSaisie();
    if (!err.isEmpty()) {
        QMessageBox::warning(this, "Saisie invalide", err);
        return;
    }

    // 3) CREATE ou UPDATE dans Oracle (la requ\u00eate est dans la classe Animal)
    bool ok = (idx >= 0) ? a.modifier() : a.ajouter();
    if (!ok) {
        QMessageBox::critical(this, "Erreur Oracle", Animal::derniereErreur());
        return;
    }

    // 4) on recharge depuis la base et on rafra\u00eechit l'affichage
    chargerAnimaux();
    {
        QSignalBlocker b1(m_search);
        QSignalBlocker b2(m_filterEspece);
        QSignalBlocker b3(m_filterStatut);
        m_search->clear();
        m_filterEspece->setCurrentIndex(0);
        m_filterStatut->setCurrentIndex(0);
    }
    refreshTable();
    updateDashboard();                                       // les graphiques se mettent \u00e0 jour automatiquement
    int sel = indexOf(a.id);
    m_table->selectRow(sel);
    showDetail(sel);
    clearForm();
    statusBar()->showMessage(idx >= 0 ? "Animal modifi\u00e9 : " + a.nom : "Animal ajout\u00e9 : " + a.nom, 4000);
}

void GPetManager::trierParNom()
{
    std::sort(m_animals.begin(), m_animals.end(), [](const Animal &a, const Animal &b) {
        return a.nom.localeAwareCompare(b.nom) < 0;
    });
    refreshTable();
    if (!m_animals.isEmpty()) {
        m_table->selectRow(0);
        showDetail(0);
    }
}

void GPetManager::showDetail(int i)
{
    if (i < 0 || i >= m_animals.size()) return;
    const Animal &a = m_animals[i];
    m_dPhoto->setPixmap(avatar(a, 100));
    m_dNom->setText(a.nom);
    bool ok = a.statut == "En bonne sant\u00e9";
    m_dStatut->setText("\u25cf  " + a.statut);
    m_dStatut->setStyleSheet(QString("background:%1; color:%2; border-radius:11px;"
                                     "padding:3px 10px; font-size:11px; font-weight:600;")
                             .arg(ok ? "#D5F0DF" : "#FFF0BF", ok ? "#2E7D52" : "#B8860B"));
    m_dStatut->show();
    m_dId->setText("ID : " + a.id);
    m_dId->show();
    m_dEspece->setText(a.espece);
    m_dRace->setText(a.race);
    m_dSexe->setText(a.sexe);
    m_dNaiss->setText(a.naissance.toString("dd/MM/yyyy"));
    m_dPoids->setText(QString::number(a.poids, 'g', 4) + " kg");
    m_dAge->setText(ageText(a.naissance));
    m_dDesc->setText(a.description);

    // score de santé intelligent (ScoreSante : température, carnet, poids, âge)
    {
        const ScoreSante sc = ScoreSante::calculer(a);
        m_dScore->setText(QString("<b style='font-size:20px; color:%1'>%2 / 100</b> &nbsp;<span style='color:%1'>%3</span>")
                              .arg(sc.couleur.name()).arg(sc.score).arg(sc.niveau));
    }

    // dernière température mesurée : attributs TEMPERATURE / DATETEMP de l'animal
    if (a.aTemperature) {
        const QString etat = MesureTemp::evaluer(a.espece, a.temperature);
        m_dTemp->setText(QString("<b style='font-size:15px; color:%1'>%2 \u00b0C \u2014 %3</b><br>"
                                 "<span style='color:#5B706B'>le %4</span>")
                             .arg(MesureTemp::couleurEtat(etat).name(),
                                  QString::number(a.temperature, 'f', 1).replace('.', ','),
                                  MesureTemp::libelleEtat(etat),
                                  a.dateTemp.isValid() ? a.dateTemp.toString("dd/MM \u00e0 HH:mm") : QString("?")));
    } else {
        m_dTemp->setText("<span style='color:#5B706B'>Aucune mesure. Cliquez sur \u00ab Temp\u00e9rature \u00bb pour lancer la mesure.</span>");
    }
}

void GPetManager::clearDetail()
{
    m_dPhoto->setPixmap(QPixmap());
    m_dNom->setText("Aucun animal s\u00e9lectionn\u00e9");
    m_dStatut->clear();
    m_dStatut->setStyleSheet(QString());
    m_dStatut->hide();
    m_dId->clear();
    m_dId->hide();
    for (QLabel *l : {m_dEspece, m_dRace, m_dSexe, m_dNaiss, m_dPoids, m_dAge, m_dDesc, m_dScore, m_dTemp})
        l->clear();
}

void GPetManager::choosePhoto()
{
    QString f = QFileDialog::getOpenFileName(this, "Choisir une photo", QString(), "Images (*.png *.jpg *.jpeg)");
    if (f.isEmpty()) return;
    if (QFileInfo(f).size() > 5 * 1024 * 1024) {
        QMessageBox::warning(this, "Photo trop volumineuse", "La photo ne doit pas d\u00e9passer 5 Mo.");
        return;
    }
    QPixmap px(f);
    if (px.isNull()) {
        QMessageBox::warning(this, "Image invalide", "Impossible de charger cette image.");
        return;
    }
    m_photoPath = f;
    m_formPhoto->setPixmap(px.scaled(100, 90, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
void GPetManager::deleteAnimal(const QString &id)
{
    int i = indexOf(id);
    if (i < 0) return;
    auto r = QMessageBox::question(this, "Supprimer", QString("Supprimer %1 (%2) ?").arg(m_animals[i].nom, id));
    if (r != QMessageBox::Yes) return;
    if (!Animal::supprimer(id)) {                            // DELETE dans Oracle (classe Animal)
        QMessageBox::critical(this, "Erreur Oracle", Animal::derniereErreur());
        return;
    }
    if (m_editId == id) clearForm();
    chargerAnimaux();
    refreshTable();
    updateDashboard();
    if (m_animals.isEmpty()) {
        clearDetail();
    } else {
        int k = qMin(i, m_animals.size() - 1);
        m_table->selectRow(k);
        showDetail(k);
    }
}

// ============================================================ style (QSS, limité à la page Animaux)
void GPetManager::applyStyleAnimaux()
{
    ui->pageAnimaux->setStyleSheet(R"(
QWidget#pageAnimaux, QWidget#pageAnimaux QWidget#animauxContent { background:#EEF7F5; }
/* sans ces 3 règles, le fond sombre du système (Windows en thème sombre) apparaît
   dans les zones défilantes : ce sont les « bandes sombres » autour du tableau */
QWidget#pageAnimaux QScrollArea { background: transparent; border: none; }
QWidget#pageAnimaux QScrollArea > QWidget > QWidget { background: transparent; }
QWidget#pageAnimaux QStackedWidget { background: transparent; }
QWidget#pageAnimaux QLabel { background:transparent; color:#243238; }
QWidget#pageAnimaux #muted { color:#6A7B80; font-size:11px; }
QWidget#pageAnimaux #sectionTitle { font-size:16px; font-weight:800; color:#1E2B30; }
QWidget#pageAnimaux #cardTitle { font-size:13px; font-weight:800; color:#1E2B30; }
QWidget#pageAnimaux QPushButton#tab { background:transparent; border:none; border-bottom:3px solid transparent;
padding:8px 14px; color:#5B706B; font-weight:600; font-size:13px; }
QWidget#pageAnimaux QPushButton#tab:hover { color:#1F5F54; }
QWidget#pageAnimaux QPushButton#tab:checked { color:#1F5F54; font-weight:800; border-bottom:3px solid #2F7F73; }
QWidget#pageAnimaux QPushButton#seg { background:#EEF4F3; border:none; border-radius:8px; padding:5px 14px;
color:#5B706B; font-weight:600; }
QWidget#pageAnimaux QPushButton#seg:hover { background:#E1EEEB; }
QWidget#pageAnimaux QPushButton#seg:checked { background:#2F7F73; color:white; }
QWidget#pageAnimaux #aiCard {
background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #EAF6F3, stop:1 #F2FAF8);
border: 1px solid #C5E3DC;
border-radius: 12px;
}
QWidget#pageAnimaux #panelCard, QWidget#pageAnimaux #kpiStatic { background:white; border:1px solid #D9E8E4; border-radius:14px; }
QWidget#pageAnimaux #kpi { background:white; border:1px solid #D9E8E4; border-radius:14px; }
QWidget#pageAnimaux #kpi:hover { background:#F8FCFB; border:1px solid #2F7F73; }
QWidget#pageAnimaux QLineEdit, QWidget#pageAnimaux QComboBox, QWidget#pageAnimaux QDateEdit,
QWidget#pageAnimaux QDoubleSpinBox, QWidget#pageAnimaux QTextEdit {
background:white; border:1px solid #D5E3E0; border-radius:8px;
padding:5px 9px; color:#243238; selection-background-color:#BFE3DB; }
QWidget#pageAnimaux QLineEdit:focus, QWidget#pageAnimaux QComboBox:focus, QWidget#pageAnimaux QDateEdit:focus,
QWidget#pageAnimaux QDoubleSpinBox:focus, QWidget#pageAnimaux QTextEdit:focus { border:1px solid #2F7F73; }
QWidget#pageAnimaux QComboBox::drop-down, QWidget#pageAnimaux QDateEdit::drop-down { border:none; width:22px; }
QWidget#pageAnimaux QPushButton#primary { background:#2F7F73; color:white; border:none; border-radius:8px;
padding:8px 16px; font-weight:700; }
QWidget#pageAnimaux QPushButton#primary:hover { background:#276C62; }
QWidget#pageAnimaux QPushButton#secondary { background:#E3F1EE; color:#2F7F73; border:1px solid #CFE5E0;
border-radius:8px; padding:8px 14px; font-weight:600; }
QWidget#pageAnimaux QPushButton#secondary:hover { background:#D3EAE5; }
QWidget#pageAnimaux QPushButton#danger { background:#FBDADA; color:#C0392B; border:none; border-radius:8px;
padding:8px 12px; font-weight:600; }
QWidget#pageAnimaux QPushButton#danger:hover { background:#F6C6C6; }
QWidget#pageAnimaux QPushButton#link { background:transparent; border:none; color:#5B706B; padding:6px 8px; font-weight:600; }
QWidget#pageAnimaux QPushButton#link:hover { color:#C0392B; }
QWidget#pageAnimaux QTableWidget { background:white; border:1px solid #DCEBE8; border-radius:12px; color:#243238; gridline-color:transparent; outline:0; }
QWidget#pageAnimaux QTableWidget::item { border-bottom:1px solid #EEF3F2; padding-left:6px; }
QWidget#pageAnimaux QTableWidget::item:selected { background:#DCF0EC; color:#243238; }
QWidget#pageAnimaux QHeaderView::section { background:white; color:#33454B; font-weight:700; border:none; border-bottom:1px solid #E3ECEA; padding:10px 6px; }
QWidget#pageAnimaux QToolButton#actEdit { background:#E8EEF2; border:none; border-radius:7px; }
QWidget#pageAnimaux QToolButton#actDel  { background:#FBDADA; border:none; border-radius:7px; }
QWidget#pageAnimaux QToolButton:hover { background:#C9E3DD; }
QWidget#pageAnimaux #card { background:white; border:1px solid #DCEBE8; border-radius:12px; }
QWidget#pageAnimaux #formTitle { font-size:13px; font-weight:700; color:#243238; }
QWidget#pageAnimaux #fieldLabel { font-size:10px; font-weight:700; color:#33454B; }
QWidget#pageAnimaux QPushButton#photoBox { background:#F6FBFA; border:2px dashed #BFD9D3; border-radius:10px; }
QWidget#pageAnimaux QPushButton#photoBox:hover { background:#EAF6F3; }
QWidget#pageAnimaux #detail { background:white; border-left:1px solid #DCEBE8; }
QWidget#pageAnimaux #detailHead { font-size:10px; font-weight:800; letter-spacing:1px; color:#2F7F73; }
QWidget#pageAnimaux #detailName { font-size:22px; font-weight:800; color:#1E2B30; }
QWidget#pageAnimaux #idChip { background:#F1F5F5; border:1px solid #E1E8E8; border-radius:8px; padding:3px 10px; font-size:11px; color:#4A5A5A; }
QWidget#pageAnimaux #detailKey { color:#33454B; font-size:12px; }
QWidget#pageAnimaux #detailVal { color:#1E2B30; font-size:12px; font-weight:600; }
QWidget#pageAnimaux #detailSection { font-size:13px; font-weight:800; color:#1E2B30; }
QWidget#pageAnimaux #descBox { background:#EAF4F2; border:1px solid #D5E7E3; border-radius:8px; padding:8px; color:#33454B; font-size:12px; }
)");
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

// =====================================================================
// === MODULE COMMANDES ================================================
// =====================================================================
// 💡 Étudiant(e) responsable du module Commandes écrit ici

/* ------------------------------------------------------------------
 *  Page Commandes : configuration
 * ------------------------------------------------------------------ */
void GPetManager::configurerPageCommandes()
{
    // Listes (remplies sans déclencher les slots automatiques)
    {
        const QSignalBlocker b1(ui->cmbStatutCommande), b2(ui->cmbTriCommande), b3(ui->cmbStatutFormCommande);
        ui->cmbStatutCommande->addItem("Tous");
        ui->cmbStatutCommande->addItems(Commande::statutsDisponibles());
        ui->cmbTriCommande->addItems(Commande::criteresTri());
        ui->cmbStatutFormCommande->addItems(Commande::statutsDisponibles());
    }

    // Calendriers : sélection de la date au clic ; « Non définie » = pas de date de livraison
    const QDate dateMin(2000, 1, 1);
    for (QDateEdit *d : {ui->dateCmdCommande, ui->dateLivCommande}) {
        d->setDisplayFormat("dd/MM/yyyy");
        d->setCalendarPopup(true);
        d->setMinimumDate(dateMin);
    }
    ui->dateLivCommande->setSpecialValueText("Non définie");
    ui->txtQuantiteCommande->setValidator(new QIntValidator(1, 99999999, this));

    remplirListeEmployesCommande();     // liste déroulante « Employé » (table EMPLOYE)
    remplirListeProduitsCommande();     // liste déroulante « Produit » (catalogue du fournisseur)

    /* Complétion du nom du fournisseur : « Pha » propose « PharmaVet Tunisie ».
     * La liste des produits dépend de ce nom, elle se remplit donc plus tôt.
     * Elle est lue une fois au démarrage : les fournisseurs ne changent pas en
     * cours de session (le module Fournisseurs a sa propre page). */
    /* Le menu déroulant des produits est plus large que son champ : les noms longs
     * et leur prix de gros tiennent en entier à l'ouverture de la liste, ce qui
     * permet de comparer les prix avant de choisir. Le champ fermé peut en tronquer
     * la fin, mais le prix exact reste affiché juste en dessous. */
    ui->cmbProduitCommande->view()->setMinimumWidth(380);

    auto *completeurFournisseur = new QCompleter(Commande::nomsFournisseurs(), this);
    completeurFournisseur->setCaseSensitivity(Qt::CaseInsensitive);
    completeurFournisseur->setFilterMode(Qt::MatchContains);
    ui->txtFournisseurCommande->setCompleter(completeurFournisseur);

    // Figures des statistiques, placées dans les zones prévues dans le .ui
    m_camembertCommande = new CamembertCommande(ui->zoneCamembertCommande);
    auto *layCamembert = new QVBoxLayout(ui->zoneCamembertCommande);
    layCamembert->setContentsMargins(0, 0, 0, 0);
    layCamembert->addWidget(m_camembertCommande);

    m_histoCommande = new HistogrammeCommande(ui->zoneHistogrammeCommande);
    auto *layHisto = new QVBoxLayout(ui->zoneHistogrammeCommande);
    layHisto->setContentsMargins(0, 0, 0, 0);
    layHisto->addWidget(m_histoCommande);

    // Largeurs minimales réduites : la barre d'outils se compresse au lieu de dépasser de l'écran
    ui->txtRechercheCommande->setMinimumWidth(170);
    ui->cmbStatutCommande->setMinimumWidth(120);
    ui->cmbTriCommande->setMinimumWidth(170);
    ui->btnAjouterCommande->setMinimumWidth(110);
    ui->tableCommande->setMinimumWidth(0);

    // Icône de recherche dans le champ
    ui->txtRechercheCommande->addAction(QIcon(":/icones/search_grey.png"), QLineEdit::LeadingPosition);

    // Tableau (QTableView : la vue ; les données viennent du modèle)
    QTableView *t = ui->tableCommande;
    t->verticalHeader()->setDefaultSectionSize(46);
    t->setItemDelegateForColumn(3, new StatutCommandeDelegate(t));
    auto *actions = new ActionsCommandeDelegate(t);
    actions->surAction = [this](int ligne, int action) {
        // différé : on évite de détruire le modèle pendant le traitement du clic
        QTimer::singleShot(0, this, [this, ligne, action]() { actionSurLigneCommande(ligne, action); });
    };
    t->setItemDelegateForColumn(4, actions);
}

// Recharge le tableau : au lancement, après chaque ajout / modification / suppression,
// et à chaque changement de recherche, de statut ou de tri
void GPetManager::rafraichirCommandes()
{
    QAbstractItemModel *nouveau = c.rechercher(ui->txtRechercheCommande->text(),
                                               ui->cmbStatutCommande->currentText(),
                                               ui->cmbTriCommande->currentIndex());
    if (!c.erreur().isEmpty()) {            // la requête a échoué : on le dit au lieu d'afficher un tableau vide
        static QString dejaVue;
        if (c.erreur() != dejaVue) {
            dejaVue = c.erreur();
            QMessageBox::warning(this, "Commandes : lecture impossible", c.erreur());
        }
    }
    ui->tableCommande->setModel(nouveau);
    delete m_modeleCommandes;               // on détruit l'ancien modèle (sinon fuite de mémoire)
    m_modeleCommandes = nouveau;

    QHeaderView *h = ui->tableCommande->horizontalHeader();
    h->setSectionResizeMode(0, QHeaderView::Fixed);
    h->setSectionResizeMode(1, QHeaderView::Stretch);
    h->setSectionResizeMode(2, QHeaderView::Stretch);
    h->setSectionResizeMode(3, QHeaderView::Fixed);
    h->setSectionResizeMode(4, QHeaderView::Fixed);
    ui->tableCommande->setColumnWidth(0, 90);
    ui->tableCommande->setColumnWidth(3, 150);
    ui->tableCommande->setColumnWidth(4, 130);
    ui->tableCommande->clearSelection();

    // Les statistiques sont recalculées à l'ouverture de leur fenêtre (bouton « Statistiques »)

    /* Arduino : ajouter, modifier ou supprimer une commande peut changer le nombre
     * de livrées. L'écran est donc remis à jour ici, au seul endroit par lequel
     * passent toutes les modifications du tableau. */
    majArduinoCommandes();
}

/* MÉTIER (module Commandes) : statistiques.
 * Le panneau s'ouvre dans la page, comme le formulaire d'ajout : le bouton
 * « Statistiques » l'affiche et masque le formulaire, et inversement, pour que
 * la colonne de droite ne soit jamais encombrée.
 * Le calcul est fait par Commande::statistiques() ; ici on ne fait que l'afficher,
 * sous forme de figures (camembert des statuts, histogramme de la fréquence). */
void GPetManager::on_btnStatsCommande_clicked()
{
    fermerFormulaireCommande();                  // un seul panneau à la fois
    viderDetailsCommande();                      // la zone de gauche revient à la liste
    afficherStatistiquesCommandes();             // chiffres recalculés à chaque ouverture
    ui->frameStatsCommande->setVisible(true);
}

void GPetManager::on_btnFermerStatsCommande_clicked()
{
    ui->frameStatsCommande->setVisible(false);
}

/* Bouton « Fermer » du cadre des détails : on referme le cadre et on oublie la
 * commande affichée. Le cadre ne réapparaît qu'au clic suivant sur une ligne
 * du tableau (voir afficherDetailsCommande). */
void GPetManager::on_btnFermerDetailsCommande_clicked()
{
    viderDetailsCommande();
    ui->tableCommande->clearSelection();
}

void GPetManager::afficherStatistiquesCommandes()
{
    if (!m_camembertCommande || !m_histoCommande)
        return;                     // sécurité : les figures ne sont pas encore construites

    m_statsCommandes = Commande::statistiques();
    const StatistiquesCommande &s = m_statsCommandes;

    // ---- Aucune commande ----
    if (s.total == 0) {
        ui->lblStatsResumeCommande->setText("Aucune commande enregistrée pour le moment.");
        m_camembertCommande->definirDonnees({});
        m_histoCommande->definirDonnees({});
        ui->lblStatsFrequenceCommande->setText("—");
        ui->lblStatsPeriodeCommande->clear();
        return;
    }

    // ---- Résumé ----
    ui->lblStatsResumeCommande->setText(
        QString("<b>%1</b> commande(s) · Montant total : <b>%2 TND</b>")
            .arg(s.total)
            .arg(QLocale(QLocale::French).toString(s.montantTotal, 'f', 3)));

    // ---- Répartition par statut : camembert (anneau) + légende ----
    QVector<PartCamembert> parts;
    for (const QString &statut : Commande::statutsDisponibles()) {
        PartCamembert part;
        part.libelle = statut;
        part.valeur = s.nombre(statut);
        part.couleur = QColor(couleursStatutCommande(statut).texte);   // même code couleur que le tableau
        parts.append(part);
    }
    m_camembertCommande->definirDonnees(parts);

    // ---- Fréquence : histogramme des commandes par mois ----
    m_histoCommande->definirDonnees(s.parMoisDetail);

    ui->lblStatsFrequenceCommande->setText(
        QString("<b>%1</b> commande(s) par mois en moyenne, sur %2 mois.")
            .arg(QString::number(s.parMois, 'f', 1))
            .arg(s.nbMois));

    QString periode = QString("Période : du %1 au %2.")
                          .arg(Commande::formaterDate(s.premiere), Commande::formaterDate(s.derniere));
    if (!s.moisLePlusActif.isEmpty())
        periode += QString(" Mois le plus actif : %1 (%2).")
                       .arg(s.moisLePlusActif).arg(s.nbMoisLePlusActif);
    if (!s.statutDominant.isEmpty())
        periode += QString(" Statut dominant : %1.").arg(s.statutDominant);
    ui->lblStatsPeriodeCommande->setText(periode);
}

void GPetManager::on_btnExporterStatsCommande_clicked()
{
    exporterStatistiquesCommandes();
}

void GPetManager::on_txtRechercheCommande_textChanged(const QString &) { rafraichirCommandes(); }
void GPetManager::on_cmbStatutCommande_currentIndexChanged(int) { rafraichirCommandes(); }
void GPetManager::on_cmbTriCommande_currentIndexChanged(int) { rafraichirCommandes(); }

/* ------------------------------------------------------------------
 *  Read : détails d'une commande (clic sur une ligne du tableau)
 * ------------------------------------------------------------------ */
/* Ferme les détails et rend la main à la liste.
 * Même principe que le calendrier du module Rendez-vous : un seul des deux
 * occupe la zone de gauche, jamais les deux à la fois. */
void GPetManager::viderDetailsCommande()
{
    m_details = Commande();
    ui->frameDetailsCommande->setVisible(false);
    ui->tableCommande->setVisible(true);
    ui->lblTitreDetailsCommande->setText("Détails d'une commande");
    majArduinoCommandes();      // l'écran revient au total dès qu'on quitte les détails
}

void GPetManager::afficherDetailsCommande(int id)
{
    if (!c.charger(id)) {
        QMessageBox::warning(this, "Erreur", c.erreur());
        return;
    }
    m_details = c;

    ui->lblDetVal0Commande->setText(Commande::formaterId(c.getId()));
    ui->lblDetVal1Commande->setText(Commande::formaterDate(c.getDateCommande()));
    ui->lblDetVal2Commande->setText(c.getDateLivraison().isValid()
                                        ? Commande::formaterDate(c.getDateLivraison()) : QString("—"));
    ui->lblDetVal3Commande->setText(c.getStatut());
    const CouleursStatutCommande cs = couleursStatutCommande(c.getStatut());
    ui->lblDetVal3Commande->setAlignment(Qt::AlignCenter);
    ui->lblDetVal3Commande->setStyleSheet(QString("background-color: %1; color: %2; border-radius: 10px;"
                                                  "font-weight: bold; font-size: 13px; padding: 2px 8px;")
                                              .arg(cs.fond, cs.texte));
    ui->lblDetVal4Commande->setText(c.getNomFournisseur().isEmpty() ? QString("—") : c.getNomFournisseur());
    ui->lblDetVal5Commande->setText(c.getQuantite() > 0 ? QString::number(c.getQuantite()) : QString("—"));
    ui->lblDetVal6Commande->setText(c.getMontantTotal() > 0
                                        ? QString::number(c.getMontantTotal(), 'f', 3) + " TND"
                                        : QString("Non défini"));
    /* Ligne de commande : le produit et le prix auquel il a été commandé.
     * « — » pour les commandes antérieures à la ligne de commande. */
    ui->lblDetVal8Commande->setText(
        c.getIdProduit() > 0
            ? QString("%1 (%2)").arg(c.getNomProduit().isEmpty() ? QString("produit supprimé")
                                                                 : c.getNomProduit(),
                                     Commande::formaterIdProduit(c.getIdProduit()))
            : QString("—"));
    ui->lblDetVal9Commande->setText(c.getPrixUnitaire() > 0
                                        ? QString::number(c.getPrixUnitaire(), 'f', 3) + " TND"
                                        : QString("—"));
    // employé qui a passé la commande : nom récupéré par charger() (jointure sur EMPLOYE)
    ui->lblDetVal7Commande->setText(c.getNomEmploye().isEmpty()
                                        ? QString("—")
                                        : QString("%1 (%2)").arg(c.getNomEmploye(),
                                                                 Commande::formaterIdEmploye(c.getIdEmploye())));
    /* Les détails remplacent la liste au lieu de se serrer en dessous : ils
     * disposent ainsi de toute la largeur, et le bouton « Fermer » ramène au
     * tableau. C'est le fonctionnement du calendrier du module Rendez-vous. */
    ui->lblTitreDetailsCommande->setText("Détails de la commande "
                                         + Commande::formaterId(c.getId()));
    ui->tableCommande->setVisible(false);
    ui->frameDetailsCommande->setVisible(true);
}

void GPetManager::on_tableCommande_clicked(const QModelIndex &index)
{
    if (!m_modeleCommandes || !index.isValid() || index.column() == 4)    // colonne Actions : gérée par le delegate
        return;
    const int id = m_modeleCommandes->data(m_modeleCommandes->index(index.row(), 0),
                                           Qt::EditRole).toInt();
    afficherDetailsCommande(id);

    /* Arduino : l'écran ne montre que les commandes LIVRÉES. Pour toutes les
     * autres, messageArduinoDetail renvoie une chaîne vide et l'écran garde le
     * total affiché — le tri se fait donc dans le modèle, pas ici. */
    const QString message = Commande::messageArduinoDetail(id);
    if (!message.isEmpty())
        envoyerArduino(message);
}

/* Envoie à l'écran le nombre total de commandes livrées.
 * Le garde-fou évite d'écrire sur l'afficheur depuis une autre page : la
 * méthode est appelée après chaque changement du tableau, y compris quand
 * l'utilisateur travaille ailleurs. */
void GPetManager::majArduinoCommandes()
{
    if (ui->SWModules->currentIndex() != PAGE_COMMANDES)
        return;
    const QString message = Commande::messageArduinoTotal();
    if (!message.isEmpty())
        envoyerArduino(message);
}

/* ------------------------------------------------------------------
 *  Formulaire « Ajouter une commande » / « Modifier la commande »
 * ------------------------------------------------------------------ */
/* Remplit la liste déroulante « Employé » à partir de la table EMPLOYE.
 * Le texte affiché est « E003 - Ben Ali Sami », la valeur enregistrée est l'ID (ici 3).
 * Le premier choix (valeur 0) n'est pas un employé : le contrôle de saisie le refuse. */
void GPetManager::remplirListeEmployesCommande()
{
    const int idChoisi = ui->cmbEmployeCommande->currentData().toInt();   // on garde la sélection en cours

    const QSignalBlocker b(ui->cmbEmployeCommande);
    ui->cmbEmployeCommande->clear();
    ui->cmbEmployeCommande->addItem("— Choisir un employé —", 0);

    const QList<EmployeChoix> employes = Commande::employesDisponibles();
    for (const EmployeChoix &e : employes)
        ui->cmbEmployeCommande->addItem(e.libelle, e.id);

    const int position = ui->cmbEmployeCommande->findData(idChoisi);
    ui->cmbEmployeCommande->setCurrentIndex(position >= 0 ? position : 0);
}

/* Remplit la liste déroulante « Produit » avec le CATALOGUE du fournisseur saisi
 * (table PRODUIT_FOURNISSEUR) : ce qu'il vend, et à quel prix de gros.
 * Le prix de gros de chaque produit est rangé dans l'élément de la liste
 * (Qt::UserRole + 1), ce qui évite une requête à chaque changement de sélection.
 * Appelée à chaque changement du nom du fournisseur. */
void GPetManager::remplirListeProduitsCommande()
{
    const int idChoisi = ui->cmbProduitCommande->currentData().toInt();   // on garde la sélection

    const QString saisie = ui->txtFournisseurCommande->text().trimmed();
    const QList<ProduitChoix> produits = Commande::produitsDuFournisseur(saisie);

    {
        const QSignalBlocker b(ui->cmbProduitCommande);
        ui->cmbProduitCommande->clear();
        if (produits.isEmpty()) {
            ui->cmbProduitCommande->addItem(saisie.isEmpty()
                                                ? "— Saisissez d'abord un fournisseur —"
                                                : "— Aucun produit pour ce fournisseur —", 0);
        } else {
            ui->cmbProduitCommande->addItem("— Choisir un produit —", 0);
            for (const ProduitChoix &p : produits) {
                ui->cmbProduitCommande->addItem(p.libelleAvecPrix, p.id);
                ui->cmbProduitCommande->setItemData(ui->cmbProduitCommande->count() - 1,
                                                    p.prixAchat, Qt::UserRole + 1);
            }
        }
        const int position = ui->cmbProduitCommande->findData(idChoisi);
        ui->cmbProduitCommande->setCurrentIndex(position >= 0 ? position : 0);
    }

    /* Un fournisseur connu mais sans catalogue est une anomalie de données, pas une
     * faute de l'utilisateur : on le dit plutôt que de laisser une liste vide. */
    const bool fournisseurConnu = !Commande::typeProduitFournisseur(saisie).isEmpty();
    ui->lblChamp6Commande->setTextFormat(Qt::RichText);
    ui->lblChamp6Commande->setText(
        (fournisseurConnu && produits.isEmpty())
            ? QString("Produit <span style=\"color:#C77700\">— ce fournisseur n'a aucun "
                      "produit à son catalogue</span>")
            : QString("Produit"));

    majPrixCommande();
}

/* Affiche le PRIX D'ACHAT du produit sélectionné : le prix de gros du fournisseur,
 * celui qui sera recopié dans LIGNE_CMD. Ce n'est pas le prix de vente au client,
 * qui reste celui de la fiche produit du module Stock. */
void GPetManager::majPrixCommande()
{
    if (ui->cmbProduitCommande->currentData().toInt() <= 0) {
        ui->txtPrixCommande->clear();
        return;
    }
    const double prixAchat = ui->cmbProduitCommande->currentData(Qt::UserRole + 1).toDouble();
    ui->txtPrixCommande->setText(prixAchat > 0 ? QString::number(prixAchat, 'f', 3) + " TND"
                                               : QString());
}

void GPetManager::on_cmbProduitCommande_currentIndexChanged(int) { majPrixCommande(); }

void GPetManager::viderFormulaireCommande()
{
    m_mode = ModeFormulaire::Ajout;
    m_idEnCours = 0;
    ui->dateCmdCommande->setDate(QDate::currentDate());
    ui->dateLivCommande->setDate(ui->dateLivCommande->minimumDate());   // « Non définie »
    ui->txtFournisseurCommande->clear();
    ui->txtQuantiteCommande->clear();
    ui->cmbStatutFormCommande->setCurrentIndex(0);
    remplirListeEmployesCommande();                 // la liste suit les employés présents en base
    ui->cmbEmployeCommande->setCurrentIndex(0);     // « — Choisir un employé — »
    remplirListeProduitsCommande();                 // vide tant qu'aucun fournisseur n'est saisi
    ui->txtPrixCommande->clear();
    ui->lblTitreFormCommande->setText("Ajouter une commande");
}

void GPetManager::fermerFormulaireCommande()
{
    viderFormulaireCommande();
    ui->frameFormCommande->setVisible(false);
}

void GPetManager::on_btnAjouterCommande_clicked()       // « + Ajouter » : ouvre le formulaire
{
    ui->frameStatsCommande->setVisible(false);   // un seul panneau à la fois dans la colonne
    viderDetailsCommande();                      // on revient à la liste si les détails sont ouverts
    viderFormulaireCommande();
    ui->tableCommande->clearSelection();
    ui->frameFormCommande->setVisible(true);
    ui->dateCmdCommande->setFocus();
}

void GPetManager::on_btnAnnulerCommande_clicked()
{
    fermerFormulaireCommande();
    ui->tableCommande->clearSelection();
}

// Icône crayon : charge la commande dans le formulaire
void GPetManager::ouvrirEditionCommande(int id)
{
    if (!c.charger(id)) {
        QMessageBox::warning(this, "Erreur", c.erreur());
        return;
    }
    m_mode = ModeFormulaire::Modification;
    m_idEnCours = id;
    ui->frameStatsCommande->setVisible(false);   // un seul panneau à la fois dans la colonne
    ui->dateCmdCommande->setDate(c.getDateCommande());
    ui->dateLivCommande->setDate(c.getDateLivraison().isValid() ? c.getDateLivraison()
                                                                : ui->dateLivCommande->minimumDate());
    ui->txtFournisseurCommande->setText(c.getNomFournisseur());
    remplirListeProduitsCommande();              // la liste dépend du fournisseur chargé
    {   // produit commandé : on le présélectionne dans la liste
        const QSignalBlocker b(ui->cmbProduitCommande);
        int position = ui->cmbProduitCommande->findData(c.getIdProduit());
        if (position < 0 && c.getIdProduit() > 0) {
            /* Le produit n'est plus dans la liste (il a changé de catégorie, ou le
             * fournisseur a changé de type depuis) : on l'ajoute pour ne pas le perdre
             * silencieusement à l'enregistrement. */
            const QString nom = Commande::nomProduitStock(c.getIdProduit());
            const QString libelle = Commande::formaterIdProduit(c.getIdProduit())
                                    + (nom.isEmpty() ? QString() : " - " + nom)
                                    + "  (hors catalogue)";
            ui->cmbProduitCommande->addItem(libelle, c.getIdProduit());
            position = ui->cmbProduitCommande->count() - 1;
            // prix historique de la ligne, pour que la sélection reste cohérente
            ui->cmbProduitCommande->setItemData(position, c.getPrixUnitaire(), Qt::UserRole + 1);
        }
        ui->cmbProduitCommande->setCurrentIndex(position >= 0 ? position : 0);
    }
    /* Prix ENREGISTRÉ au moment de la commande, et non prix actuel du produit :
     * tant que l'on ne change pas de produit, la commande garde son prix. */
    ui->txtPrixCommande->setText(c.getPrixUnitaire() > 0
                                     ? QString::number(c.getPrixUnitaire(), 'f', 3) + " TND"
                                     : QString());
    ui->txtQuantiteCommande->setText(c.getQuantite() > 0 ? QString::number(c.getQuantite()) : QString());
    ui->cmbStatutFormCommande->setCurrentText(c.getStatut());
    remplirListeEmployesCommande();
    {   // on présélectionne l'employé enregistré pour cette commande
        const int position = ui->cmbEmployeCommande->findData(c.getIdEmploye());
        ui->cmbEmployeCommande->setCurrentIndex(position >= 0 ? position : 0);
    }
    ui->lblTitreFormCommande->setText("Modifier la commande " + Commande::formaterId(id));
    ui->frameFormCommande->setVisible(true);
    ui->dateCmdCommande->setFocus();
}

void GPetManager::on_btnEnregistrerCommande_clicked()
{
    // Dates choisies dans les calendriers ; « Non définie » (date minimale) = pas de livraison
    const QDate dateCmd = ui->dateCmdCommande->date();
    const QDate dateLiv = (ui->dateLivCommande->date() == ui->dateLivCommande->minimumDate())
                              ? QDate() : ui->dateLivCommande->date();

    // Objet Commande créé avec le constructeur à partir des champs du formulaire
    const bool edition = (m_mode == ModeFormulaire::Modification);
    c = Commande(edition ? m_idEnCours : 0, dateCmd, dateLiv,
                 ui->cmbStatutFormCommande->currentText(),
                 ui->txtFournisseurCommande->text().trimmed(),
                 ui->txtQuantiteCommande->text().toInt());
    // employé qui a passé la commande (0 = aucun choix : refusé par le contrôle de saisie)
    c.setIdEmploye(ui->cmbEmployeCommande->currentData().toInt());
    // produit commandé : il devient la ligne de commande (LIGNE_CMD), avec son prix
    c.setIdProduit(ui->cmbProduitCommande->currentData().toInt());

    if (!edition) {
        if (c.ajouter()) {
            rafraichirCommandes();
            fermerFormulaireCommande();
            QMessageBox::information(this, "Succès",
                                     QString("Commande %1 ajoutée.").arg(Commande::formaterId(c.getId())));
        } else {
            QMessageBox::warning(this, "Ajout impossible", c.erreur());
        }
    } else {
        if (c.modifier()) {
            const int idModifie = c.getId();
            rafraichirCommandes();
            if (ui->frameDetailsCommande->isVisible() && m_details.getId() == idModifie)
                afficherDetailsCommande(idModifie);       // détails déjà ouverts : on les met à jour
            fermerFormulaireCommande();
            QMessageBox::information(this, "Succès", "Commande modifiée.");
        } else {
            QMessageBox::warning(this, "Modification impossible", c.erreur());
        }
    }
}

/* ------------------------------------------------------------------
 *  Icônes crayon (modifier) et poubelle (supprimer) de la colonne « Actions »
 * ------------------------------------------------------------------ */
void GPetManager::actionSurLigneCommande(int ligne, int action)
{
    if (!m_modeleCommandes)
        return;
    const int id = m_modeleCommandes->data(m_modeleCommandes->index(ligne, 0), Qt::EditRole).toInt();
    ui->tableCommande->selectRow(ligne);

    if (action == 0)
        ouvrirEditionCommande(id);
    else if (action == 1)
        supprimerCommande(id);
    else
        exporterCommandePdf(id);       // icône PDF : export direct depuis la ligne
}

void GPetManager::supprimerCommande(int id)
{
    const auto rep = QMessageBox::question(this, "Confirmation",
                                           QString("Supprimer la commande %1 ?").arg(Commande::formaterId(id)));
    if (rep != QMessageBox::Yes)
        return;

    if (c.supprimer(id)) {
        if (m_idEnCours == id)
            fermerFormulaireCommande();
        const bool etaitAffichee = (m_details.getId() == id);
        rafraichirCommandes();
        if (etaitAffichee)
            viderDetailsCommande();
        QMessageBox::information(this, "Succès", "Commande supprimée.");
    } else {
        QMessageBox::warning(this, "Suppression impossible", c.erreur());
    }
}

/* ------------------------------------------------------------------
 *  Bouton « Exporter » : PDF des détails de la commande affichée
 * ------------------------------------------------------------------ */
void GPetManager::on_btnExporterCommande_clicked()
{
    if (m_details.getId() <= 0) {
        QMessageBox::warning(this, "Export", "Cliquez d'abord sur une commande du tableau.");
        return;
    }
    exporterCommandePdf(m_details.getId());
}

/* Export PDF d'une commande désignée par son identifiant.
 * La commande est RELUE dans la base : l'icône PDF de la colonne « Actions »
 * fonctionne donc sans qu'il faille ouvrir les détails au préalable, et le document
 * reflète toujours l'état enregistré, jamais un panneau resté à l'écran. */
void GPetManager::exporterCommandePdf(int id)
{
    Commande cmd;                             // copie locale, relue dans la base
    if (!cmd.charger(id)) {
        QMessageBox::warning(this, "Export", cmd.erreur());
        return;
    }

    const QString chemin = QFileDialog::getSaveFileName(
        this, "Exporter la commande",
        QDir::homePath() + "/commande_" + Commande::formaterId(cmd.getId()) + ".pdf",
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
    painter.drawText(200, y, "Pet Manager - Commande " + Commande::formaterId(cmd.getId()));
    y += 300;

    const QStringList lignes = {
                                 "Date de commande : " + Commande::formaterDate(cmd.getDateCommande()),
                                 "Date de livraison : " + (cmd.getDateLivraison().isValid()
                                                               ? Commande::formaterDate(cmd.getDateLivraison()) : QString("—")),
                                 "Statut : " + cmd.getStatut(),
                                 "Fournisseur : " + cmd.getNomFournisseur(),
                                 "Produit : " + (cmd.getIdProduit() > 0
                                                     ? QString("%1 (%2)").arg(cmd.getNomProduit(),
                                                           Commande::formaterIdProduit(cmd.getIdProduit()))
                                                     : QString("—")),
                                 "Quantité : " + QString::number(cmd.getQuantite()),
                                 "Prix unitaire (achat) : " + (cmd.getPrixUnitaire() > 0
                                                           ? QString::number(cmd.getPrixUnitaire(), 'f', 3) + " TND"
                                                           : QString("—")),
                                 // total de la ligne : égal au montant tant qu'une commande
                                 // ne porte qu'un produit, distinct le jour où elle en portera plusieurs
                                 "Prix total de la ligne : " + (cmd.getPrixTotal() > 0
                                                           ? QString::number(cmd.getPrixTotal(), 'f', 3) + " TND"
                                                           : QString("—")),
                                 "Montant total de la commande : " + (cmd.getMontantTotal() > 0
                                                           ? QString::number(cmd.getMontantTotal(), 'f', 3) + " TND"
                                                           : QString("Non défini"))};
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

/* MÉTIER (module Commandes) : export PDF des statistiques.
 * Le document reprend le résumé, les deux figures (camembert et histogramme)
 * et le détail chiffré par statut et par mois. */
void GPetManager::exporterStatistiquesCommandes()
{
    const StatistiquesCommande &s = m_statsCommandes;
    if (s.total == 0) {
        QMessageBox::warning(this, "Export", "Aucune commande enregistrée : il n'y a rien à exporter.");
        return;
    }

    const QString chemin = QFileDialog::getSaveFileName(
        this, "Exporter les statistiques",
        QDir::homePath() + "/statistiques_commandes_" + QDate::currentDate().toString("yyyyMMdd") + ".pdf",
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
    painter.drawText(200, y, "Pet Manager - Statistiques des commandes");
    y += 180;

    painter.setFont(QFont("Segoe UI", 10));
    painter.setPen(QColor("#6B8080"));
    painter.drawText(200, y, "Document généré le " + QDate::currentDate().toString("dd/MM/yyyy"));
    y += 260;

    // ---- Résumé chiffré ----
    painter.setFont(QFont("Segoe UI", 12));
    painter.setPen(Qt::black);
    const QStringList resume = {
        QString("Nombre total de commandes : %1").arg(s.total),
        QString("Montant total : %1 TND").arg(QLocale(QLocale::French).toString(s.montantTotal, 'f', 3)),
        QString("Statut dominant : %1 (%2 commande(s))").arg(s.statutDominant).arg(s.nbStatutDominant),
        QString("Fréquence : %1 commande(s) par mois sur %2 mois")
            .arg(QString::number(s.parMois, 'f', 1)).arg(s.nbMois),
        QString("Période : du %1 au %2")
            .arg(Commande::formaterDate(s.premiere), Commande::formaterDate(s.derniere))};
    for (const QString &l : resume) {
        painter.drawText(200, y, l);
        y += 160;
    }
    y += 120;

    // ---- Figure 1 : répartition par statut ----
    painter.setFont(QFont("Segoe UI", 13, QFont::Bold));
    painter.setPen(QColor("#2A8C86"));
    painter.drawText(200, y, "Répartition par statut");
    y += 120;

    // Figures construites pour l'occasion : l'export ne dépend pas de la fenêtre affichée
    QVector<PartCamembert> parts;
    for (const QString &statut : Commande::statutsDisponibles()) {
        PartCamembert part;
        part.libelle = statut;
        part.valeur = s.nombre(statut);
        part.couleur = QColor(couleursStatutCommande(statut).texte);
        parts.append(part);
    }
    CamembertCommande figureStatuts;
    figureStatuts.definirDonnees(parts);
    HistogrammeCommande figureMois;
    figureMois.definirDonnees(s.parMoisDetail);

    const int largeurImage = pdf.width() - 400;
    const QPixmap camembert = figureStatuts.image(QSize(1500, 700));
    painter.drawPixmap(QRect(200, y, largeurImage, largeurImage * 700 / 1500), camembert);
    y += largeurImage * 700 / 1500 + 220;

    // ---- Figure 2 : fréquence par mois ----
    painter.setFont(QFont("Segoe UI", 13, QFont::Bold));
    painter.setPen(QColor("#2A8C86"));
    painter.drawText(200, y, "Nombre de commandes par mois");
    y += 120;

    const QPixmap histo = figureMois.image(QSize(1500, 600));
    painter.drawPixmap(QRect(200, y, largeurImage, largeurImage * 600 / 1500), histo);
    y += largeurImage * 600 / 1500 + 240;

    // ---- Détail chiffré (nouvelle page si la place manque) ----
    if (y > pdf.height() - 1800) {
        pdf.newPage();
        y = 300;
    }
    painter.setFont(QFont("Segoe UI", 13, QFont::Bold));
    painter.setPen(QColor("#2A8C86"));
    painter.drawText(200, y, "Détail par statut");
    y += 150;

    painter.setFont(QFont("Segoe UI", 11));
    painter.setPen(Qt::black);
    for (const QString &statut : Commande::statutsDisponibles()) {
        painter.drawText(200, y, QString("%1 : %2 commande(s) — %3 %")
                                     .arg(statut).arg(s.nombre(statut)).arg(s.pourcentage(statut)));
        y += 150;
    }
    y += 120;

    painter.setFont(QFont("Segoe UI", 13, QFont::Bold));
    painter.setPen(QColor("#2A8C86"));
    painter.drawText(200, y, "Détail par mois");
    y += 150;

    painter.setFont(QFont("Segoe UI", 11));
    painter.setPen(Qt::black);
    for (const MoisCommande &m : s.parMoisDetail) {
        if (y > pdf.height() - 300) {          // on continue sur une nouvelle page
            pdf.newPage();
            y = 300;
        }
        painter.drawText(200, y, QString("%1 : %2 commande(s)").arg(m.libelle).arg(m.nombre));
        y += 150;
    }

    painter.end();
    fichier.close();
    QMessageBox::information(this, "Succès", "Statistiques exportées avec succès.");
    QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
}

// =====================================================================
// === MODULE FOURNISSEURS =============================================
// =====================================================================

namespace {

// Délégué pour afficher la note avec des étoiles colorées
class StarRatingDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyleOptionViewItem o(opt);
        initStyleOption(&o, idx);
        o.text.clear();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);

        const double note = idx.data(Qt::DisplayRole).toDouble();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);

        if (note <= 0.0) {
            p->setPen(QColor("#A0B2B2"));
            p->setFont(QFont("Segoe UI", 10));
            p->drawText(opt.rect, Qt::AlignCenter, "Pas d'avis");
        } else {
            QString texteEtoiles;
            int pleines = static_cast<int>(note);
            bool demi = (note - pleines) >= 0.4;
            for (int i = 0; i < pleines && i < 5; ++i) texteEtoiles += "★";
            if (demi && texteEtoiles.length() < 5) texteEtoiles += "½";
            while (texteEtoiles.length() < 5) texteEtoiles += "☆";

            const QString totalTexte = QString("%1 %2").arg(texteEtoiles).arg(QString::number(note, 'f', 1));

            p->setPen(QColor("#E67E22"));
            p->setFont(QFont("Segoe UI", 11, QFont::Bold));
            p->drawText(opt.rect, Qt::AlignCenter, totalTexte);
        }
        p->restore();
    }
};

// Délégué pour afficher le type sous forme de badge arrondi
class TypeFournisseurDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyleOptionViewItem o(opt);
        initStyleOption(&o, idx);
        o.text.clear();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);

        const QString type = idx.data(Qt::DisplayRole).toString();
        if (type.trimmed().isEmpty()) return;

        p->save();
        p->setRenderHint(QPainter::Antialiasing);

        const QRect r = opt.rect.adjusted(8, 8, -8, -8);
        p->setBrush(QColor("#E4F2F1"));
        p->setPen(QPen(QColor("#B2DDD9"), 1));
        p->drawRoundedRect(r, 6, 6);

        p->setPen(QColor("#1F5F54"));
        p->setFont(QFont("Segoe UI", 9, QFont::Bold));
        p->drawText(r, Qt::AlignCenter, type);
        p->restore();
    }
};

// Délégué pour les actions Crayon (Modifier) et Poubelle (Supprimer)
class ActionsFournisseurDelegate : public QStyledItemDelegate
{
public:
    std::function<void(int ligne, int action)> surAction; // 0 = crayon, 1 = poubelle
    using QStyledItemDelegate::QStyledItemDelegate;

    static constexpr int TAILLE = 22;
    static constexpr int ESPACE = 14;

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

void GPetManager::configurerPageFournisseurs()
{
    // Icône de recherche dans le champ texte
    ui->txtRechercheFournisseur->addAction(QIcon(":/icones/search_grey.png"), QLineEdit::LeadingPosition);

    // Initialisation des critères de tri
    {
        const QSignalBlocker b(ui->cmbTriFournisseur);
        ui->cmbTriFournisseur->clear();
        ui->cmbTriFournisseur->addItem("Trier par : ID");
        ui->cmbTriFournisseur->addItem("Trier par : Nom (A-Z)");
        ui->cmbTriFournisseur->addItem("Trier par : Meilleure note");
        ui->cmbTriFournisseur->addItem("Trier par : Date contrat");
    }

    // Chargement dynamique des types dans les ComboBox
    rafraichirTypesFournisseurs();

    // Configuration du QTableView
    QTableView *t = ui->tableFournisseur;
    t->verticalHeader()->setDefaultSectionSize(46);
    t->setItemDelegateForColumn(4, new TypeFournisseurDelegate(t));
    t->setItemDelegateForColumn(5, new StarRatingDelegate(t));

    auto *actions = new ActionsFournisseurDelegate(t);
    actions->surAction = [this](int ligne, int action) {
        QTimer::singleShot(0, this, [this, ligne, action]() {
            actionSurLigneFournisseur(ligne, action);
        });
    };
    t->setItemDelegateForColumn(7, actions);

    // Initialisation des panneaux latéraux : tous masqués au départ
    fermerTousPanneauxFournisseurs();

    // Configuration de l'aperçu dynamique de la note dans le panneau d'évaluation
    afficherApercuEtoiles(ui->spinNoteFournisseur->value());
}

void GPetManager::rafraichirTypesFournisseurs()
{
    const QStringList types = Fournisseur::typesDisponibles();

    // ComboBox filtre de la barre d'outils
    {
        const QSignalBlocker b(ui->cmbFiltreTypeFournisseur);
        const QString precedent = ui->cmbFiltreTypeFournisseur->currentText();
        ui->cmbFiltreTypeFournisseur->clear();
        ui->cmbFiltreTypeFournisseur->addItem("Tous");
        ui->cmbFiltreTypeFournisseur->addItems(types);
        int idx = ui->cmbFiltreTypeFournisseur->findText(precedent);
        ui->cmbFiltreTypeFournisseur->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    // ComboBox du formulaire d'ajout/modification
    {
        const QSignalBlocker b(ui->cmbTypeFournisseur);
        const QString precedent = ui->cmbTypeFournisseur->currentText();
        ui->cmbTypeFournisseur->clear();
        ui->cmbTypeFournisseur->addItems(types);
        int idx = ui->cmbTypeFournisseur->findText(precedent);
        ui->cmbTypeFournisseur->setCurrentIndex(idx >= 0 ? idx : 0);
    }
}

void GPetManager::rafraichirFournisseurs()
{
    const QString recherche = ui->txtRechercheFournisseur->text();
    const QString typeFiltre = ui->cmbFiltreTypeFournisseur->currentText();
    const int tri = ui->cmbTriFournisseur->currentIndex();

    QAbstractItemModel *nouveau = Ftmp.afficher(recherche, typeFiltre, tri);
    ui->tableFournisseur->setModel(nouveau);
    delete m_modeleFournisseurs;
    m_modeleFournisseurs = nouveau;

    // Ajustement des largeurs de colonnes
    QHeaderView *h = ui->tableFournisseur->horizontalHeader();
    h->setSectionResizeMode(0, QHeaderView::Fixed);
    h->setSectionResizeMode(1, QHeaderView::Stretch);
    h->setSectionResizeMode(2, QHeaderView::Stretch);
    h->setSectionResizeMode(3, QHeaderView::Stretch);
    h->setSectionResizeMode(4, QHeaderView::Fixed);
    h->setSectionResizeMode(5, QHeaderView::Fixed);
    h->setSectionResizeMode(6, QHeaderView::Fixed);
    h->setSectionResizeMode(7, QHeaderView::Fixed);

    ui->tableFournisseur->setColumnWidth(0, 60);
    ui->tableFournisseur->setColumnWidth(4, 130);
    ui->tableFournisseur->setColumnWidth(5, 140);
    ui->tableFournisseur->setColumnWidth(6, 60);
    ui->tableFournisseur->setColumnWidth(7, 100);

    // Cacher les colonnes de détails internes (8 à 11)
    for (int col = 8; col <= 11; ++col) {
        ui->tableFournisseur->hideColumn(col);
    }

    const int total = nouveau ? nouveau->rowCount() : 0;
    ui->lblTotalFournisseurs->setText(QString("%1 fournisseur(s) trouvé(s)").arg(total));
}

void GPetManager::fermerTousPanneauxFournisseurs()
{
    ui->frameFormFournisseur->setVisible(false);
    ui->frameEvalFournisseur->setVisible(false);
    ui->frameLeaderboardFournisseur->setVisible(false);
    ui->frameTypesFournisseur->setVisible(false);
    ui->frameDetailsFournisseur->setVisible(false);
    ui->frameArduinoFournisseur->setVisible(false);
}

void GPetManager::on_txtRechercheFournisseur_textChanged(const QString &)
{
    rafraichirFournisseurs();
}

void GPetManager::on_cmbFiltreTypeFournisseur_currentIndexChanged(int)
{
    rafraichirFournisseurs();
}

void GPetManager::on_cmbTriFournisseur_currentIndexChanged(int)
{
    rafraichirFournisseurs();
}

// ---------------- CRUD : Formulaire Ajout / Modification ----------------
void GPetManager::on_btnAjouterFournisseur_clicked()
{
    fermerTousPanneauxFournisseurs();
    m_idFournisseurEnEdition = -1;
    ui->lblTitreFormFournisseur->setText("Nouveau Fournisseur");

    // Génération automatique du prochain ID
    ui->spinIdFournisseur->setValue(Fournisseur::prochainId());
    ui->txtNomFournisseur->clear();
    ui->txtEmailFournisseur->clear();
    ui->txtAdresseFournisseur->clear();
    ui->txtTelephoneFournisseur->clear();
    ui->txtContactFournisseur->clear();
    rafraichirTypesFournisseurs();

    ui->frameFormFournisseur->setVisible(true);
    ui->txtNomFournisseur->setFocus();
}

void GPetManager::ouvrirEditionFournisseur(int id)
{
    fermerTousPanneauxFournisseurs();
    Fournisseur f;
    if (!f.chargerParId(id)) {
        QMessageBox::warning(this, "Erreur", "Impossible de charger le fournisseur demandé.");
        return;
    }

    m_idFournisseurEnEdition = id;
    ui->lblTitreFormFournisseur->setText(QString("Modifier le Fournisseur #%1").arg(id));
    ui->spinIdFournisseur->setValue(f.getIdFournisseur());
    ui->txtNomFournisseur->setText(f.getNom());
    ui->txtEmailFournisseur->setText(f.getEmail());
    ui->txtAdresseFournisseur->setText(f.getAdresse());
    ui->txtTelephoneFournisseur->setText(f.getTelephone());
    ui->txtContactFournisseur->setText(f.getContact());

    rafraichirTypesFournisseurs();
    int idx = ui->cmbTypeFournisseur->findText(f.getTypeProduit());
    if (idx >= 0) ui->cmbTypeFournisseur->setCurrentIndex(idx);

    ui->frameFormFournisseur->setVisible(true);
    ui->txtNomFournisseur->setFocus();
}

void GPetManager::on_btnEnregistrerFournisseur_clicked()
{
    const int id = ui->spinIdFournisseur->value();
    const QString nom = ui->txtNomFournisseur->text().trimmed();
    const QString email = ui->txtEmailFournisseur->text().trimmed();
    const QString adr = ui->txtAdresseFournisseur->text().trimmed();
    const QString tel = ui->txtTelephoneFournisseur->text().trimmed();
    const QString contact = ui->txtContactFournisseur->text().trimmed();
    const QString type = ui->cmbTypeFournisseur->currentText().trimmed();

    Fournisseur f(id, nom, contact, tel, email, adr, type);
    const QStringList erreurs = f.controleSaisie(m_idFournisseurEnEdition < 0);
    if (!erreurs.isEmpty()) {
        QMessageBox::warning(this, "Saisie invalide", erreurs.join("\n"));
        return;
    }

    bool succes = false;
    if (m_idFournisseurEnEdition < 0) {
        succes = f.ajouter();
    } else {
        succes = f.modifier();
    }

    if (succes) {
        fermerTousPanneauxFournisseurs();
        rafraichirFournisseurs();
        QMessageBox::information(this, "Succès",
            m_idFournisseurEnEdition < 0 ? "Fournisseur ajouté avec succès." : "Fournisseur mis à jour.");
    } else {
        QMessageBox::critical(this, "Erreur", "Opération échouée :\n" + f.derniereErreur());
    }
}

void GPetManager::on_btnAnnulerFournisseur_clicked()
{
    fermerTousPanneauxFournisseurs();
}

void GPetManager::supprimerFournisseur(int id)
{
    const auto reponse = QMessageBox::question(
        this, "Confirmation",
        QString("Voulez-vous vraiment supprimer le fournisseur #%1 et toutes ses évaluations ?").arg(id),
        QMessageBox::Yes | QMessageBox::No);

    if (reponse != QMessageBox::Yes) return;

    if (Ftmp.supprimer(id)) {
        fermerTousPanneauxFournisseurs();
        rafraichirFournisseurs();
        QMessageBox::information(this, "Succès", "Fournisseur supprimé avec succès.");
    } else {
        QMessageBox::critical(this, "Erreur", Ftmp.derniereErreur().contains("ORA-02292") ? QString("Ce fournisseur a des commandes, il ne peut pas \u00eatre supprim\u00e9.") : QString("Impossible de supprimer ce fournisseur :\n" + Ftmp.derniereErreur()));
    }
}

void GPetManager::actionSurLigneFournisseur(int ligne, int action)
{
    if (!m_modeleFournisseurs) return;
    const int id = m_modeleFournisseurs->data(m_modeleFournisseurs->index(ligne, 0)).toInt();
    ui->tableFournisseur->selectRow(ligne);

    if (action == 0) {
        ouvrirEditionFournisseur(id);
    } else {
        supprimerFournisseur(id);
    }
}

// ---------------- Consultation des détails ----------------
void GPetManager::on_tableFournisseur_clicked(const QModelIndex &index)
{
    if (!index.isValid() || !m_modeleFournisseurs) return;
    const int id = m_modeleFournisseurs->data(m_modeleFournisseurs->index(index.row(), 0)).toInt();
    afficherDetailsFournisseur(id);
}

void GPetManager::afficherDetailsFournisseur(int id)
{
    Fournisseur f;
    if (!f.chargerParId(id)) return;

    fermerTousPanneauxFournisseurs();

    ui->lblNomDetailsFournisseur->setText(QString("%1 (#%2)").arg(f.getNom()).arg(f.getIdFournisseur()));
    ui->lblTypeDetailsFournisseur->setText("Type : " + f.getTypeProduit());
    ui->lblEmailDetailsFournisseur->setText("📧 " + (f.getEmail().isEmpty() ? "Non renseigné" : f.getEmail()));
    ui->lblTelDetailsFournisseur->setText("📞 " + (f.getTelephone().isEmpty() ? "Non renseigné" : f.getTelephone()));
    ui->lblAdresseDetailsFournisseur->setText("📍 " + (f.getAdresse().isEmpty() ? "Non renseignée" : f.getAdresse()));

    const double noteMoy = Fournisseur::noteMoyenne(id);
    const int nbAvis = Fournisseur::nombreEvaluations(id);
    if (noteMoy > 0) {
        ui->lblNoteMoyenneDetails->setText(QString("Note : ★ %1 / 5.0 (%2 avis)").arg(QString::number(noteMoy, 'f', 1)).arg(nbAvis));
    } else {
        ui->lblNoteMoyenneDetails->setText("Note : Aucune évaluation pour le moment");
    }

    // Remplir l'historique des évaluations
    const QList<EvaluationFournisseur> avis = Fournisseur::listeEvaluations(id);
    QTableWidget *tw = ui->tableAvisFournisseur;
    tw->setRowCount(avis.size());
    tw->setColumnCount(3);
    tw->setHorizontalHeaderLabels({"ID Avis", "Note", "Avis"});
    tw->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    tw->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    tw->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    tw->setColumnWidth(0, 70);
    tw->setColumnWidth(1, 60);

    for (int i = 0; i < avis.size(); ++i) {
        tw->setItem(i, 0, new QTableWidgetItem(QString::number(avis[i].idEvaluation)));
        tw->setItem(i, 1, new QTableWidgetItem(QString("%1 ★").arg(QString::number(avis[i].note, 'f', 1))));
        tw->setItem(i, 2, new QTableWidgetItem(avis[i].commentaire.isEmpty() ? "-" : avis[i].commentaire));
    }

    ui->frameDetailsFournisseur->setVisible(true);
}

void GPetManager::on_btnFermerDetailsFournisseur_clicked()
{
    ui->frameDetailsFournisseur->setVisible(false);
    ui->frameArduinoFournisseur->setVisible(false);
}

// ---------------- Système d'évaluation & Étoiles ----------------
void GPetManager::on_btnEvalFournisseur_clicked()
{
    preparerFormulaireEvaluation();
}

void GPetManager::preparerFormulaireEvaluation(int idFournisseurPreselectionne)
{
    fermerTousPanneauxFournisseurs();

    // Remplir la liste des fournisseurs existants
    ui->cmbFournisseurEval->clear();
    QSqlQuery q("SELECT IDFOURNISSEUR, NOM FROM FOURNISSEUR ORDER BY NOM ASC");
    int preselectedIdx = 0;
    int curIdx = 0;
    while (q.next()) {
        const int idf = q.value(0).toInt();
        const QString nomf = q.value(1).toString();
        ui->cmbFournisseurEval->addItem(QString("%1 (#%2)").arg(nomf).arg(idf), idf);
        if (idf == idFournisseurPreselectionne) {
            preselectedIdx = curIdx;
        }
        curIdx++;
    }

    if (ui->cmbFournisseurEval->count() == 0) {
        QMessageBox::warning(this, "Évaluation", "Veuillez d'abord enregistrer un fournisseur.");
        return;
    }

    ui->cmbFournisseurEval->setCurrentIndex(preselectedIdx);

    // Génération automatique d'un ID d'évaluation aléatoire
    const int idEvalAleatoire = Fournisseur::genererIdEvaluation();
    ui->lblIdEvalAleatoire->setText(QString("#%1").arg(idEvalAleatoire));

    ui->spinNoteFournisseur->setValue(5.0);
    ui->txtCommentaireEval->clear();
    afficherApercuEtoiles(5.0);

    ui->frameEvalFournisseur->setVisible(true);
}

void GPetManager::on_spinNoteFournisseur_valueChanged(double val)
{
    afficherApercuEtoiles(val);
}

void GPetManager::afficherApercuEtoiles(double note)
{
    QString etoiles;
    int pleines = static_cast<int>(note);
    bool demi = (note - pleines) >= 0.4;
    for (int i = 0; i < pleines && i < 5; ++i) etoiles += "★";
    if (demi && etoiles.length() < 5) etoiles += "½";
    while (etoiles.length() < 5) etoiles += "☆";

    ui->lblApercuEtoiles->setText(QString("%1 (%2 / 5.0)").arg(etoiles).arg(QString::number(note, 'f', 1)));
}

void GPetManager::on_btnEnregistrerEval_clicked()
{
    if (ui->cmbFournisseurEval->count() == 0) return;

    const int idFournisseur = ui->cmbFournisseurEval->currentData().toInt();
    const double note = ui->spinNoteFournisseur->value();
    const QString com = ui->txtCommentaireEval->text();
    QString idText = ui->lblIdEvalAleatoire->text().replace("#", "").trimmed();
    const int idEval = idText.toInt();

    QString err;
    if (Fournisseur::ajouterEvaluation(idFournisseur, note, com, idEval, err)) {
        fermerTousPanneauxFournisseurs();
        rafraichirFournisseurs();
        QMessageBox::information(this, "Succès",
            QString("Évaluation enregistrée sous l'ID #%1 avec %2 étoiles !").arg(idEval).arg(note));
    } else {
        QMessageBox::critical(this, "Erreur", "Impossible d'enregistrer l'évaluation :\n" + err);
    }
}

void GPetManager::on_btnAnnulerEval_clicked()
{
    ui->frameEvalFournisseur->setVisible(false);
}

// ---------------- Leaderboard / Classement ----------------
void GPetManager::on_btnLeaderboardFournisseur_clicked()
{
    afficherLeaderboard();
}

void GPetManager::afficherLeaderboard()
{
    fermerTousPanneauxFournisseurs();

    const QList<LeaderboardFournisseur> classement = Fournisseur::obtenirLeaderboard();
    QTableWidget *t = ui->tableLeaderboardFournisseur;
    t->setRowCount(classement.size());
    t->setColumnCount(4);
    t->setHorizontalHeaderLabels({"Rang", "Fournisseur", "Note Moy.", "Avis"});
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    t->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    t->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    t->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);
    t->setColumnWidth(0, 50);
    t->setColumnWidth(2, 75);
    t->setColumnWidth(3, 45);

    for (int i = 0; i < classement.size(); ++i) {
        const auto &item = classement[i];

        QString medaille;
        if (item.rang == 1) medaille = "🥇 1";
        else if (item.rang == 2) medaille = "🥈 2";
        else if (item.rang == 3) medaille = "🥉 3";
        else medaille = QString("#%1").arg(item.rang);

        auto *itemRang = new QTableWidgetItem(medaille);
        itemRang->setTextAlignment(Qt::AlignCenter);

        auto *itemNom = new QTableWidgetItem(item.nom);
        auto *itemNote = new QTableWidgetItem(item.noteMoyenne > 0 ? QString("%1 ★").arg(QString::number(item.noteMoyenne, 'f', 1)) : "-");
        itemNote->setTextAlignment(Qt::AlignCenter);
        itemNote->setForeground(QColor("#E67E22"));

        auto *itemNb = new QTableWidgetItem(QString::number(item.nombreAvis));
        itemNb->setTextAlignment(Qt::AlignCenter);

        t->setItem(i, 0, itemRang);
        t->setItem(i, 1, itemNom);
        t->setItem(i, 2, itemNote);
        t->setItem(i, 3, itemNb);
    }

    ui->frameLeaderboardFournisseur->setVisible(true);
}

void GPetManager::on_btnFermerLeaderboard_clicked()
{
    ui->frameLeaderboardFournisseur->setVisible(false);
}

// ---------------- Gestion dynamique des Types ----------------
void GPetManager::on_btnGererTypesFournisseur_clicked()
{
    fermerTousPanneauxFournisseurs();
    const QStringList types = Fournisseur::typesDisponibles();

    QTableWidget *t = ui->tableListeTypes;
    t->setRowCount(types.size());
    t->setColumnCount(1);
    t->setHorizontalHeaderLabels({"Types existants"});
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);

    for (int i = 0; i < types.size(); ++i) {
        t->setItem(i, 0, new QTableWidgetItem(types[i]));
    }

    ui->txtNouveauType->clear();
    ui->frameTypesFournisseur->setVisible(true);
}

void GPetManager::on_btnAjouterType_clicked()
{
    const QString nouveauType = ui->txtNouveauType->text().trimmed();
    if (nouveauType.isEmpty()) {
        QMessageBox::warning(this, "Type manquant", "Veuillez entrer le nom du type à ajouter.");
        return;
    }

    QString err;
    if (Fournisseur::ajouterType(nouveauType, err)) {
        ui->txtNouveauType->clear();
        rafraichirTypesFournisseurs();

        // Rafraîchir le tableau des types
        const QStringList types = Fournisseur::typesDisponibles();
        ui->tableListeTypes->setRowCount(types.size());
        for (int i = 0; i < types.size(); ++i) {
            ui->tableListeTypes->setItem(i, 0, new QTableWidgetItem(types[i]));
        }
        QMessageBox::information(this, "Succès", "Nouveau type ajouté avec succès.");
    } else {
        QMessageBox::warning(this, "Erreur", err);
    }
}

void GPetManager::on_btnFermerTypes_clicked()
{
    ui->frameTypesFournisseur->setVisible(false);
}

// ---------------- Exportation (PDF & Excel) ----------------
void GPetManager::on_btnExporterFournisseur_clicked()
{
    QMenu menu(this);
    menu.setStyleSheet("QMenu { background:white; border:1px solid #E0E8E8; padding:4px; font-size:12px; }"
                       "QMenu::item { padding:6px 20px; }"
                       "QMenu::item:selected { background:#E6F2F1; color:#17363A; }");

    QAction *actPdf = menu.addAction("📄 Exporter la liste en PDF");
    QAction *actExcel = menu.addAction("📊 Exporter la liste en Excel (.csv)");

    QAction *choix = menu.exec(ui->btnExporterFournisseur->mapToGlobal(QPoint(0, ui->btnExporterFournisseur->height())));
    if (!choix) return;

    const QString rech = ui->txtRechercheFournisseur->text();
    const QString ftype = ui->cmbFiltreTypeFournisseur->currentText();
    const int tri = ui->cmbTriFournisseur->currentIndex();

    if (choix == actPdf) {
        const QString chemin = QFileDialog::getSaveFileName(
            this, "Exporter en PDF",
            QDir::homePath() + "/Fournisseurs_" + QDate::currentDate().toString("yyyyMMdd") + ".pdf",
            "Documents PDF (*.pdf)");
        if (chemin.isEmpty()) return;

        QString err;
        if (Fournisseur::exporterPdf(chemin, rech, ftype, tri, err)) {
            QMessageBox::information(this, "Succès", "Fichier PDF généré avec succès.");
            QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
        } else {
            QMessageBox::critical(this, "Erreur", "Échec de l'exportation PDF :\n" + err);
        }
    } else if (choix == actExcel) {
        const QString chemin = QFileDialog::getSaveFileName(
            this, "Exporter en Excel",
            QDir::homePath() + "/Fournisseurs_" + QDate::currentDate().toString("yyyyMMdd") + ".csv",
            "Classeur CSV Excel (*.csv)");
        if (chemin.isEmpty()) return;

        QString err;
        if (Fournisseur::exporterExcel(chemin, rech, ftype, tri, err)) {
            QMessageBox::information(this, "Succès", "Fichier Excel généré avec succès.");
            QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
        } else {
            QMessageBox::critical(this, "Erreur", "Échec de l'exportation Excel :\n" + err);
        }
    }
}


// ---------------- Capteur Quai / Arduino (HC-SR04 + LEDs) ----------------
void GPetManager::on_btnArduinoFournisseur_clicked()
{
    fermerTousPanneauxFournisseurs();

    ui->cmbFournisseurArduino->clear();
    QSqlQuery q("SELECT IDFOURNISSEUR, NOM FROM FOURNISSEUR ORDER BY NOM ASC");
    while (q.next()) {
        ui->cmbFournisseurArduino->addItem(
            QString("%1 (#%2)").arg(q.value(1).toString()).arg(q.value(0).toInt()),
            q.value(0).toInt());
    }

    QTableWidget *tw = ui->tableJournalArduino;
    if (tw->columnCount() == 0) {
        tw->setColumnCount(2);
        tw->setHorizontalHeaderLabels({"Heure", "Événement"});
        tw->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        tw->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        tw->setColumnWidth(0, 65);
    }

    actualiserPortsArduino();
    ui->frameArduinoFournisseur->setVisible(true);
}

void GPetManager::on_btnFermerArduinoFournisseur_clicked()
{
    ui->frameArduinoFournisseur->setVisible(false);
}

void GPetManager::actualiserPortsArduino()
{
    const QString precedent = ui->cmbPortArduino->currentText();
    ui->cmbPortArduino->clear();
#ifdef Q_OS_WIN
    for (int i = 1; i <= 20; ++i) {
        const QString port = QString("COM%1").arg(i);
        const QByteArray dev = QString("\\\\.\\%1").arg(port).toLatin1();
        HANDLE h = CreateFileA(dev.constData(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            ui->cmbPortArduino->addItem(port);
        } else if (GetLastError() == ERROR_ACCESS_DENIED && port == precedent) {
            ui->cmbPortArduino->addItem(port);
        }
    }
#endif
    if (ui->cmbPortArduino->count() == 0) {
        ui->cmbPortArduino->addItem("COM3");
    }
    int idx = ui->cmbPortArduino->findText(precedent);
    if (idx >= 0) ui->cmbPortArduino->setCurrentIndex(idx);
}

void GPetManager::on_btnConnecterArduino_clicked()
{
    if (m_handleArduino) {
        fermerPortArduino();
        return;
    }

    const QString port = ui->cmbPortArduino->currentText().trimmed();
    if (port.isEmpty()) return;

#ifdef Q_OS_WIN
    const QByteArray dev = QString("\\\\.\\%1").arg(port).toLatin1();
    HANDLE h = CreateFileA(dev.constData(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        QMessageBox::warning(this, "Capteur Arduino",
            QString("Impossible d'ouvrir %1.\nVérifiez que le câble USB est branché et que le Moniteur Série Arduino est fermé.").arg(port));
        return;
    }

    DCB dcb = {};
    dcb.DCBlength = sizeof(dcb);
    GetCommState(h, &dcb);
    dcb.BaudRate = CBR_9600;
    dcb.ByteSize = 8;
    dcb.StopBits = ONESTOPBIT;
    dcb.Parity = NOPARITY;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    SetCommState(h, &dcb);

    COMMTIMEOUTS to = {};
    to.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(h, &to);

    m_handleArduino = h;
    m_bufferArduino.clear();
    m_livraisonEnCours = false;

    if (!m_timerArduino) {
        m_timerArduino = new QTimer(this);
        connect(m_timerArduino, &QTimer::timeout, this, &GPetManager::lireDonneesArduino);
    }
    m_timerArduino->start(150);

    ui->btnConnecterArduino->setText("Déconnecter");
    ui->lblStatutConnexionArduino->setText("● Connecté (" + port + ")");
    ui->lblStatutConnexionArduino->setStyleSheet("color:#2E7D32; font-size:11px; font-weight:bold;");
    ui->lblEtatQuaiTitre->setText("Lecture du capteur en cours...");
    ajouterJournalArduino("Capteur connecté sur " + port);
#endif
}

void GPetManager::fermerPortArduino()
{
    if (m_timerArduino) m_timerArduino->stop();
#ifdef Q_OS_WIN
    if (m_handleArduino) {
        CloseHandle(static_cast<HANDLE>(m_handleArduino));
        m_handleArduino = nullptr;
    }
#endif
    if (ui && ui->btnConnecterArduino) {
        ui->btnConnecterArduino->setText("Connecter");
        ui->lblStatutConnexionArduino->setText("● Déconnecté");
        ui->lblStatutConnexionArduino->setStyleSheet("color:#6B8080; font-size:11px; font-weight:bold;");
        ui->frameEtatQuaiArduino->setStyleSheet(".QFrame { background-color:#F4F7F7; border:1px solid #CFE5E3; border-radius:8px; }");
        ui->lblEtatQuaiTitre->setText("Capteur en attente de connexion");
        ui->lblEtatQuaiTitre->setStyleSheet("color:#17363A; font-size:14px; font-weight:bold;");
        ui->lblDistanceArduino->setText("Distance mesurée : —");
        ui->lblLedBleueArduino->setText("🔵 LED Bleue : Éteinte");
        ui->lblLedRougeArduino->setText("🔴 LED Rouge : Éteinte");
    }
}

void GPetManager::lireDonneesArduino()
{
#ifdef Q_OS_WIN
    if (!m_handleArduino) return;
    char buf[256];
    DWORD lus = 0;
    if (!ReadFile(static_cast<HANDLE>(m_handleArduino), buf, sizeof(buf), &lus, nullptr) || lus == 0)
        return;

    m_bufferArduino.append(buf, static_cast<int>(lus));
    int pos;
    while ((pos = m_bufferArduino.indexOf('\n')) != -1) {
        const QString ligne = QString::fromLatin1(m_bufferArduino.left(pos)).trimmed();
        m_bufferArduino.remove(0, pos + 1);
        if (!ligne.startsWith("DIST:")) continue;

        double dist = -1.0;
        QString etat;
        for (const QString &part : ligne.split(';')) {
            if (part.startsWith("DIST:")) dist = part.mid(5).toDouble();
            else if (part.startsWith("ETAT:")) etat = part.mid(5).trimmed();
        }

        const bool livraison = (etat == "LIVRAISON");
        ui->lblDistanceArduino->setText(
            dist >= 0 ? QString("Distance mesurée : %1 cm").arg(QString::number(dist, 'f', 1))
                      : "Distance mesurée : Hors portée");

        if (livraison) {
            ui->frameEtatQuaiArduino->setStyleSheet(".QFrame { background-color:#E3F2FD; border:1px solid #90CAF9; border-radius:8px; }");
            ui->lblEtatQuaiTitre->setText("📦 Livraison détectée !");
            ui->lblEtatQuaiTitre->setStyleSheet("color:#1565C0; font-size:14px; font-weight:bold;");
            ui->lblLedBleueArduino->setText("🔵 LED Bleue : Allumée");
            ui->lblLedBleueArduino->setStyleSheet("color:#1565C0; font-size:11px; font-weight:bold;");
            ui->lblLedRougeArduino->setText("🔴 LED Rouge : Éteinte");
            ui->lblLedRougeArduino->setStyleSheet("color:#6B8080; font-size:11px;");
        } else {
            ui->frameEtatQuaiArduino->setStyleSheet(".QFrame { background-color:#FDECEC; border:1px solid #EF9A9A; border-radius:8px; }");
            ui->lblEtatQuaiTitre->setText("⏳ Quai libre — Aucun colis");
            ui->lblEtatQuaiTitre->setStyleSheet("color:#C62828; font-size:14px; font-weight:bold;");
            ui->lblLedBleueArduino->setText("🔵 LED Bleue : Éteinte");
            ui->lblLedBleueArduino->setStyleSheet("color:#6B8080; font-size:11px;");
            ui->lblLedRougeArduino->setText("🔴 LED Rouge : Allumée");
            ui->lblLedRougeArduino->setStyleSheet("color:#C62828; font-size:11px; font-weight:bold;");
        }

        if (livraison != m_livraisonEnCours) {
            m_livraisonEnCours = livraison;
            const QString fourn = ui->cmbFournisseurArduino->currentText();
            if (livraison) {
                ajouterJournalArduino(QString("📦 Arrivée (%1 cm) · %2").arg(QString::number(dist, 'f', 1)).arg(fourn));
            } else {
                ajouterJournalArduino("⏳ Quai libéré");
            }
        }
    }
#endif
}

void GPetManager::envoyerCommandeArduino(const QByteArray &cmd)
{
#ifdef Q_OS_WIN
    if (!m_handleArduino) {
        QMessageBox::information(this, "Capteur Arduino", "Connectez d'abord le capteur.");
        return;
    }
    DWORD ecrits = 0;
    WriteFile(static_cast<HANDLE>(m_handleArduino), cmd.constData(), static_cast<DWORD>(cmd.size()), &ecrits, nullptr);
#else
    Q_UNUSED(cmd);
#endif
}

void GPetManager::on_btnTestLedBleue_clicked()  { envoyerCommandeArduino("LED:BLUE\n"); }
void GPetManager::on_btnTestLedRouge_clicked()  { envoyerCommandeArduino("LED:RED\n"); }
void GPetManager::on_btnModeAutoArduino_clicked() { envoyerCommandeArduino("LED:AUTO\n"); }

void GPetManager::ajouterJournalArduino(const QString &message)
{
    QTableWidget *tw = ui->tableJournalArduino;
    tw->insertRow(0);
    tw->setItem(0, 0, new QTableWidgetItem(QTime::currentTime().toString("HH:mm:ss")));
    tw->setItem(0, 1, new QTableWidgetItem(message));
    if (tw->rowCount() > 30) tw->removeRow(30);
}
// =====================================================================
// === MODULE EMPLOYES =================================================
// =====================================================================
// 💡 Étudiant(e) responsable du module Employés écrit ici

/* ==================================================================
 *  MÉTIER AVANCÉ : PRÉDICTION — la vue
 *
 *  Rien n'est calculé ici et aucune requête n'est écrite ici. La
 *  fenêtre sélectionne une commande, demande à la classe Commande ce
 *  qu'elle prédit, et affiche la réponse.
 * ================================================================== */

/* Petit utilitaire d'affichage : remplit un QTableWidget à partir de lignes
 * déjà mises en forme. Il ne connaît ni la base ni les règles métier. */
static void remplirTableauCommande(QTableWidget *table, const QStringList &entetes,
                                   const QVector<QStringList> &lignes)
{
    table->clear();
    table->setColumnCount(entetes.size());
    table->setHorizontalHeaderLabels(entetes);
    table->setRowCount(lignes.size());
    for (int i = 0; i < lignes.size(); ++i) {
        const QStringList &ligne = lignes[i];
        for (int j = 0; j < entetes.size(); ++j) {
            QTableWidgetItem *cellule = new QTableWidgetItem(j < ligne.size() ? ligne[j] : QString());
            if (j > 0)
                cellule->setTextAlignment(Qt::AlignCenter);
            table->setItem(i, j, cellule);
        }
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setStretchLastSection(true);
}

void GPetManager::on_btnPredictionCommande_clicked()
{
    fermerFormulaireCommande();
    ui->frameStatsCommande->setVisible(false);     // un seul panneau à la fois
    viderDetailsCommande();                        // la zone de gauche revient à la liste
    afficherPredictionCommande();
    ui->framePredictionCommande->setVisible(true);
}

void GPetManager::on_btnFermerPredictionCommande_clicked()
{
    ui->framePredictionCommande->setVisible(false);
}

void GPetManager::on_btnActualiserPredictionCommande_clicked()
{
    afficherPredictionCommande();
}

void GPetManager::afficherPredictionCommande()
{
    const int idFournisseur = m_details.getIdFournisseur();

    if (idFournisseur <= 0) {
        ui->lblPredictionIntroCommande->setText(
            QString::fromUtf8("Cliquez sur une commande dans le tableau, puis sur "
                              "<b>Actualiser</b> : je prédirai la quantité à commander "
                              "chez ce fournisseur aujourd'hui."));
        ui->lblPredictionQuantiteCommande->clear();
        ui->lblPredictionDelaiCommande->clear();
        ui->lblPredictionRisqueCommande->clear();
        ui->lblPredictionVoisinsCommande->clear();
        ui->lblPredictionErreurCommande->clear();
        ui->tableVoisinsCommande->setRowCount(0);
        return;
    }

    const QDate aujourdhui = QDate::currentDate();
    const QLocale francais(QLocale::French);

    /* Ce que l'on connait AVANT de commander : le fournisseur, la date, et
     * le delai souhaite s'il est lisible sur la commande selectionnee.
     * La quantite, elle, est justement ce que le modele doit trouver. */
    const QDate dc = m_details.getDateCommande();
    const QDate dl = m_details.getDateLivraison();
    const int delaiSouhaite = (dc.isValid() && dl.isValid()) ? int(dc.daysTo(dl)) : -1;
    const int quantiteReelle = m_details.getQuantite();

    const QVariantMap p = Commande::predire(idFournisseur, quantiteReelle,
                                            delaiSouhaite, aujourdhui);

    ui->lblPredictionIntroCommande->setText(
        QString::fromUtf8("Pour un réapprovisionnement chez <b>%1</b> aujourd'hui%2 :")
            .arg(m_details.getNomFournisseur().isEmpty()
                     ? QString::fromUtf8("ce fournisseur") : m_details.getNomFournisseur(),
                 delaiSouhaite >= 0
                     ? QString::fromUtf8(", avec un délai de %1 jours").arg(delaiSouhaite)
                     : QString()));

    /* ---- La quantite : c'est la prediction principale, celle des k plus
     * proches voisins. Arrondie a l'unite : on ne commande pas 22,5 boites. ---- */
    const double quantite = p.value("quantite").toDouble();
    if (quantite >= 0.0) {
        const int arrondie = int(quantite + 0.5);
        QString texte = QString::fromUtf8("Quantité estimée : <b>%1 unité(s)</b>")
                            .arg(arrondie);
        // Comparaison avec la commande selectionnee : le modele se juge a l'oeil
        if (quantiteReelle > 0) {
            const double ecart = 100.0 * qAbs(double(arrondie) - quantiteReelle) / quantiteReelle;
            texte += QString::fromUtf8("  <span style=\"color:#6B7280\">(la commande "
                                       "sélectionnée en demandait %1, soit %2 % d'écart)</span>")
                         .arg(quantiteReelle)
                         .arg(QString::number(ecart, 'f', 0));
        }
        ui->lblPredictionQuantiteCommande->setText(texte);
    } else {
        ui->lblPredictionQuantiteCommande->setText(
            QString::fromUtf8("Quantité : <span style=\"color:#B91C1C\">indisponible</span>"));
    }

    const double delai = p.value("delai").toDouble();
    if (delai >= 0.0)
        ui->lblPredictionDelaiCommande->setText(
            QString::fromUtf8("Délai habituel : <b>%1 jours</b>")
                .arg(QString::number(delai, 'f', 0)));
    else
        ui->lblPredictionDelaiCommande->setText(
            QString::fromUtf8("Délai : <span style=\"color:#B91C1C\">indisponible</span>"));

    // Le risque vient de l'autre algorithme : la regression logistique
    const int quantitePourRisque = (quantite >= 0.0) ? int(quantite + 0.5)
                                                     : qMax(1, quantiteReelle);
    const double risque = c.risqueAnnulation(idFournisseur, quantitePourRisque,
                                             delai >= 0.0 ? int(delai) : 7, aujourdhui);
    if (risque < 0.0) {
        ui->lblPredictionRisqueCommande->setText(
            QString::fromUtf8("Risque : <span style=\"color:#B91C1C\">indisponible</span>"));
    } else {
        const QString couleur = risque < 20.0 ? "#1F6F6B" : (risque < 40.0 ? "#D97706" : "#B91C1C");
        ui->lblPredictionRisqueCommande->setText(
            QString::fromUtf8("Risque d'annulation : <b style=\"color:%1\">%2 %</b>")
                .arg(couleur, QString::number(risque, 'f', 0)));
    }

    /* ---- Les voisins, pour que le chiffre puisse etre justifie. On affiche
     * la distance : c'est elle qui explique pourquoi ces commandes-la ont
     * ete retenues, et pourquoi la premiere pese plus que la derniere. ---- */
    const QVector<QVariantMap> voisins =
        Commande::voisinsPourQuantite(idFournisseur, delaiSouhaite, aujourdhui, 5);
    QVector<QStringList> lignes;
    for (const QVariantMap &v : voisins) {
        const double d = v.value("delai").toDouble();
        lignes.append(QStringList()
                      << Commande::formaterId(v.value("id").toInt())
                      << v.value("fournisseur").toString()
                      << QString::number(v.value("quantite").toInt())
                      << (d >= 0.0 ? QString::number(int(d)) + " j" : QString::fromUtf8("—"))
                      << francais.toString(v.value("distance").toDouble(), 'f', 2));
    }
    remplirTableauCommande(ui->tableVoisinsCommande,
                           QStringList() << "ID" << "Fournisseur" << QString::fromUtf8("Qté")
                                         << QString::fromUtf8("Délai") << "Distance",
                           lignes);

    QStringList manques;
    if (quantite < 0.0)
        manques << QString::fromUtf8("la <b>quantité</b> (il faut 3 commandes voisines dont "
                                     "la quantité est renseignée, j'en trouve %1)")
                       .arg(p.value("voisinsQuantite").toInt());
    if (delai < 0.0)
        manques << QString::fromUtf8("le <b>délai</b> (il faut 3 commandes voisines ayant "
                                     "une date de livraison, j'en trouve %1)")
                       .arg(p.value("voisinsDelai").toInt());

    QString explication = voisins.isEmpty()
        ? QString::fromUtf8("Aucune commande comparable dans la base : il n'y a rien sur "
                            "quoi fonder une prédiction.")
        : QString::fromUtf8("Calculé par les <b>k plus proches voisins</b> (k = 5) : voici "
                            "les %1 commandes les plus ressemblantes, classées par distance. "
                            "La quantité n'entre pas dans cette distance, puisque c'est elle "
                            "que l'on cherche.").arg(voisins.size());
    if (!manques.isEmpty())
        explication += QString::fromUtf8("<br><br>Je ne peux pas prédire %1.")
                           .arg(manques.join(QString::fromUtf8(" ni ")));
    ui->lblPredictionVoisinsCommande->setText(explication);

    const double erreur = Commande::erreurPredictionQuantite();
    ui->lblPredictionErreurCommande->setText(
        erreur >= 0.0
            ? QString::fromUtf8("Éprouvé sur l'historique en retirant chaque commande à tour "
                                "de rôle : le modèle se trompe de <b>%1 %</b> en moyenne sur "
                                "la quantité.").arg(QString::number(erreur, 'f', 0))
            : QString::fromUtf8("Pas assez de commandes pour mesurer l'erreur du modèle."));
}

/* ------------------------------------------------------------------
 *  Indicateur de risque : il suit la saisie du formulaire d'ajout.
 *  Changer de fournisseur, de quantité ou de date le met à jour.
 * ------------------------------------------------------------------ */
void GPetManager::majRisqueCommande()
{
    if (!ui->frameFormCommande->isVisible())
        return;                       // inutile de calculer tant que le formulaire est fermé

    const QDate dateCmd = ui->dateCmdCommande->date();
    const QDate dateLiv = ui->dateLivCommande->date();
    const int delai = (dateCmd.isValid() && dateLiv.isValid() && dateLiv >= dateCmd)
                          ? dateCmd.daysTo(dateLiv) : 7;

    const double risque = c.risqueAnnulation(ui->txtFournisseurCommande->text(),
                                             ui->txtQuantiteCommande->text().toInt(),
                                             delai, dateCmd);
    if (risque < 0.0) {
        ui->lblRisqueTexteCommande->setText(
            QString::fromUtf8("Fournisseur inconnu ou historique trop court "
                              "(20 commandes minimum)."));
        return;
    }
    const QString couleur = risque < 20.0 ? "#1F6F6B" : (risque < 40.0 ? "#D97706" : "#B91C1C");
    const QString niveau = risque < 20.0 ? QString::fromUtf8("faible")
                                         : (risque < 40.0 ? QString::fromUtf8("à surveiller")
                                                          : QString::fromUtf8("élevé"));
    QString texte =
        QString::fromUtf8("<span style=\"color:%1; font-size:15px; font-weight:bold\">%2 %</span>"
                          " &#8212; risque %3 (régression logistique).")
            .arg(couleur, QString::number(risque, 'f', 0), niveau);

    /* Aide à la décision : le k plus proches voisins propose une quantité à
     * partir des commandes comparables. Suggestion, jamais imposée — la
     * saisie de l'utilisateur n'est pas modifiée. */
    const QVariantMap p = Commande::predire(ui->txtFournisseurCommande->text(),
                                            0, int(delai), dateCmd);
    const double suggeree = p.value("quantite").toDouble();
    if (suggeree >= 0.0) {
        const int arrondie = int(suggeree + 0.5);
        texte += QString::fromUtf8("<br>Quantité suggérée pour ce fournisseur : "
                                   "<b>%1 unité(s)</b> (k plus proches voisins).")
                     .arg(arrondie);
    }
    ui->lblRisqueTexteCommande->setText(texte);
}

void GPetManager::on_txtFournisseurCommande_textChanged(const QString &)
{
    remplirListeProduitsCommande();   // la liste des produits suit le catalogue du fournisseur
    majRisqueCommande();
}
void GPetManager::on_txtQuantiteCommande_textChanged(const QString &) { majRisqueCommande(); }
void GPetManager::on_dateCmdCommande_dateChanged(const QDate &) { majRisqueCommande(); }
void GPetManager::on_dateLivCommande_dateChanged(const QDate &) { majRisqueCommande(); }

// =====================================================================
// === ARDUINO (atelier 4) : reception commune =========================
// =====================================================================
// Chaque ligne recue de l'Arduino est envoyee au module concerne
// selon son debut (PROD / CHERCHE = Stock, les autres = Commandes plus tard).
void GPetManager::lireArduino()
{
    bufferArduino += A.read_from_arduino();
    while (bufferArduino.contains('\n')) {                 // une ligne complete
        const int pos = bufferArduino.indexOf('\n');
        const QString trame = QString::fromUtf8(bufferArduino.left(pos)).trimmed();
        bufferArduino.remove(0, pos + 1);
        if (trame.isEmpty()) continue;

        qDebug() << "Arduino -> Qt :" << trame;
        if (trame.startsWith("PROD;") || trame.startsWith("CHERCHE;"))
            traiterArduinoStock(trame);
        else if (trame.startsWith("RDV;"))
            traiterArduinoRdv(trame);          // carte du module Rendez-vous
        else if (trame.startsWith("TEMP;"))
            traiterArduinoTemp(trame);         // carte du module Animaux (capteur de température)
        else if (trame.startsWith("POINTAGE;")) {
            if (m_employesPage)
                m_employesPage->traiterArduino(trame);
        }
        // Module Commandes : ses messages seront traites ici
    }
}

// OUTPUT : Qt -> Arduino (une ligne terminee par \n)
void GPetManager::envoyerArduino(const QString &message)
{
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
    const bool actif = (ui->SWModules->currentIndex() == PAGE_RENDEZVOUS)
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
// === MODULE STOCK : demi-scenario Arduino (clavier 4x4) ==============
// =====================================================================
//  PROD;id;nom;type;quantite;seuil;prix;dateJJMMAAAA;emplacement -> INSERT dans STOCK
//  CHERCHE;id                                                    -> SELECT dans STOCK
//  Reponses : OK | ALERTE | ERR;message | INFO;nom;quantite | INCONNU
void GPetManager::traiterArduinoStock(const QString &trame)
{
    const QStringList p = trame.split(';');

    // ---------- Recherche par Id (touche B) : SELECT ----------
    if (p[0] == "CHERCHE" && p.size() == 2) {
        Produit prod;
        if (prod.chargerParId(p[1].toInt())) {
            // l'ecran LCD n'affiche pas les accents
            QString nom = prod.getNom().normalized(QString::NormalizationForm_D);
            nom.remove(QRegularExpression("[^\\x00-\\x7F]"));
            envoyerArduino("INFO;" + nom.left(16) + ";" + QString::number(prod.getQuantite()));
        } else {
            envoyerArduino("INCONNU");
        }
        return;
    }

    // ---------- Ajout d'un produit livre (touche A) : INSERT ----------
    if (p[0] != "PROD" || p.size() != 9) {
        envoyerArduino("ERR;Trame invalide");
        return;
    }

    // Type tape au clavier : 1, 2, 3 -> categorie de la table STOCK
    const QStringList cats = Produit::categories();   // Alimentation, Médicament, Équipement
    const int numero = p[3].toInt();
    const QString categorie = (numero >= 1 && numero <= cats.size()) ? cats[numero - 1] : QString();

    Produit prod(p[1].toInt(), p[2], categorie, p[4].toInt(), p[5].toInt(),
                 p[6].toDouble(), QDate::fromString(p[7], "ddMMyyyy"), p[8]);

    // Meme controle de saisie que le formulaire
    const QStringList erreurs = prod.controleSaisie(true);
    if (!erreurs.isEmpty()) {
        qDebug() << "Saisie Arduino refusee :" << erreurs;
        envoyerArduino("ERR;Saisie invalide");
        return;
    }
    if (Ptmp.existe(prod.getIdProduit())) { envoyerArduino("ERR;Id existe deja");  return; }
    if (Ptmp.nomExiste(prod.getNom(), 0)) { envoyerArduino("ERR;Nom existe deja"); return; }

    if (!prod.ajouter()) {                                 // INSERT dans la BD
        qDebug() << "Erreur BD :" << prod.derniereErreur();
        envoyerArduino("ERR;Echec BD");
        return;
    }

    rafraichir();                                          // le tableau du stock se met a jour

    if (prod.getQuantite() <= prod.getSeuilMin()) {
        envoyerArduino("ALERTE");                          // ecran : "! Sous le seuil"
        verifierStock(true);                               // metier 1 : alerte e-mail
    } else {
        envoyerArduino("OK");                              // ecran : "Produit ajoute"
    }
}

// =====================================================================
// === MODULE ANIMAUX : scenario Arduino (capteur de temperature DHT11) =
// =====================================================================
//  Arduino -> Qt : TEMP;temperature;humidite     (valeur brute du DHT11, toutes les 2 s)
//                  TEMP;ERR                      (capteur illisible)
//  Qt -> Arduino : TEMP;READ                     (mesure immediate)
//                  TEMP;ETAT;NORMALE|FIEVRE|HYPOTHERMIE|OFF   (LED de la carte)
//  La carte ne decide rien : seuils, etat selon l'espece et UPDATE Oracle sont dans la fenetre Temperature.
//  Les mesures ne sont utilisees que si cette fenetre est ouverte en mode Arduino.
void GPetManager::traiterArduinoTemp(const QString &trame)
{
    if (m_dlgTemp.isNull()) return;                        // aucune fenetre Temperature ouverte : on ignore

    const QStringList p = trame.split(';');
    if (p.size() == 2 && p[1] == "ERR") { m_dlgTemp->arduinoErreur(); return; }

    if (p.size() != 3) { qDebug() << "Trame TEMP invalide :" << trame; return; }
    bool okT = false, okH = false;
    const double temp = p[1].toDouble(&okT);
    const double hum  = p[2].toDouble(&okH);
    if (!okT || !okH) { qDebug() << "Trame TEMP illisible :" << trame; return; }

    m_dlgTemp->recevoirArduino(temp, hum);                 // l'etat (Normale / Fievre / Hypothermie) est calcule ici, selon l'espece
}
