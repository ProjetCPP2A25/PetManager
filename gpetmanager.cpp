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
    // ---------------- MODULE COMMANDES : initialisation ----------------
    configurerPageCommandes();
    fermerFormulaireCommande();      // le formulaire n'apparait qu'apres « + Ajouter »
    viderDetailsCommande();          // les details n'apparaissent qu'au clic sur une commande
    rafraichirCommandes();           // Read : affichage de la liste au lancement

    configurerNavigation();          // titre de la page et etat du bouton
}

GPetManager::~GPetManager()
{
    delete ui;
    delete m_modeleCommandes;      // modele du tableau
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
    ui->lblIconeTitre->setPixmap(icone("cart_teal").pixmap(64, 64));
    ui->lblTitre->setText("Commandes");
    ui->btnCommandes->setChecked(true);

    majArduinoCommandes();      // l'ecran affiche le total des commandes livrees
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
    if (ui->SWModules->currentIndex() != PAGE_MODULE)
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
        /* Le module Commandes n'attend aucun message de la carte : l'ecran
         * recoit, il n'emet pas. La trame est journalisee et c'est tout. */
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
