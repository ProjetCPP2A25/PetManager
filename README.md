# Pet_manager

Application C++/Qt de gestion vétérinaire (équipe PetTech – ESPRIT).

Modules :

- Gestion du stock (Chahed Matoussi)
- Gestion des animaux (CRUD Oracle + statistiques)
- Gestion des commandes
- Gestion des rendez-vous

## Module Gestion de stock

Architecture Modèle-Vue (atelier 3) :

| Couche  | Fichiers | Rôle |
|---------|----------|------|
| Connexion | `connection.h`, `connection.cpp` | Une seule connexion Oracle (patron Singleton, atelier 2) |
| Modèle  | `produit.h`, `produit.cpp` | **Seule classe du module** : entité Produit (table STOCK) avec le CRUD, les métiers basiques (recherche, tri, fiche Excel, statistiques) et les métiers innovants (alerte e-mail, alternatives IA). Requêtes toutes préparées |
| Vue     | `gpetmanager.ui`, `gpetmanager.h`, `gpetmanager.cpp` | Interface, affichage, graphiques, interactions |

Scripts : `sql/base_commune_petmanager.sql` (base commune) et `sql/donnees_test.sql`. Guide complet de test : `GUIDE_VALIDATION.md`.

## Module Animaux

Intégré dans la page « Animaux » du menu de gauche (`GPetManager`, section `MODULE ANIMAUX : initialisation`).
Fichiers du module : `animal.h/.cpp` (entité Animal, carnet de santé et score de santé : CRUD, contrôle de saisie, requêtes préparées, métiers, widgets de graphiques),
`mainwindow.h/.cpp/.ui` (interface).
La connexion Oracle est celle de `Connection` (ouverte dans `main()`), la seule classe de connexion du projet.

**Suivi santé stocké dans les attributs de la table ANIMAL** (aucune table supplémentaire) :

| Colonne | Rôle |
|---|---|
| `STATUT` | En bonne santé / Surveillance |
| `TEMPERATURE`, `ETATTEMP`, `DATETEMP` | dernière température mesurée, son état (Normale / Fievre / Hypothermie), sa date |
| `DATEVACCIN`, `DATERAPPELVACCIN` | dernier vaccin et date du prochain rappel |
| `DATEVERMIFUGE` | dernier vermifuge |
| `EMAILPROPRIO` | email du propriétaire (alertes et rappels) |

Contraintes CHECK : température entre 20 et 50, état valide, rappel ≥ date du vaccin.

Fonctionnalités :
- **Température (simulation)** : courbe en temps réel, détection fièvre / hypothermie selon l'espèce, prédiction de tendance, résumé de la séance,
  enregistrement de la dernière mesure dans ANIMAL, alerte email après 3 mesures anormales (envoi asynchrone).
- **Carnet de santé** : vaccin, rappel, vermifuge, email ; rappel envoyé par email.
- **Score de santé 0-100** avec l'explication de chaque point retiré.
- **Alertes** : température anormale, rappel de vaccin en retard ou proche, âge, poids, anniversaires.
- Email (facultatif) : l'expéditeur SMTP est défini par `SMTP_UTILISATEUR` / `SMTP_MOT_DE_PASSE` dans `animal.cpp` ; cocher « OpenSSL Toolkit » dans Qt Maintenance Tool.

Pour la soutenance : CRUD sur ANIMAL (`ajouter`, `afficher`, `modifier`, `supprimer`) + UPDATE ciblés `modifierTemperature` et `modifierSante` ;
contrôles de saisie `controleSaisie`, `controleSante`, `MesureTemp::controleSaisie` ; métiers `MesureTemp::evaluer / resumer / tendance`,
`ScoreSante::calculer`, `Animal::alertes`.

L'ancien module Animaux (arbre généalogique, consanguinité, colonnes `IDPERE` / `IDMERE`) a été retiré.

## Base de données : une seule connexion

- `connection.cpp` est LA seule connexion Oracle (Singleton) : source ODBC « PetManager », utilisateur `petmanager`, mot de passe `0000`.
  Animaux, Rendez-vous, Commandes et Stock utilisent tous `Connection`.
  Les 8 tables doivent appartenir à l'utilisateur Oracle `petmanager` (schéma PETMANAGER).
- `sql/base_commune_petmanager.sql` : les 8 tables de l'équipe ; la table ANIMAL y contient le statut et les attributs de suivi santé.
- Base **déjà créée** : `sql/ajouts_modules.sql` (relançable) ajoute les colonnes manquantes (ANIMAL : statut et suivi santé ;
  COMMANDE : QUANTITE ; IDEMPLOYE nullable dans COMMANDE et RENDEZVOUS) et retire les restes de l'ancien module Animaux.
- Ordre : base_commune -> (ajouts_modules si la base existait déjà) -> données de test
  (`donnees_animaux.sql`, `donnees_test.sql`, `donnees_rdv_commande.sql`).
- Si une lecture échoue, l'interface affiche l'erreur Oracle au lieu d'un tableau vide.
