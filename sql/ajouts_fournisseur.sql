-- =====================================================================
--  MODULE FOURNISSEURS : Tables d'extensions (Types et Évaluations)
-- =====================================================================

-- 1. Table des types dynamiques de fournisseurs
CREATE TABLE TYPE_FOURNISSEUR (
    NOM_TYPE VARCHAR2(50) CONSTRAINT PK_TYPE_FOURNISSEUR PRIMARY KEY
);

-- Insertion des types initiaux (synchronisés avec les catégories de stock)
INSERT INTO TYPE_FOURNISSEUR (NOM_TYPE) VALUES ('Alimentation');
INSERT INTO TYPE_FOURNISSEUR (NOM_TYPE) VALUES ('Accessoires');
INSERT INTO TYPE_FOURNISSEUR (NOM_TYPE) VALUES ('Santé');
INSERT INTO TYPE_FOURNISSEUR (NOM_TYPE) VALUES ('Hygiène');
INSERT INTO TYPE_FOURNISSEUR (NOM_TYPE) VALUES ('Jouets');

-- 2. Table des évaluations (notes par étoiles avec ID aléatoire)
CREATE TABLE EVALUATION_FOURNISSEUR (
    IDEVALUATION     NUMBER(10)     CONSTRAINT PK_EVAL_FOURNISSEUR PRIMARY KEY,
    IDFOURNISSEUR    NUMBER(8)      CONSTRAINT FK_EVAL_FOURNISSEUR REFERENCES FOURNISSEUR(IDFOURNISSEUR) ON DELETE CASCADE,
    NOTE             NUMBER(3,1)    CONSTRAINT CK_EVAL_NOTE CHECK (NOTE >= 0.5 AND NOTE <= 5.0),
    COMMENTAIRE      VARCHAR2(255),
    DATEEVAL         DATE
);

COMMIT;
