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
// TEMPÉRATURE : simulation + historique Oracle + alerte email
// =====================================================================
// plage de température normale d'une espèce (°C)
struct PlageTemp { double min = 0, max = 0; };

// Mesure de température (en mémoire pendant la séance) + métier : plus aucune table dédiée
struct MesureTemp
{
    double    valeur = 0;                                 // en °C
    QDateTime date;
    QString   etat   = QStringLiteral("Normale");         // "Normale" | "Fievre" | "Hypothermie" (sans accent : valeur stockée en base)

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
class TemperatureDialog : public QDialog
{
    Q_OBJECT
public:
    explicit TemperatureDialog(const Animal &animal, QWidget *parent = nullptr);
    void done(int r) override;
    Animal animal() const { return m_animal; }      // animal mis à jour (dernière température...)
private:
    void demarrerArreter();
    void arreter();
    void majEtatBoutons();
    void nouvelleMesure(double brute);
    void tickSimulation();
    void basculerFievre();
    void actualiserHistorique();
    void viderHistorique();
    void envoyerTest();
    void envoyerAlerte(double t, const QString &etat);

    Animal    m_animal;
    PlageTemp m_plage;
    QTimer *m_simTimer = nullptr;
    bool   m_actif = false;
    bool   m_fievreSimulee = false;
    double m_simValeur = 0;
    int    m_consecutifs = 0;
    QDateTime m_dernierSave, m_dernierMail;
    QVector<MesureTemp> m_session;       // mesures de la séance (en mémoire)

    QLabel *m_valeur = nullptr, *m_badge = nullptr, *m_verdict = nullptr, *m_conn = nullptr;
    QLabel *m_resume = nullptr, *m_mailStatus = nullptr, *m_tendance = nullptr;
    TempChart *m_chart = nullptr;
    QPushButton *m_btnStart = nullptr, *m_btnFievre = nullptr;
    QCheckBox *m_chkSave = nullptr, *m_chkMail = nullptr;
    QSpinBox *m_spinSave = nullptr, *m_spinDelai = nullptr;
    QLineEdit *m_email = nullptr;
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
