-- ================================================================
-- 1. CATALOGUE DES FOURNISSEURS + PRIX TOTAL DE LA LIGNE
-- Projet PetManager - module Commandes
--
-- A executer AVANT 2_lignecmd_rattrapage.sql, dans SQL Developer, avec F5.
--
-- POURQUOI CETTE TABLE
-- Il y a deux prix differents et il ne faut pas les confondre :
--   STOCK.PRIXUNITAIRE  = prix de VENTE au client (ce que la clinique encaisse)
--   PRIXACHAT           = prix de GROS du fournisseur (ce que la clinique paie)
-- Une commande achete au fournisseur : c'est donc le prix de gros qui doit
-- partir dans LIGNE_CMD.PRIXUNITAIRE, pas le prix de vente.
--
-- Le meme produit peut etre vendu par plusieurs fournisseurs a des prix
-- differents : le prix appartient donc au couple (fournisseur, produit),
-- et non au produit seul. D'ou une table de liaison.
--
-- IDPRODUIT continue de designer un produit de STOCK. C'est volontaire :
-- la commande reste reliee au stock, ce qui permettra a l'Arduino d'enregistrer
-- le produit recu dans STOCK, et evite d'avoir deux listes de produits qui
-- finiraient par diverger.
--
-- ATTENTION : les ordres CREATE et ALTER valident automatiquement (DDL).
-- Les etapes 1 et 3 ne sont donc PAS annulables par ROLLBACK ; l'etape 2 l'est
-- jusqu'au COMMIT de l'etape 4.
-- ================================================================


-- ================================================================
-- ETAPE 0 : etat des lieux (ne modifie rien)
-- ================================================================

-- 0.a  Les fournisseurs et leur categorie
SELECT IDFOURNISSEUR, NOM, TYPEPRODUIT FROM FOURNISSEUR ORDER BY IDFOURNISSEUR;

-- 0.b  Combien de produits par categorie dans le stock
SELECT CATEGORIE, COUNT(*) AS NB_PRODUITS,
       MIN(PRIXUNITAIRE) AS PRIX_MIN, MAX(PRIXUNITAIRE) AS PRIX_MAX
FROM   STOCK GROUP BY CATEGORIE ORDER BY CATEGORIE;


-- ================================================================
-- ETAPE 1 : creer la table du catalogue
--           Relancer le script ne la recree pas (ORA-00955 ignoree).
-- ================================================================

BEGIN
  EXECUTE IMMEDIATE '
    CREATE TABLE PRODUIT_FOURNISSEUR (
      IDPRODFOURN    NUMBER(8,0)   NOT NULL,
      IDFOURNISSEUR  NUMBER(8,0)   NOT NULL,
      IDPRODUIT      NUMBER(8,0)   NOT NULL,
      PRIXACHAT      NUMBER(10,3)  NOT NULL,
      CONSTRAINT PK_PRODFOURN       PRIMARY KEY (IDPRODFOURN),
      CONSTRAINT UQ_PRODFOURN       UNIQUE (IDFOURNISSEUR, IDPRODUIT),
      CONSTRAINT FK_PRODFOURN_FOURN FOREIGN KEY (IDFOURNISSEUR)
                                    REFERENCES FOURNISSEUR (IDFOURNISSEUR),
      CONSTRAINT FK_PRODFOURN_STOCK FOREIGN KEY (IDPRODUIT)
                                    REFERENCES STOCK (IDPRODUIT),
      CONSTRAINT CK_PRODFOURN_PRIX  CHECK (PRIXACHAT > 0)
    )';
EXCEPTION
  WHEN OTHERS THEN
    IF SQLCODE != -955 THEN RAISE; END IF;        -- -955 : la table existe deja
END;
/


-- ================================================================
-- ETAPE 2 : remplir le catalogue
--
--  Chaque fournisseur propose les produits de SA categorie
--  (FOURNISSEUR.TYPEPRODUIT = STOCK.CATEGORIE).
--
--  Prix de gros = prix de vente x 0,72 : la clinique achete a 72 % de son
--  prix de vente. Cela fait une marge brute de 28 % du prix de vente
--  (soit 39 % de plus que le prix d'achat).
--  Le coefficient n'est ecrit qu'une fois ci-dessous : changez-le pour une
--  autre marge, les 15 lignes suivront.
-- ================================================================

INSERT INTO PRODUIT_FOURNISSEUR (IDPRODFOURN, IDFOURNISSEUR, IDPRODUIT, PRIXACHAT)
SELECT ROWNUM + NVL((SELECT MAX(IDPRODFOURN) FROM PRODUIT_FOURNISSEUR), 0),
       t.IDFOURNISSEUR,
       t.IDPRODUIT,
       t.PRIXACHAT
FROM ( SELECT f.IDFOURNISSEUR,
              s.IDPRODUIT,
              ROUND(s.PRIXUNITAIRE * 0.72, 3) AS PRIXACHAT
       FROM   FOURNISSEUR f
       JOIN   STOCK s ON UPPER(s.CATEGORIE) = UPPER(f.TYPEPRODUIT)
       WHERE  NVL(s.PRIXUNITAIRE, 0) > 0
       AND    NOT EXISTS (SELECT 1 FROM PRODUIT_FOURNISSEUR pf
                          WHERE pf.IDFOURNISSEUR = f.IDFOURNISSEUR
                          AND   pf.IDPRODUIT     = s.IDPRODUIT)
       ORDER  BY f.IDFOURNISSEUR, s.IDPRODUIT ) t;


-- ================================================================
-- ETAPE 3 : le prix total de la ligne
--
--  Colonne VIRTUELLE : Oracle la calcule a la lecture, personne ne l'ecrit.
--  Elle ne peut donc jamais etre en desaccord avec la quantite et le prix
--  unitaire de la meme ligne. C'est aussi pour cela que l'application ne la
--  cite pas dans ses INSERT.
--
--  Si votre version d'Oracle refusait les colonnes virtuelles, remplacez le
--  bloc ci-dessous par :
--      ALTER TABLE LIGNE_CMD ADD (PRIXTOTAL NUMBER(14,3));
--      UPDATE LIGNE_CMD SET PRIXTOTAL = QUANTITE * PRIXUNITAIRE;
--  et prevenez-moi : il faudra que l'application la mette a jour elle-meme.
-- ================================================================

BEGIN
  EXECUTE IMMEDIATE '
    ALTER TABLE LIGNE_CMD ADD (
      PRIXTOTAL NUMBER(14,3) GENERATED ALWAYS AS (QUANTITE * PRIXUNITAIRE) VIRTUAL)';
EXCEPTION
  WHEN OTHERS THEN
    IF SQLCODE != -1430 THEN RAISE; END IF;       -- -1430 : la colonne existe deja
END;
/


-- ================================================================
-- ETAPE 4 : verification
-- ================================================================

-- 4.a  Le catalogue, fournisseur par fournisseur
SELECT pf.IDPRODFOURN, f.NOM AS FOURNISSEUR, f.TYPEPRODUIT,
       s.NOM AS PRODUIT, s.PRIXUNITAIRE AS PRIX_VENTE, pf.PRIXACHAT,
       ROUND((s.PRIXUNITAIRE - pf.PRIXACHAT) / s.PRIXUNITAIRE * 100, 1) AS MARGE_PCT
FROM   PRODUIT_FOURNISSEUR pf
JOIN   FOURNISSEUR f ON f.IDFOURNISSEUR = pf.IDFOURNISSEUR
JOIN   STOCK s       ON s.IDPRODUIT     = pf.IDPRODUIT
ORDER  BY pf.IDFOURNISSEUR, s.NOM;

-- 4.b  Nombre de produits par fournisseur : aucun ne doit etre a zero,
--      sinon on ne pourra rien lui commander.
SELECT f.IDFOURNISSEUR, f.NOM, f.TYPEPRODUIT,
       (SELECT COUNT(*) FROM PRODUIT_FOURNISSEUR pf
        WHERE pf.IDFOURNISSEUR = f.IDFOURNISSEUR) AS NB_PRODUITS
FROM   FOURNISSEUR f ORDER BY f.IDFOURNISSEUR;

-- 4.c  La colonne PRIXTOTAL est-elle bien la, et virtuelle ?
SELECT column_name, data_type, virtual_column
FROM   user_tab_cols
WHERE  table_name = 'LIGNE_CMD' ORDER BY column_id;


-- ================================================================
-- ETAPE 5 : valider les lignes du catalogue
--           (les CREATE et ALTER sont deja valides d'office)
-- ================================================================

COMMIT;


-- ================================================================
-- POUR TOUT REFAIRE (pendant les essais uniquement)
--
--   DELETE FROM LIGNE_CMD;
--   DELETE FROM PRODUIT_FOURNISSEUR;
--   UPDATE COMMANDE SET MONTANTTOTAL = NULL;
--   COMMIT;
--
-- Et pour supprimer completement la structure :
--   ALTER TABLE LIGNE_CMD DROP COLUMN PRIXTOTAL;
--   DROP TABLE PRODUIT_FOURNISSEUR;
-- ================================================================
