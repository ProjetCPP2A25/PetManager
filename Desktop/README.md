# Pet_manager

Application C++/Qt de gestion vétérinaire (équipe PetTech – ESPRIT), projet intégré.

Modules :

- Gestion du stock (Chahed Matoussi)
- Gestion des animaux (CRUD Oracle + statistiques + arbre généalogique)
- Gestion des commandes
- Gestion des rendez-vous
- Fournisseurs, Employés : pages réservées (modules à intégrer)

## Organisation du projet (guides d'intégration)

- **Un seul fichier d'interface** : `gpetmanager.ui` (classe `GPetManager`). Le `QStackedWidget` principal `SWModules`
  contient une page par module : `pageAccueil`, `pageAnimaux`, `pageRendezVous`, `pageStock` (+ `pageReappro`, alertes de
  réapprovisionnement, qui fait partie du module Stock), `pageCommandes`, `pageFournisseurs`, `pageEmployes`, `pageParametres`.
- **Une classe métier par module** : `produit.*` (Stock), `animal.*`, `commande.*`, `rendezvous.*`.
- **Une seule connexion Oracle** : `connexion.h/.cpp` (Singleton), ouverte dans `main()`. Source ODBC « PetManager »,
  utilisateur `petmanager`, mot de passe `0000`, identiques pour toute l'équipe.
- **`gpetmanager.h/.cpp` découpés en zones** : `CONSTRUCTEUR & DESTRUCTEUR`, `SLOTS GÉNÉRAUX (NAVIGATION ENTRE PAGES)`,
  `MODULE STOCK`, `MODULE ANIMAUX`, `MODULE RENDEZ-VOUS`, `MODULE COMMANDES`, `MODULE FOURNISSEURS`, `MODULE EMPLOYES`.
  Chaque étudiant ne modifie que la zone de son module.
- Slots reliés par la convention `on_<objet>_<signal>()` ; noms d'objets significatifs (suffixe `Stock`, `Rdv`, `Commande`...).
- Travail collaboratif : `git pull` avant de commencer, commits clairs, `git pull` puis `git push` (voir le guide).
  Le `.gitignore` exclut `build/`, `*.pro.user`, `.qtcreator/`, etc.

## Module Gestion de stock

Architecture Modèle-Vue (atelier 3) :

| Couche  | Fichiers | Rôle |
|---------|----------|------|
| Connexion | `connexion.h`, `connexion.cpp` | Une seule connexion Oracle (patron Singleton) |
| Modèle  | `produit.h`, `produit.cpp` | **Seule classe du module** : entité Produit (table STOCK) avec le CRUD, les métiers basiques (recherche, tri, fiche de commande Excel, statistiques) et les métiers innovants (alerte e-mail, alternatives IA). Requêtes toutes préparées |
| Vue     | zone `MODULE STOCK` de `gpetmanager.*`, pages `pageStock` et `pageReappro` du `.ui` | Interface, affichage, graphique par catégorie, interactions |

Particularités de la version finale :

- **Fournisseur d'un produit** : retrouvé par la catégorie (`FOURNISSEUR.TYPEPRODUIT = STOCK.CATEGORIE`), affiché dans la
  page Alertes et regroupé par fournisseur dans la fiche de commande Excel (`Produit::fournisseurParProduit()`).
- **Destinataire de l'alerte e-mail** : lu dans la table commune `EMPLOYE` (employé dont le `POSTE` contient « stock »), et
  enregistré dans `EMPLOYE.EMAIL` depuis l'application. Les paramètres SMTP et la clé IA restent dans `petmanager.ini`.
- La table `LIGNE_CMD` n'existe plus dans le modèle de l'équipe ; l'ancienne table `CONSOMMATION` (graphique de
  consommation) a été retirée : le module Stock ne dépend que de `STOCK`, `EMPLOYE` et `FOURNISSEUR` (lecture).

## Base de données

Les 6 tables de la base commune (ANIMAL, EMPLOYE, RENDEZVOUS, FOURNISSEUR, STOCK, COMMANDE) appartiennent à l'utilisateur
Oracle `petmanager`. Ordre d'exécution des scripts (SQL Developer, « Exécuter le script ») :

1. `sql/base_commune_petmanager.sql` (celui de l'équipe, sans LIGNE_CMD)
2. `sql/ajouts_modules.sql` (ALTER TABLE : ANIMAL.STATUT/IDPERE/IDMERE, COMMANDE.QUANTITE, IDEMPLOYE nullable ; relançable)
3. Données de test : `sql/donnees_employes.sql`, `sql/donnees_animaux.sql`, `sql/donnees_test.sql` (Stock + 3 fournisseurs),
   `sql/donnees_rdv_commande.sql`
4. Si la base a été créée avec l'ancien script : `sql/supprimer_tables_obsoletes.sql` (retire LIGNE_CMD et CONSOMMATION)
5. Si aucun employé n'a « stock » dans son poste : `sql/ajout_responsable_stock.sql` (crée le responsable du stock)
