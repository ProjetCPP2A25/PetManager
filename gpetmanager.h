#ifndef GPETMANAGER_H
#define GPETMANAGER_H

#include <QMainWindow>
#include <QBrush>
#include <QDate>
#include <QIcon>
#include <QList>
#include <QPoint>
#include <QAbstractItemModel>

#include "rendezvous.h"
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

protected:
    // metier avance : glisser-deposer des cases du calendrier
    bool eventFilter(QObject *objet, QEvent *evenement) override;

private slots:
    // ---- Arduino (atelier 4) : reception des donnees de la carte ----
    void lireArduino();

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


private:
    Ui::GPetManager *ui;

    // ---- Arduino (atelier 4) ----
    Arduino A;
    QByteArray bufferArduino;
    void envoyerArduino(const QString &message);       // OUTPUT : Qt -> Arduino
    void traiterArduinoRdv(const QString &trame);      // demi-scenario Rendez-vous (bouton)
    void armerArduinoRdv();                            // bouton actif seulement si un RDV est ouvert

    // ---- Outils communs a la fenetre ----
    void configurerNavigation();
    static QIcon icone(const QString &nom);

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

};

#endif // GPETMANAGER_H
