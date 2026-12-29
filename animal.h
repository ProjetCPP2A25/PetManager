#pragma once
#include <QString>
#include <QDate>
#include <QVector>
#include <QPair>
#include <QColor>
#include <QFrame>
#include <QPixmap>
#include <QWidget>
#include <QDialog>
#include <QHash>
#include <QSet>
#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <functional>

class QVariantAnimation;
class QSqlQuery;
class QLabel;
class QTimer;
class QComboBox;
class QCheckBox;
class QSpinBox;
class QDoubleSpinBox;
class QLineEdit;
class QPushButton;
class QTableWidget;

// utilitaires partagés avec carnet.cpp (messages d'erreur Oracle lisibles)
QString erreurSql(const QSqlQuery &q);
void    effacerErreurSql();

// une alerte affichée dans la fenêtre « 🔔 Alertes »
struct AlerteAnimal {
    QString idAnimal, nom;
    QString type;       // "age" | "poids" | "anniv"
    QString niveau;     // "warn" (à surveiller) | "info"
    QString texte;
    int     tri = 0;    // ordre d'affichage dans le groupe (ex: jour de l'anniversaire)
};

// Entité « Animal » : attributs + CRUD (toutes les requêtes SQL sont ICI, jamais derrière un bouton)
class Animal
{
public:
    // --- attributs (même noms qu'avant : le reste de l'interface ne change pas)
    QString id, nom, espece, race, sexe, statut, description, photo;
    QDate   naissance;
    double  poids = 0;

    // --- suivi santé (colonnes de la table ANIMAL : aucune table supplémentaire)
    bool      aTemperature = false;     // une température a-t-elle été mesurée ?
    double    temperature  = 0;         // dernière température mesurée (°C)
    QString   etatTemp;                 // "Normale" | "Fievre" | "Hypothermie"
    QDateTime dateTemp;                 // date de cette mesure
    QDate     dateVaccin, rappelVaccin, dateVermifuge;
    QString   emailProprio;             // email pour les alertes et les rappels

    Animal() = default;

    // --- CONTRÔLE DE SAISIE (retourne "" si OK, sinon le message d'erreur)
    QString controleSaisie() const;

    // --- CRUD
    bool ajouter();                          // CREATE  : remplit aussi this->id
    bool modifier() const;                   // UPDATE
    static bool supprimer(const QString &id);// DELETE

    // --- UPDATE ciblés sur les attributs de suivi santé
    bool    modifierTemperature(double t, const QString &etat);   // met à jour TEMPERATURE / ETATTEMP / DATETEMP
    QString controleSante() const;                                // contrôle de saisie du carnet ("" si OK)
    bool    modifierSante() const;                                // UPDATE vaccin / rappel / vermifuge / email
    static QVector<Animal> afficher();       // READ    : tous les animaux

    // --- métiers (requêtes SQL d'agrégation)
    static QVector<QPair<QString,int>> statParEspece();   // nb d'animaux par espèce
    static int nombreSurveillance();                      // nb d'animaux sous surveillance
    // poids moyen des adultes (>= 12 mois) par espèce + race : { "CHIEN|LABRADOR" -> (moyenne, effectif) }
    static QHash<QString, QPair<double,int>> poidsMoyenParRace();

    // --- catégorie d'âge (selon l'espèce) et alertes
    int     ageMois() const;
    QString categorieAge() const;                         // Chiot/Chaton/Lapereau, Adulte, Senior
    static QVector<AlerteAnimal> alertes(const QVector<Animal> &tous);  // âge, poids, anniversaires

    // --- assistant « PetAI Ask » : question libre sur les animaux (API Google Gemini)
    struct ReponseIA {
        QString texte;              // réponse en HTML simple (déjà échappé)
        bool    viaIA = false;      // true : réponse de Gemini ; false : moteur local
        QString avertissement;      // raison du repli sur le moteur local (clé absente, réseau, quota...)
    };
    static ReponseIA questionnerIA(const QString &question, const QVector<Animal> &tous);
    static QString   reponseLocale(const QString &question, const QVector<Animal> &tous);   // moteur local (mots-clés)
    static QString   construirePromptIA(const QString &question, const QVector<Animal> &tous);

    static QString derniereErreur();         // dernier message d'erreur SQL
};

// ------------------------------------------------------------------ fenêtre « 🔔 Alertes »
class AlertesDialog : public QDialog
{
    Q_OBJECT
public:
    AlertesDialog(const QVector<AlerteAnimal> &alertes, QWidget *parent = nullptr);
};

// =====================================================================
// TEMPÉRATURE : simulation du capteur + mise à jour de la table ANIMAL (Oracle)
// =====================================================================
// plage de température normale d'une espèce (°C)
struct PlageTemp { double min = 0, max = 0; };

// Mesure de température (en mémoire pendant la séance) + métier : plus aucune table dédiée
struct MesureTemp
{
    double    valeur = 0;                                 // en °C
    QDateTime date;
    QString   etat   = QStringLiteral("Normale");         // "Normale" | "Fievre" | "Hypothermie" (sans accent : valeur stockée en base)
    QString   source = QStringLiteral("Simulation");     // "Simulation"

    struct Resume { int nb = 0; double min = 0, max = 0, moyenne = 0; int anormales = 0; };

    static PlageTemp plage(const QString &espece);                  // plage normale de l'espèce
    static QString   evaluer(const QString &espece, double t);      // -> "Normale" | "Fievre" | "Hypothermie"
    static QString   libelleEtat(const QString &etat);              // "Fièvre", "Hypothermie", "Normale"
    static QColor    couleurEtat(const QString &etat);
    static QString   conseil(const QString &espece, double t);      // phrase d'aide (pas un diagnostic)
    static QString   controleSaisie(double valeur);                 // "" si OK
    static Resume    resumer(const QVector<MesureTemp> &v);         // min / max / moyenne / nb d'anomalies
    // prédiction : la température monte/descend-elle vers la limite ? ("" si rien à signaler)
    static QString   tendance(const QString &espece, const QVector<MesureTemp> &v);
};

// ------------------------------------------------------------------ envoi d'email (client SMTP minimal, SSL port 465)
class EmailSender
{
public:
    // retourne true si le serveur a accepté le message ; sinon *erreur contient la raison
    static bool envoyer(const QString &destinataire, const QString &sujet,
                        const QString &corpsHtml, QString *erreur);
    // même chose dans un thread : l'interface ne se fige plus. "fin(ok, erreur)" est rappelée dans le thread de l'interface.
    static void envoyerAsync(QObject *contexte, const QString &destinataire, const QString &sujet,
                             const QString &corpsHtml, std::function<void(bool, QString)> fin);
};

// ------------------------------------------------------------------ courbe de température en direct
class TempChart : public QWidget
{
    Q_OBJECT
public:
    explicit TempChart(QWidget *parent = nullptr);
    void setPlage(const PlageTemp &p);
    void ajouter(double t);
    void effacer();
    QSize sizeHint() const override { return QSize(520, 230); }
    QSize minimumSizeHint() const override { return QSize(340, 190); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    static constexpr int MAX_POINTS = 60;
    QVector<double> m_vals;
    PlageTemp       m_plage;
};

// ------------------------------------------------------------------ fenêtre « Température »
// Le capteur est simulé (bouton « Simuler une fièvre »). Chaque mesure est évaluée selon l'espèce, puis les attributs
// TEMPERATURE / ETATTEMP / DATETEMP de l'animal sont mis à jour dans la table ANIMAL.
class TemperatureDialog : public QDialog
{
    Q_OBJECT
public:
    explicit TemperatureDialog(const Animal &animal, QWidget *parent = nullptr);
    void done(int r) override;
    Animal animal() const { return m_animal; }      // animal mis à jour (dernière température...)

    // ---- Capteur réel (Arduino + DHT11) : appelé par GPetManager::traiterArduinoTemp() ----
    void setArduinoDisponible(bool dispo, const QString &port);   // la carte est-elle connectée ?
    void recevoirArduino(double temp, double hum);                // trame  TEMP;temp;hum  (valeur brute)
    void arduinoErreur();                                         // trame  TEMP;ERR (capteur illisible)
signals:
    void envoyerArduino(const QString &message);                  // Qt -> carte (ex. "TEMP;ETAT;FIEVRE" : pilote les LED)
private:
    void basculerArduino();
    void demarrerArreter();
    void arreter();
    void majEtatBoutons();
    void nouvelleMesure(double brute);
    void tickSimulation();
    void basculerFievre();
    void actualiserHistorique();
    void viderHistorique();

    Animal    m_animal;
    PlageTemp m_plage;
    QTimer *m_simTimer = nullptr;
    bool   m_actif = false;
    bool   m_fievreSimulee = false;
    double m_simValeur = 0;
    int    m_consecutifs = 0;
    QDateTime m_dernierSave;
    QString   m_dernierEtatSauve;
    QVector<MesureTemp> m_session;       // mesures de la séance (en mémoire)
    bool    m_arduino = false;           // true : les mesures viennent de la carte (plus de simulation)
    bool    m_arduinoDispo = false;
    QString m_portArduino;
    QPushButton *m_btnArduino = nullptr;

    QLabel *m_valeur = nullptr, *m_badge = nullptr, *m_verdict = nullptr, *m_conn = nullptr;
    QLabel *m_resume = nullptr, *m_saveStatus = nullptr, *m_tendance = nullptr;
    TempChart *m_chart = nullptr;
    QPushButton *m_btnStart = nullptr, *m_btnFievre = nullptr;
    QCheckBox *m_chkSave = nullptr;
    QSpinBox *m_spinSave = nullptr;
    QTableWidget *m_table = nullptr;
};

// =====================================================================
// GRAPHIQUES (anciennement charts.h) : widgets de statistiques
// =====================================================================
// ------------------------------------------------------------------ données
struct ChartSlice {
    QString key;        // valeur technique renvoyée au clic (ex: "Chien")
    QString label;      // texte affiché (ex: "Chiens")
    double  value = 0;
    QColor  color;
};

struct ChartPoint {
    QString label;      // abscisse (ex: "2024")
    double  value = 0;
};

// ------------------------------------------------------------------ carte cliquable (KPI)
class ClickableFrame : public QFrame
{
    Q_OBJECT
public:
    explicit ClickableFrame(QWidget *parent = nullptr);
signals:
    void clicked();
protected:
    void mouseReleaseEvent(QMouseEvent *e) override;
};

// ------------------------------------------------------------------ graphique en cercle (donut)
class DonutChart : public QWidget
{
    Q_OBJECT
public:
    explicit DonutChart(QWidget *parent = nullptr);
    void setData(const QVector<ChartSlice> &slices, const QString &centerCaption);
    QPixmap snapshot(const QSize &size) const;     // image haute définition (pour le PDF)
    QSize sizeHint() const override { return QSize(460, 250); }
    QSize minimumSizeHint() const override { return QSize(340, 220); }
signals:
    void sliceClicked(const QString &key);
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void showEvent(QShowEvent *) override;
private:
    void   paintChart(QPainter &p, const QRectF &r, int hover, double progress) const;
    QRectF pieRect(const QRectF &r) const;
    QRectF legendRow(int i, const QRectF &r) const;
    int    sliceAt(const QPointF &pos) const;
    double total() const;

    QVector<ChartSlice> m_slices;
    QString m_caption;
    int     m_hover = -1;
    double  m_progress = 1.0;
    QVariantAnimation *m_anim = nullptr;
};

// ------------------------------------------------------------------ courbe
class LineChart : public QWidget
{
    Q_OBJECT
public:
    explicit LineChart(QWidget *parent = nullptr);
    void setData(const QVector<ChartPoint> &pts);
    QPixmap snapshot(const QSize &size) const;
    QSize sizeHint() const override { return QSize(460, 250); }
    QSize minimumSizeHint() const override { return QSize(340, 220); }
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
private:
    void    paintChart(QPainter &p, const QRectF &r, int hover) const;
    QRectF  plotRect(const QRectF &r) const;
    QPointF pointPos(const QRectF &plot, int i, double maxV) const;
    double  maxAxis(int &ticks) const;
    int     pointAt(const QPointF &pos) const;

    QVector<ChartPoint> m_pts;
    int m_hover = -1;
};

// ------------------------------------------------------------------ jauge (score)
class GaugeWidget : public QWidget
{
    Q_OBJECT
public:
    explicit GaugeWidget(QWidget *parent = nullptr);
    void setValue(int pct, bool valid = true);
    QSize sizeHint() const override { return QSize(260, 170); }
    QSize minimumSizeHint() const override { return QSize(200, 140); }
protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;
private:
    int    m_value = 0;
    bool   m_valid = false;
    double m_progress = 1.0;
    QVariantAnimation *m_anim = nullptr;
};

// =====================================================================
//  CARNET DE SANTÉ + SCORE DE SANTÉ INTELLIGENT + RAPPEL PAR EMAIL
//  Les données sont des ATTRIBUTS de la table ANIMAL (aucune table en plus).
// =====================================================================

class QDateEdit;

// ------------------------------------------------------------------ score de santé intelligent (0-100)
struct ScoreSante
{
    int         score = 100;
    QString     niveau;                // "Bonne santé" | "À surveiller" | "Critique"
    QColor      couleur;
    QStringList raisons;               // explications lisibles (pourquoi ce score)

    // combine : température (24 h) + tendance + vaccin + vermifuge + statut + poids + âge
    // "tendance" = message de prédiction (MesureTemp::tendance), vide si rien à signaler
    static ScoreSante calculer(const Animal &a, const QString &tendance = QString());
};

// ------------------------------------------------------------------ fenêtre « Carnet de santé »
class CarnetDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CarnetDialog(const Animal &animal, QWidget *parent = nullptr);
    Animal animal() const { return m_animal; }
private:
    void actualiserScore();
    void enregistrer();
    void envoyerRappel();
    bool lireFormulaire();             // formulaire -> m_animal ; false si saisie invalide

    Animal m_animal;
    QLabel *m_score = nullptr, *m_niveau = nullptr, *m_raisons = nullptr, *m_info = nullptr;
    QCheckBox *m_chkVaccin = nullptr, *m_chkRappel = nullptr, *m_chkVermifuge = nullptr;
    QDateEdit *m_dVaccin = nullptr, *m_dRappel = nullptr, *m_dVermifuge = nullptr;
    QLineEdit *m_email = nullptr;
};

// ------------------------------------------------------------------ Ration intelligente (Smart Feeding)
// Besoin energetique journalier : RER = 70 x poids^0,75 (kcal), multiplie par un coefficient
// selon l'espece, le stade de vie (jeune / adulte / senior) et l'etat de l'animal (surveillance).
// Aucune table supplementaire : tout est calcule a partir des attributs de ANIMAL.
struct Ration
{
    QString     erreur;                 // non vide si le calcul est impossible (ex. poids absent)
    QString     categorie;              // Chiot/Chaton/Lapereau, Adulte, Senior
    double      poidsReference = 0;     // poids utilise pour le calcul (kg)
    double      rer = 0;                // besoin au repos (kcal)
    double      facteur = 1;            // coefficient de stade de vie
    double      coeffStatut = 1;        // 0,85 si l'animal est sous surveillance
    double      kcalJour = 0;           // besoin journalier final (kcal)
    int         repas = 2;              // nombre de repas par jour
    bool        refRaceConnue = false;  // moyenne de la race disponible (>= 3 adultes)
    double      moyenneRace = 0;        // poids moyen des adultes de la meme race (kg)
    double      ecartRace = 0;          // (poids - moyenne) / moyenne
    QStringList details;                // lignes de calcul (HTML)
    QStringList alertes;                // avertissements (HTML)

    bool valide() const { return erreur.isEmpty(); }
    int  grammesParJour(double kcalPour100g) const;
    int  grammesParRepas(double kcalPour100g) const;
    static double kcalAlimentDefaut(const QString &espece);   // kcal pour 100 g de croquettes / granules
    static Ration calculer(const Animal &a, const QHash<QString, QPair<double,int>> &moyennesParRace);
};

// Jauge coloree : repartition de la ration sur la journee + position du poids par rapport a la race
class JaugeRation : public QWidget
{
    Q_OBJECT
public:
    explicit JaugeRation(QWidget *parent = nullptr);
    void setData(int repas, int grammesParRepas, bool refConnue, double ecart);
    QSize sizeHint() const override { return QSize(480, 130); }
    QSize minimumSizeHint() const override { return QSize(340, 120); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    int    m_repas = 2;
    int    m_grammes = 0;
    bool   m_ref = false;
    double m_ecart = 0;
};

class RationDialog : public QDialog
{
    Q_OBJECT
public:
    explicit RationDialog(const Animal &animal, QWidget *parent = nullptr);
private:
    void actualiser();                 // recalcule l'affichage quand l'aliment change

    Animal   m_animal;
    Ration   m_ration;
    QDoubleSpinBox *m_kcal100 = nullptr;
    QLabel  *m_besoin = nullptr, *m_calcul = nullptr, *m_quantite = nullptr,
            *m_alertes = nullptr, *m_conseil = nullptr;
    JaugeRation *m_jauge = nullptr;
};
