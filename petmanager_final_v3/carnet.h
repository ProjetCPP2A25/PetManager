#pragma once
// =====================================================================
//  CARNET DE SANTÉ + SCORE DE SANTÉ INTELLIGENT + RAPPEL PAR EMAIL
//  Les données sont des ATTRIBUTS de la table ANIMAL (aucune table en plus).
// =====================================================================
#include "animal.h"
#include <QColor>
#include <QStringList>

class QLabel;
class QLineEdit;
class QDateEdit;
class QCheckBox;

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
