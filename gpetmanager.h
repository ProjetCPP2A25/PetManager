#ifndef GPETMANAGER_H
#define GPETMANAGER_H

#include <QMainWindow>
#include <QBrush>
#include <QDate>
#include <QIcon>
#include <QList>
#include <QPoint>
#include <QAbstractItemModel>

#include "commande.h"
#include "arduino.h"             // Arduino (atelier 4) : liaison serie

class QComboBox;
class QDateEdit;
class QLineEdit;
class QTableWidget;
class QTableWidgetItem;

QT_BEGIN_NAMESPACE
namespace Ui { class GPetManager; }
QT_END_NAMESPACE

// =====================================================================
//  VUE du module : affiche les donnees et gere les interactions.
//  Aucune requete SQL ici : tout passe par la classe metier.
// =====================================================================
class GPetManager : public QMainWindow
{
    Q_OBJECT

public:
    explicit GPetManager(QWidget *parent = nullptr);
    ~GPetManager();

private slots:
    // ---- Arduino (atelier 4) : reception des donnees de la carte ----
    void lireArduino();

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


private:
    Ui::GPetManager *ui;

    // ---- Arduino (atelier 4) ----
    Arduino A;
    QByteArray bufferArduino;
    void envoyerArduino(const QString &message);       // OUTPUT : Qt -> Arduino

    // ---- Outils communs a la fenetre ----
    void configurerNavigation();
    static QIcon icone(const QString &nom);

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
};

#endif // GPETMANAGER_H
