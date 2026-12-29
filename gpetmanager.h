#ifndef GPETMANAGER_H
#define GPETMANAGER_H

#include <QMainWindow>
#include <QPointer>
#include <QFrame>
#include <QIcon>
#include <QMap>
#include <QList>
#include <QVector>
#include <QDate>
#include <QPixmap>
#include <QBrush>
#include <functional>
#include <QAbstractItemModel>   // module Commandes : modèle du tableau, QModelIndex

#include "produit.h"
#include "commande.h"
#include "fournisseur.h"
#include "rendezvous.h"
#include "animal.h"              // module Animaux : classe Animal + widgets (ClickableFrame, DonutChart, LineChart, GaugeWidget, température, carnet de santé)
#include "arduino.h"             // Arduino (atelier 4) : classe commune à tous les modules

class QLabel;
class QPushButton;
class QTimer;
class QAbstractItemView;
class QTableWidget;
class QTableWidgetItem;
class QLineEdit;
class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QTextEdit;
class QScrollArea;
class QStackedWidget;

QT_BEGIN_NAMESPACE
namespace Ui { class GPetManager; }
QT_END_NAMESPACE

// une "analyse intelligente" : niveau = info | warn | ok (module Animaux)
struct Insight {
    QString level;
    QString html;
};

// =====================================================================
//  VUE du module Stock : affiche les données et gère les interactions.
//  Aucune requête SQL ici : tout passe par la classe Produit (modèle).
// =====================================================================
class GPetManager : public QMainWindow
{
    Q_OBJECT

public:
    explicit GPetManager(QWidget *parent = nullptr);
    ~GPetManager();
    void demarrerSurveillance();      // 1er contrôle du stock, appelé par main()

protected:
    bool eventFilter(QObject *objet, QEvent *evenement) override;   // clic sur une carte IA

private slots:
    // =====================================================================
    // === SLOTS GÉNÉRAUX (NAVIGATION ENTRE PAGES) =========================
    // =====================================================================
    // 💡 Navigation commune à tous les modules
    void changerPage(int index);

    // =====================================================================
    // === MODULE STOCK ====================================================
    // =====================================================================
    // 💡 Étudiante responsable du module Stock (Chahed Matoussi) travaille ici uniquement
    // ---- CRUD (slots reliés automatiquement aux boutons du .ui) ----
    void on_btnEnregistrerStock_clicked();      // Ajouter  (Create)
    void on_btnModifierStock_clicked();         // Modifier (Update)
    void on_btnSupprimerStock_clicked();        // Supprimer (Delete)
    void on_btnAnnulerStock_clicked();
    void on_btnExcelStock_clicked();

    // ---- Métier 1 : alerte e-mail de réapprovisionnement ----
    void on_btnVerifierStock_clicked();
    void on_btnEnvoyerAlerteStock_clicked();
    void on_btnExcelSuggestionsStock_clicked();
    void on_btnEnregistrerConfigStock_clicked();
    void on_btnTesterEmailStock_clicked();
    void on_btnViderHistoriqueStock_clicked();

    // ---- Métier 2 : alternatives proposées par l'IA ----
    void on_btnDemanderIAStock_clicked();

    void rafraichir();
    void afficherTableau();                     // Read
    void afficherNotifications();

    // ---- Arduino (commun) : réception des données de la carte ----
    void lireArduino();

    // =====================================================================
    // === MODULE ANIMAUX ==================================================
    // =====================================================================
    // 💡 Module Animaux
    // ---- Liste / filtres / tri ----
    void applyFilter();
    void resetFilters();
    void trierParNom();
    // ---- Formulaire (CRUD) ----
    void saveAnimal();
    void clearForm();
    void choosePhoto();
    void editAnimal(const QString &id);
    void deleteAnimal(const QString &id);
    // ---- Statistiques ----
    void updateDashboard();
    void filtrerParEspece(const QString &espece);
    void filtrerParStatut(int index);          // 0 = tous, 1 = bonne santé, 2 = surveillance
    void exporterRapportPdf();
    void traiterQuestionIA();
    // ---- Température / carnet de santé / alertes ----
    void ouvrirTemperature();
    void ouvrirCarnet();
    void ouvrirRation();
    void ouvrirAlertes();
    void majAlertes();

    // =====================================================================
    // === MODULE RENDEZ-VOUS ==============================================
    // =====================================================================
    // 💡 Étudiant(e) responsable du module Rendez-vous écrit ici ses slots
    // ---- Page Rendez-vous (slots reliés automatiquement aux widgets du .ui) ----
    void on_btnAjouterRdv_clicked();             // « + Ajouter » : ouvre le formulaire
    void on_btnEnregistrerRdv_clicked();         // ajout ou modification selon le mode
    void on_btnAnnulerRdv_clicked();             // ferme le formulaire
    void on_btnExporterRdv_clicked();            // export PDF des détails
    void on_btnFermerDetailsRdv_clicked();       // ferme le cadre des détails
    void on_btnStatsRdv_clicked();               // ouvre le panneau des statistiques
    void on_btnFermerStatsRdv_clicked();         // ferme le panneau des statistiques
    void on_btnExporterStatsRdv_clicked();       // export PDF des statistiques (figures comprises)
    void on_tableRdv_clicked(const QModelIndex &index);        // Read : détails du rendez-vous cliqué
    void on_txtRechercheRdv_textChanged(const QString &texte); // métier : recherche par ID
    void on_cmbStatutRdv_currentIndexChanged(int index);       // métier : filtre de statut
    void on_cmbTriRdv_currentIndexChanged(int index);          // métier : tri

    // ---- MÉTIER AVANCÉ : calendrier dynamique (cases déplaçables) ----
    void on_btnCalendrierRdv_clicked();          // ouvre le calendrier du mois
    void on_btnFermerCalendrierRdv_clicked();
    void on_btnMoisPrecedentRdv_clicked();
    void on_btnMoisSuivantRdv_clicked();
    void on_btnAujourdhuiRdv_clicked();
    void on_tableCalendrierRdv_itemSelectionChanged();

    // =====================================================================
    // === MODULE COMMANDES ================================================
    // =====================================================================
    // 💡 Étudiant(e) responsable du module Commandes écrit ici ses slots
    // ---- Page Commandes (slots reliés automatiquement aux widgets du .ui) ----
    void on_btnAjouterCommande_clicked();        // « + Ajouter » : ouvre le formulaire
    void on_btnEnregistrerCommande_clicked();    // ajout ou modification selon le mode
    void on_btnAnnulerCommande_clicked();        // ferme le formulaire
    void on_btnExporterCommande_clicked();       // export PDF des détails
    void on_btnStatsCommande_clicked();          // ouvre le panneau des statistiques
    void on_btnFermerStatsCommande_clicked();
    void on_btnFermerDetailsCommande_clicked();

    // ---- MÉTIER AVANCÉ : prédiction (k plus proches voisins + régression logistique) ----
    void on_btnPredictionCommande_clicked();
    void on_btnFermerPredictionCommande_clicked();
    void on_btnActualiserPredictionCommande_clicked();
    // ---- Ligne de commande : le produit choisi fixe le prix unitaire ----
    void on_cmbProduitCommande_currentIndexChanged(int index);
    // L'indicateur de risque suit la saisie du formulaire
    void on_txtFournisseurCommande_textChanged(const QString &texte);
    void on_txtQuantiteCommande_textChanged(const QString &texte);
    void on_dateCmdCommande_dateChanged(const QDate &date);
    void on_dateLivCommande_dateChanged(const QDate &date);    // ferme le panneau des statistiques
    void on_btnExporterStatsCommande_clicked();  // export PDF des statistiques (figures comprises)
    void on_tableCommande_clicked(const QModelIndex &index);   // Read : détails de la commande cliquée
    void on_txtRechercheCommande_textChanged(const QString &texte);        // métier : recherche par ID
    void on_cmbStatutCommande_currentIndexChanged(int index);              // métier : filtre de statut
    void on_cmbTriCommande_currentIndexChanged(int index);                 // métier : tri

    // =====================================================================
        // === MODULE FOURNISSEURS =============================================
    void on_txtRechercheFournisseur_textChanged(const QString &texte);
    void on_cmbFiltreTypeFournisseur_currentIndexChanged(int index);
    void on_cmbTriFournisseur_currentIndexChanged(int index);
    void on_btnAjouterFournisseur_clicked();
    void on_btnEnregistrerFournisseur_clicked();
    void on_btnAnnulerFournisseur_clicked();
    void on_btnEvalFournisseur_clicked();
    void on_spinNoteFournisseur_valueChanged(double val);
    void on_btnEnregistrerEval_clicked();
    void on_btnAnnulerEval_clicked();
    void on_btnLeaderboardFournisseur_clicked();
    void on_btnFermerLeaderboard_clicked();
    void on_btnGererTypesFournisseur_clicked();
    void on_btnAjouterType_clicked();
    void on_btnFermerTypes_clicked();
    void on_btnExporterFournisseur_clicked();
    void on_tableFournisseur_clicked(const QModelIndex &index);
    void on_btnFermerDetailsFournisseur_clicked();
    void on_btnArduinoFournisseur_clicked();
    void on_btnFermerArduinoFournisseur_clicked();
    void on_btnConnecterArduino_clicked();
    void on_btnTestLedBleue_clicked();
    void on_btnTestLedRouge_clicked();
    void on_btnModeAutoArduino_clicked();
    // =====================================================================
    // 💡 Étudiant(e) responsable du module Fournisseurs écrit ici ses slots

    // =====================================================================
    // === MODULE EMPLOYES =================================================
    // =====================================================================
    // 💡 Étudiant(e) responsable du module Employés écrit ici ses slots

private:
    Ui::GPetManager *ui;

    // =====================================================================
    // === MODULE STOCK : attributs et méthodes privées ====================
    // =====================================================================
    // 💡 Module Stock (Chahed Matoussi)
    Produit Ptmp;                    // objet temporaire pour appeler les méthodes du modèle (seule classe du module)

    int idEnEdition = -1;            // produit chargé dans le formulaire (-1 = ajout)
    QList<SuggestionIA> suggestionsIA;
    QString besoinIA;
    bool echecEnvoiAuto = false;     // évite de renvoyer en boucle après un échec
    bool iaEnCours = false;          // une seule demande à l'IA à la fois
    QMap<int, QString> fournisseurs; // IDPRODUIT -> fournisseur (via la catégorie du produit)

    QList<QPushButton*> boutonsNav;
    QLabel *badgeNotif = nullptr;
    QPointer<QFrame> toast;
    QTimer *timerToast = nullptr;
    QTimer *timerSurveillance = nullptr;
    // Graphique dessiné (QPainter) dans un QLabel
    QLabel *graphCategories = nullptr;
    QList<double> categoriesNombres;

    // ---- Arduino (atelier 4) : un seul objet partagé par tous les modules ----
    Arduino A;
    QByteArray bufferArduino;
    void envoyerArduino(const QString &message);       // OUTPUT : Qt -> Arduino
    void traiterArduinoStock(const QString &trame);    // demi-scénario Stock (clavier)
    void traiterArduinoRdv(const QString &trame);      // demi-scénario Rendez-vous (bouton)
    void armerArduinoRdv();                            // bouton actif seulement si un RDV est ouvert

    // Configuration
    void configurerNavigation();
    void configurerTableau();
    void configurerFormulaire();
    void configurerPageAlertes();
    void configurerGraphiques();
    void chargerParametres();
    void chargerFournisseurs();

    // Affichage page Stock
    void decorerTableau();
    void mettreAJourCartes();
    void mettreAJourAlertes();
    void mettreAJourGraphiques();
    void dessinerGraphiques();
    void genererFicheCommande();

    // Formulaire / CRUD
    bool lireFormulaire(Produit &p, bool nouveau);
    void chargerDansFormulaire(int id);
    void viderFormulaire();
    void mettreAJourModeFormulaire();
    void mettreAJourStatutFormulaire();
    void supprimerProduit(int id);
    void sortieDeStock(int id);
    int idSelectionne() const;

    // Métier 1
    void verifierStock(bool automatique);
    bool envoyerAlerte(const QList<Produit> &produits, bool automatique);
    void afficherSousSeuil();
    void afficherHistorique();
    ConfigEmail lireConfigEmail() const;

    // Métier 2
    void demanderAlternatives(const QString &besoin, const QString &categorie, int idExclu);
    void afficherSuggestionsIA(const QList<SuggestionIA> &suggestions, const QString &conseil,
                               bool viaIA, const QString &avertissement);

    // Outils d'affichage
    void afficherToast(const QString &nomIcone, const QString &titre, const QString &message,
                       const QString &couleur, const QString &texteBouton = QString(),
                       std::function<void()> action = nullptr);
    QWidget *creerBadge(const QString &texte, const QString &fond, const QString &couleur);
    QWidget *creerActions(int id);
    QPushButton *creerBoutonIcone(const QString &icone, const QString &infobulle);
    static void couleursCategorie(const QString &categorie, QString &fond, QString &couleur);
    static QString couleurStatut(const QString &statutBD);
    QIcon iconeCategorie(const QString &categorie) const;
    static QIcon icone(const QString &nom);
    void preparerTableau(QAbstractItemView *vue);
    void ajusterHauteur(QAbstractItemView *vue, int lignes, int hauteurLigne = 42);

    // =====================================================================
    // === MODULE ANIMAUX : attributs et méthodes privées ==================
    // =====================================================================
    // 💡 Module Animaux
    QVector<Animal> m_animals;
    QString m_editId;
    QString m_photoPath;

    // ---- navigation interne à la page (Liste / Statistiques) ----
    QStackedWidget *m_pages = nullptr;
    QPushButton *m_tabList = nullptr;
    QPushButton *m_tabStats = nullptr;
    QPushButton *m_btnAlertes = nullptr;
    QScrollArea *m_listScroll = nullptr;

    // ---- liste ----
    QTableWidget *m_table = nullptr;
    QLineEdit *m_search = nullptr;
    QComboBox *m_filterEspece = nullptr;
    QComboBox *m_filterStatut = nullptr;
    QPushButton *m_btnReset = nullptr;
    QLabel *m_count = nullptr;

    // ---- statistiques ----
    QLabel *m_kpiTotal = nullptr;   QLabel *m_kpiTotalSub = nullptr;
    QLabel *m_kpiAge = nullptr;     QLabel *m_kpiAgeSub = nullptr;
    QLabel *m_kpiAlert = nullptr;   QLabel *m_kpiAlertSub = nullptr;
    QLabel *m_kpiSex = nullptr;     QLabel *m_kpiSexSub = nullptr;
    QLabel *m_chartTitle = nullptr;
    QStackedWidget *m_chartStack = nullptr;
    DonutChart *m_donut = nullptr;
    LineChart *m_line = nullptr;
    GaugeWidget *m_gauge = nullptr;
    QLabel *m_gaugeCaption = nullptr;
    QLabel *m_insights = nullptr;
    QLineEdit *m_aiInput = nullptr;
    QPushButton *m_aiBtn = nullptr;          // bouton « Demander » de PetAI Ask (désactivé pendant l'appel IA)
    QLabel *m_aiResponseLbl = nullptr;

    // ---- panneau détail (fiche animal) ----
    QLabel *m_dPhoto = nullptr;
    QLabel *m_dNom = nullptr;
    QLabel *m_dStatut = nullptr;
    QLabel *m_dId = nullptr;
    QLabel *m_dEspece = nullptr;
    QLabel *m_dRace = nullptr;
    QLabel *m_dSexe = nullptr;
    QLabel *m_dNaiss = nullptr;
    QLabel *m_dPoids = nullptr;
    QLabel *m_dAge = nullptr;
    QLabel *m_dDesc = nullptr;
    QLabel *m_dScore = nullptr;              // score de santé intelligent
    QLabel *m_dTemp = nullptr;               // dernière température mesurée (fiche animal)

    // ---- formulaire ----
    QFrame *m_form = nullptr;
    QLabel *m_formTitle = nullptr;
    QLabel *m_formPhoto = nullptr;
    QLineEdit *m_fNom = nullptr;
    QLineEdit *m_fRace = nullptr;
    QComboBox *m_fEspece = nullptr;
    QComboBox *m_fSexe = nullptr;
    QComboBox *m_fStatut = nullptr;
    QDateEdit *m_fDate = nullptr;
    QDoubleSpinBox *m_fPoids = nullptr;
    QTextEdit *m_fDesc = nullptr;
    QPushButton *m_btnSave = nullptr;

    // Page Animaux : construction de l'interface
    void configurerPageAnimaux();
    QWidget *buildCenter();
    QWidget *buildListPage();
    QWidget *buildStatsPage();
    QWidget *buildStatsPanel();
    QWidget *buildDetail();
    QWidget *buildForm();
    QWidget *buildAIAskWidget();
    ClickableFrame *buildKpiCard(const QString &title, const QString &icon, const QString &color,
                                 QLabel *&valLbl, QLabel *&subLbl);
    void applyStyleAnimaux();
    void showPage(int index);                  // 0 = liste, 1 = statistiques

    // ---- Arduino (module Animaux) : trames  TEMP;temp;hum  /  TEMP;ERR ----
    QPointer<TemperatureDialog> m_dlgTemp;      // fenêtre Température ouverte (nullptr sinon)
    void traiterArduinoTemp(const QString &trame);

    // Page Animaux : données / logique
    void chargerAnimaux();                     // lit la base Oracle -> m_animals
    void refreshTable();
    void showDetail(int index);
    void clearDetail();
    int  indexOf(const QString &id) const;
    int  currentIndex() const;
    int  requireSelection();
    QVector<Insight> buildInsights() const;

    static bool    estEnBonneSante(const Animal &a);
    static QString ageText(const QDate &d);
    static QPixmap avatar(const Animal &a, int size);
    static QLabel *badgeAnimal(const QString &text, const QString &bg, const QString &fg);
    static QWidget *wrapAnimal(QWidget *w, Qt::Alignment al = Qt::AlignLeft | Qt::AlignVCenter);

    // =====================================================================
    // === MODULE RENDEZ-VOUS : attributs et méthodes privées ==============
    // =====================================================================
    // 💡 Module Rendez-vous
    enum class ModeFormulaireRdv { Ajout, Modification };

    Rendezvous r;                    // instance du modèle : r.ajouter(), r.afficher(), r.modifier(), r.supprimer(id)
    Rendezvous m_detailsRdv;         // rendez-vous affiché dans « Détails du rendez-vous »
    ModeFormulaireRdv m_modeRdv = ModeFormulaireRdv::Ajout;
    int m_idEnCoursRdv = 0;          // rendez-vous en cours de modification
    QAbstractItemModel *m_modeleRdv = nullptr;
    StatistiquesRendezvous m_statsRdv;           // dernier calcul, réutilisé par l'export PDF
    // Figures du panneau « Statistiques des rendez-vous »
    BarresRdv *m_barresJoursRdv = nullptr;       // jours les plus demandés
    BarresRdv *m_barresHeuresRdv = nullptr;      // heures les plus demandées
    CamembertRdv *m_camembertRdv = nullptr;      // répartition par motif

    // Page Rendez-vous
    void configurerPageRendezVous();
    void rafraichirRdv();                        // recharge le tableau
    void remplirListeEmployesRdv();              // liste déroulante « Employé » du formulaire
    void afficherStatistiquesRdv();              // métier : remplit le panneau des statistiques
    void exporterStatistiquesRdv();              // export PDF (figures comprises)
    void viderFormulaireRdv();
    void fermerFormulaireRdv();
    void ouvrirEditionRdv(int id);
    void afficherDetailsRdv(int id);
    void viderDetailsRdv();
    void actionSurLigneRdv(int ligne, int action);   // 0 : crayon (modifier), 1 : poubelle (supprimer)
    void supprimerRdv(int id);

    // ---- Métier avancé : calendrier dynamique ----
    void configurerCalendrierRdv();              // colonnes, en-têtes, glisser-déposer
    void afficherCalendrierRdv();                // remplit la grille du mois affiché
    void deplacerRdvVers(int idRdv, const QDate &nouvelleDate);   // dépôt sur une case
    void messageCalendrierRdv(const QString &texte, bool erreur = false);
    QDate dateDeLaCase(int ligne, int colonne) const;             // case -> jour du mois
    void survolerCaseCalendrierRdv(QTableWidgetItem *cible);      // case visée pendant le glissement

    int m_anneeCalendrierRdv = 0;                // mois affiché par le calendrier
    int m_moisCalendrierRdv = 0;
    // Glissement d'un rendez-vous : piloté à la souris, sans QDrag
    int m_rdvGlisseRdv = 0;                      // rendez-vous attrapé (0 = aucun)
    QDate m_dateGlisseRdv;                       // sa date de départ
    QPoint m_pressePosRdv;                       // où le bouton a été enfoncé
    bool m_glisseEnCoursRdv = false;             // le seuil de déplacement est franchi
    int m_ligneSurvoleeRdv = -1;                 // case actuellement visée
    int m_colonneSurvoleeRdv = -1;
    QBrush m_fondSurvoleRdv;                     // son fond d'origine, à restaurer

    // =====================================================================
    // === MODULE COMMANDES : attributs et méthodes privées ================
    // =====================================================================
    // 💡 Module Commandes
    enum class ModeFormulaire { Ajout, Modification };

    void afficherPredictionCommande();   // métier avancé : remplit le panneau de prédiction
    void majRisqueCommande();            // risque mis à jour pendant la saisie

    Commande c;                      // instance du modèle : c.ajouter(), c.afficher(), c.modifier(), c.supprimer(id)
    Commande m_details;              // commande affichée dans « Détails d'une commande »
    ModeFormulaire m_mode = ModeFormulaire::Ajout;
    int m_idEnCours = 0;             // commande en cours de modification
    QAbstractItemModel *m_modeleCommandes = nullptr;
    StatistiquesCommande m_statsCommandes;       // dernier calcul, réutilisé par l'export PDF
    // Figures du panneau « Statistiques des commandes »
    CamembertCommande *m_camembertCommande = nullptr;      // répartition par statut
    HistogrammeCommande *m_histoCommande = nullptr;        // fréquence : commandes par mois

    // Page Commandes
    void configurerPageCommandes();
    void rafraichirCommandes();                  // recharge le tableau
    void afficherStatistiquesCommandes();        // métier : remplit le panneau des statistiques
    void exporterStatistiquesCommandes();        // export PDF (figures comprises)
    void exporterCommandePdf(int id);            // export PDF d'une commande (bouton ou icône du tableau)
    void majArduinoCommandes();                  // Arduino : total des commandes livrées sur l'écran LCD
    void remplirListeEmployesCommande();         // liste déroulante « Employé » du formulaire
    void remplirListeProduitsCommande();         // liste « Produit » : catalogue du fournisseur
    void majPrixCommande();                      // affiche le prix d'achat du produit choisi
    void viderFormulaireCommande();
    void fermerFormulaireCommande();
    void ouvrirEditionCommande(int id);
    void afficherDetailsCommande(int id);
    void viderDetailsCommande();
    void actionSurLigneCommande(int ligne, int action);   // 0 : crayon (modifier), 1 : poubelle (supprimer)
    void supprimerCommande(int id);

    // =====================================================================
        // === MODULE FOURNISSEURS : attributs et méthodes privées =============
    Fournisseur Ftmp;
    QAbstractItemModel *m_modeleFournisseurs = nullptr;
    int m_idFournisseurEnEdition = -1;

    void configurerPageFournisseurs();
    void rafraichirFournisseurs();
    void rafraichirTypesFournisseurs();
    void fermerTousPanneauxFournisseurs();
    void ouvrirEditionFournisseur(int id);
    void supprimerFournisseur(int id);
    void actionSurLigneFournisseur(int ligne, int action);
    void afficherDetailsFournisseur(int id);
    void afficherLeaderboard();
    void afficherApercuEtoiles(double note);
    void preparerFormulaireEvaluation(int idFournisseur = -1);

    void *m_handleArduino = nullptr;
    QTimer *m_timerArduino = nullptr;
    QByteArray m_bufferArduino;
    bool m_livraisonEnCours = false;
    void actualiserPortsArduino();
    void lireDonneesArduino();
    void fermerPortArduino();
    void envoyerCommandeArduino(const QByteArray &cmd);
    void ajouterJournalArduino(const QString &message);
    // =====================================================================
    // 💡 Module Fournisseurs (ex. objet temporaire de sa classe métier)

    // =====================================================================
    // === MODULE EMPLOYES : attributs et méthodes privées =================
    // =====================================================================
    // 💡 Module Employés (ex. objet temporaire de sa classe métier)
};

#endif // GPETMANAGER_H
