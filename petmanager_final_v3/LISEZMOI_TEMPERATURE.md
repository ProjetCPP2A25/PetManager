# Pet Manager – Gestion des animaux (sans Arduino, sans table supplémentaire)

Tout le suivi santé est stocké comme **attributs de la table ANIMAL** (pas de nouvelle table, pas de séquence).

## Attributs ajoutés à ANIMAL
| Colonne | Rôle |
|---|---|
| TEMPERATURE, ETATTEMP, DATETEMP | dernière température mesurée, son état (Normale / Fievre / Hypothermie), sa date |
| DATEVACCIN, DATERAPPELVACCIN | dernier vaccin et date du prochain rappel |
| DATEVERMIFUGE | dernier vermifuge |
| EMAILPROPRIO | email du propriétaire (alertes et rappels) |

Contraintes CHECK : température entre 20 et 50, état valide, rappel ≥ date du vaccin.

## Mise en route
- **Base neuve ou équipe qui accepte de repartir de zéro** : exécuter uniquement `sql/base_commune_petmanager.sql` (déjà corrigé : colonnes + données de démo).
- **Base déjà remplie** : exécuter `sql/migration_attributs_animal.sql` (ajoute les colonnes, supprime les anciennes tables TEMPERATURE_ANIMAL / CARNET_SANTE / EMAIL_LOG si elles existent).
- Qt Creator : ouvrir `PetManager.pro`, Ctrl+B puis Ctrl+R.
- Email (facultatif) : renseigner `SMTP_UTILISATEUR` et `SMTP_MOT_DE_PASSE` dans `animal.cpp` (Gmail : mot de passe d'application) ; cocher « OpenSSL Toolkit » dans Qt Maintenance Tool.

## Fonctionnalités
- **Température (simulation)** : courbe temps réel, détection fièvre / hypothermie selon l'espèce, bouton « Simuler une fièvre », prédiction de tendance, résumé de la séance, enregistrement de la dernière mesure dans ANIMAL, alerte email après 3 mesures anormales (envoi asynchrone).
- **Carnet de santé** : vaccin, rappel, vermifuge, email ; rappel envoyé par email.
- **Score de santé intelligent 0-100** avec explication de chaque point retiré.
- **Alertes** : température anormale, rappel de vaccin en retard ou proche, âge, poids, anniversaires.

## Pour la soutenance
CRUD sur ANIMAL : `ajouter`, `afficher`, `modifier`, `supprimer` + UPDATE ciblés `modifierTemperature`, `modifierSante`. Contrôles de saisie : `controleSaisie`, `controleSante`, `MesureTemp::controleSaisie`. Métiers : `MesureTemp::evaluer / resumer / tendance`, `ScoreSante::calculer`, `Animal::alertes`.
