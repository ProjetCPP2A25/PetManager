# Pet Manager : module Gestion de stock

Travail individuel de **Chahed Matoussi** (classe 2A25, ESPRIT), branche `GestionStock` du dépôt ProjetCPP2A25/PetManager.

Application C++/Qt (qmake) reliée à une base Oracle, avec un demi-scénario Arduino.

## Contenu

| Partie | Fichiers | Contenu |
|---|---|---|
| Classe C++ (modèle) | `produit.h`, `produit.cpp` | Seule classe du module : entité Produit, table STOCK |
| CRUD | `Produit::ajouter()`, `afficher()`, `modifier()`, `supprimer()` | Requêtes préparées, contrôle de saisie (`controleSaisie()`) |
| Métiers basiques | `produit.cpp`, `gpetmanager.cpp` | Recherche par nom, tri par date d'expiration, fiche de commande Excel (.xlsx), statistiques par catégorie |
| Métier innovant 1 | `Produit::envoyerAlerte()` | Alerte automatique de réapprovisionnement par e-mail au responsable du stock (adresse lue dans EMPLOYE.EMAIL) |
| Métier innovant 2 | `Produit::suggererAlternatives()` | Produits alternatifs proposés par l'IA (Gemini), avec un moteur local de secours |
| Interface (vue) | `gpetmanager.h/.cpp/.ui` | Aucune requête SQL dans la vue : tout passe par la classe Produit |
| Connexion Oracle | `connexion.h/.cpp` | Singleton, source ODBC commune au groupe |
| Arduino (Qt) | `arduino.h`, `arduino.cpp` | Classe de l'atelier 4 (QSerialPort, 9600 bauds) |
| Arduino (carte) | `Arduino_Stock/` | Sketch : clavier 4x4 + écran LCD I2C |
| Base de données | `sql/` | Scripts de création et de données de test |

## Scénario Arduino (sens Arduino → Qt, avec la base de données)

Le responsable du stock saisit un produit livré sur le **clavier 4x4**. L'Arduino envoie la trame à Qt par le port série. Qt contrôle la saisie, puis fait l'**INSERT dans la table STOCK**. Si la quantité est sous le seuil, l'alerte e-mail se déclenche.

```
Clavier 4x4 -> Arduino -> port série (9600) -> Qt : lireArduino() -> traiterArduinoStock()
            -> Produit::ajouter() -> INSERT INTO STOCK (Oracle) -> tableau mis à jour
```

| Message | Sens | Rôle |
|---|---|---|
| `PROD;id;nom;type;qte;seuil;prix;JJMMAAAA;emplacement` | Arduino → Qt | Ajouter un produit (INSERT) |
| `CHERCHE;id` | Arduino → Qt | Chercher un produit (SELECT) |
| `OK` / `ALERTE` / `ERR;...` / `INFO;nom;qte` / `INCONNU` | Qt → Arduino | Réponse affichée sur l'écran LCD |

Type du produit au clavier : 1 = Alimentation, 2 = Médicament, 3 = Équipement.

Câblage : clavier sur D9 à D2 (lignes D9-D6, colonnes D5-D2), écran LCD sur GND, 5V, A4 (SDA), A5 (SCL).

## Lancer le projet

1. Exécuter les scripts du dossier `sql/` sur l'utilisateur Oracle commun.
2. Ouvrir `Pet_manager.pro` dans Qt Creator, puis Exécuter qmake et compiler.
3. Arduino : ouvrir `Arduino_Stock/Arduino_Stock.ino` (bibliothèques Keypad et LiquidCrystal_I2C), puis téléverser.
4. Fermer le moniteur série avant de lancer l'application Qt.
