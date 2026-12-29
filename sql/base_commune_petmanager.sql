-- NOTE ENCODAGE : les textes accentués sont écrits avec UNISTR('\00E9' = é ...)
-- pour que les accents soient corrects quel que soit l'encodage de SQL Developer.
-- =====================================================================
--  PET MANAGER - Modèle physique de la base de données COMMUNE
--  Fidèle au MEA / MR de l'équipe :
--    Animal, Employe, RendezVous, Fournisseur, Stock, Commande
--    (la table Ligne_Cmd a été supprimée du modèle de l'équipe)
--
--  Oracle 11g XE - à exécuter par CHAQUE membre dans son utilisateur
--  (SQL Developer : bouton « Exécuter le script »)
-- =====================================================================

-- Pour tout recréer, décommenter ce bloc (ordre inverse des clés étrangères) :
-- DROP TABLE LIGNE_CMD    CASCADE CONSTRAINTS;   -- ancienne table, supprimée du modèle
-- DROP TABLE COMMANDE     CASCADE CONSTRAINTS;
-- DROP TABLE RENDEZVOUS   CASCADE CONSTRAINTS;
-- DROP TABLE STOCK        CASCADE CONSTRAINTS;
-- DROP TABLE FOURNISSEUR  CASCADE CONSTRAINTS;
-- DROP TABLE EMPLOYE      CASCADE CONSTRAINTS;
-- DROP TABLE ANIMAL       CASCADE CONSTRAINTS;

-- ---------------------------------------------------------------------
--  ANIMAL (IdAnimal, Photo, Nom, Espece, Race, Sexe, DateNaissance, Poids, Description)
-- ---------------------------------------------------------------------
--  + Statut et attributs de suivi sante du module Animaux (aucune table en plus) :
--    TEMPERATURE, ETATTEMP, DATETEMP   : derniere temperature mesuree, son etat, sa date
--    DATEVACCIN, DATERAPPELVACCIN      : dernier vaccin et date du prochain rappel
--    DATEVERMIFUGE                     : dernier vermifuge
--    EMAILPROPRIO                      : email du proprietaire (alertes et rappels)
-- ---------------------------------------------------------------------
CREATE TABLE ANIMAL (
    IDANIMAL         NUMBER(8)       CONSTRAINT PK_ANIMAL PRIMARY KEY,
    PHOTO            VARCHAR2(255),
    NOM              VARCHAR2(50)    CONSTRAINT NN_ANIMAL_NOM NOT NULL,
    ESPECE           VARCHAR2(30)    CONSTRAINT NN_ANIMAL_ESPECE NOT NULL,
    RACE             VARCHAR2(50),
    SEXE             VARCHAR2(10),
    DATENAISSANCE    DATE,
    POIDS            NUMBER(6,2),
    DESCRIPTION      VARCHAR2(500),
    STATUT           VARCHAR2(20),
    TEMPERATURE      NUMBER(4,2),
    ETATTEMP         VARCHAR2(12),
    DATETEMP         DATE,
    DATEVACCIN       DATE,
    DATERAPPELVACCIN DATE,
    DATEVERMIFUGE    DATE,
    EMAILPROPRIO     VARCHAR2(100),
    CONSTRAINT CK_ANIMAL_SEXE   CHECK (SEXE IN (UNISTR('M\00E2le'), 'Femelle')),
    CONSTRAINT CK_ANIMAL_POIDS  CHECK (POIDS > 0),
    CONSTRAINT CK_ANIMAL_STATUT CHECK (STATUT IS NULL OR STATUT = 'Surveillance' OR STATUT LIKE 'En bonne sant_'),
    CONSTRAINT CK_ANIMAL_TEMP   CHECK (TEMPERATURE IS NULL OR TEMPERATURE BETWEEN 20 AND 50),
    CONSTRAINT CK_ANIMAL_ETATT  CHECK (ETATTEMP IS NULL OR ETATTEMP IN ('Normale', 'Fievre', 'Hypothermie')),
    CONSTRAINT CK_ANIMAL_RAPPEL CHECK (DATERAPPELVACCIN IS NULL OR DATEVACCIN IS NULL OR DATERAPPELVACCIN >= DATEVACCIN)
);

-- ---------------------------------------------------------------------
--  EMPLOYE (IdEmploye, Nom, Prenom, Email, Telephone, Poste, Salaire, DateEmbauche, Statut)
-- ---------------------------------------------------------------------
CREATE TABLE EMPLOYE (
    IDEMPLOYE       NUMBER(8)       CONSTRAINT PK_EMPLOYE PRIMARY KEY,
    NOM             VARCHAR2(50)    CONSTRAINT NN_EMPLOYE_NOM NOT NULL,
    PRENOM          VARCHAR2(50)    CONSTRAINT NN_EMPLOYE_PRENOM NOT NULL,
    EMAIL           VARCHAR2(100),
    TELEPHONE       VARCHAR2(20),
    POSTE           VARCHAR2(50),
    SALAIRE         NUMBER(10,3),
    DATEEMBAUCHE    DATE,
    STATUT          VARCHAR2(20),
    CONSTRAINT UQ_EMPLOYE_EMAIL   UNIQUE (EMAIL),
    CONSTRAINT CK_EMPLOYE_SALAIRE CHECK (SALAIRE > 0)
);

-- ---------------------------------------------------------------------
--  FOURNISSEUR (IdFournisseur, Nom, Contact, Telephone, Email, Adresse,
--               TypeProduit, Statut, DateContrat)
-- ---------------------------------------------------------------------
CREATE TABLE FOURNISSEUR (
    IDFOURNISSEUR   NUMBER(8)       CONSTRAINT PK_FOURNISSEUR PRIMARY KEY,
    NOM             VARCHAR2(50)    CONSTRAINT NN_FOURNISSEUR_NOM NOT NULL,
    CONTACT         VARCHAR2(50),
    TELEPHONE       VARCHAR2(20),
    EMAIL           VARCHAR2(100),
    ADRESSE         VARCHAR2(150),
    TYPEPRODUIT     VARCHAR2(30),
    STATUT          VARCHAR2(20),
    DATECONTRAT     DATE
);

-- ---------------------------------------------------------------------
--  STOCK (IdProduit, Nom, Categorie, Quantite, SeuilMinimal, PrixUnitaire,
--         DateExpiration, Emplacement, Statut)
-- ---------------------------------------------------------------------
CREATE TABLE STOCK (
    IDPRODUIT       NUMBER(8)       CONSTRAINT PK_STOCK PRIMARY KEY,
    NOM             VARCHAR2(50)    CONSTRAINT NN_STOCK_NOM NOT NULL,
    CATEGORIE       VARCHAR2(30)    CONSTRAINT NN_STOCK_CATEGORIE NOT NULL,
    QUANTITE        NUMBER(8)       DEFAULT 0 CONSTRAINT NN_STOCK_QUANTITE NOT NULL,
    SEUILMINIMAL    NUMBER(8)       DEFAULT 0 CONSTRAINT NN_STOCK_SEUIL NOT NULL,
    PRIXUNITAIRE    NUMBER(10,3)    CONSTRAINT NN_STOCK_PRIX NOT NULL,
    DATEEXPIRATION  DATE            CONSTRAINT NN_STOCK_DATE NOT NULL,
    EMPLACEMENT     VARCHAR2(30)    CONSTRAINT NN_STOCK_EMPLACEMENT NOT NULL,
    STATUT          VARCHAR2(20)    DEFAULT 'Disponible',
    CONSTRAINT UQ_STOCK_NOM        UNIQUE (NOM),
    CONSTRAINT CK_STOCK_QUANTITE   CHECK (QUANTITE >= 0),
    CONSTRAINT CK_STOCK_SEUIL      CHECK (SEUILMINIMAL >= 0),
    CONSTRAINT CK_STOCK_PRIX       CHECK (PRIXUNITAIRE > 0),
    CONSTRAINT CK_STOCK_CATEGORIE  CHECK (CATEGORIE IN ('Alimentation', UNISTR('M\00E9dicament'), UNISTR('\00C9quipement'))),
    CONSTRAINT CK_STOCK_STATUT     CHECK (STATUT IN ('Disponible', 'Stock bas', 'Rupture', 'Expire'))
);

-- ---------------------------------------------------------------------
--  RENDEZVOUS (IdRdv, DateRdv, Heure, Statut, Motif, #IdAnimal, #IdEmploye)
--  Concerner : (1,1) côté RendezVous  -> #IdAnimal obligatoire
--  Assurer   : (1,1) côté RendezVous  -> #IdEmploye obligatoire
-- ---------------------------------------------------------------------
CREATE TABLE RENDEZVOUS (
    IDRDV           NUMBER(8)       CONSTRAINT PK_RENDEZVOUS PRIMARY KEY,
    DATERDV         DATE            CONSTRAINT NN_RDV_DATE NOT NULL,
    HEURE           VARCHAR2(5)     CONSTRAINT NN_RDV_HEURE NOT NULL,   -- format HH:MI
    STATUT          VARCHAR2(20),
    MOTIF           VARCHAR2(200),
    IDANIMAL        NUMBER(8)       CONSTRAINT NN_RDV_ANIMAL NOT NULL,
    IDEMPLOYE       NUMBER(8)       CONSTRAINT NN_RDV_EMPLOYE NOT NULL,
    CONSTRAINT FK_RDV_ANIMAL  FOREIGN KEY (IDANIMAL)  REFERENCES ANIMAL (IDANIMAL) ON DELETE CASCADE,
    CONSTRAINT FK_RDV_EMPLOYE FOREIGN KEY (IDEMPLOYE) REFERENCES EMPLOYE (IDEMPLOYE)
);

-- ---------------------------------------------------------------------
--  COMMANDE (IdCommande, DateCommande, DateLivraison, Statut, MontantTotal,
--            #IdFournisseur, #IdEmploye)
--  Passer    : (1,1) côté Commande -> #IdFournisseur obligatoire
--  Confirmer : (1,1) côté Commande -> #IdEmploye obligatoire
-- ---------------------------------------------------------------------
CREATE TABLE COMMANDE (
    IDCOMMANDE      NUMBER(8)       CONSTRAINT PK_COMMANDE PRIMARY KEY,
    DATECOMMANDE    DATE            DEFAULT SYSDATE CONSTRAINT NN_CMD_DATE NOT NULL,
    DATELIVRAISON   DATE,
    STATUT          VARCHAR2(20),
    MONTANTTOTAL    NUMBER(12,3)    DEFAULT 0,
    IDFOURNISSEUR   NUMBER(8)       CONSTRAINT NN_CMD_FOURNISSEUR NOT NULL,
    IDEMPLOYE       NUMBER(8)       CONSTRAINT NN_CMD_EMPLOYE NOT NULL,
    CONSTRAINT CK_CMD_MONTANT   CHECK (MONTANTTOTAL >= 0),
    CONSTRAINT CK_CMD_LIVRAISON CHECK (DATELIVRAISON IS NULL OR DATELIVRAISON >= DATECOMMANDE),
    CONSTRAINT FK_CMD_FOURNISSEUR FOREIGN KEY (IDFOURNISSEUR) REFERENCES FOURNISSEUR (IDFOURNISSEUR),
    CONSTRAINT FK_CMD_EMPLOYE     FOREIGN KEY (IDEMPLOYE)     REFERENCES EMPLOYE (IDEMPLOYE)
);

-- Vérification : les 6 tables doivent apparaître
SELECT TABLE_NAME FROM USER_TABLES ORDER BY TABLE_NAME;

-- Vérification des clés étrangères
SELECT TABLE_NAME, CONSTRAINT_NAME FROM USER_CONSTRAINTS
WHERE CONSTRAINT_TYPE = 'R' ORDER BY TABLE_NAME;
