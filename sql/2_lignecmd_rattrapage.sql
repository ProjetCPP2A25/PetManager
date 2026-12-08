-- ================================================================
-- 2. LIGNE_CMD : rattrapage des commandes deja enregistrees
-- Projet PetManager - module Commandes
--
-- A executer APRES 1_catalogue_fournisseur.sql, dans SQL Developer, avec F5.
--
-- Pourquoi : IDPRODUIT et PRIXUNITAIRE sont NOT NULL, donc seules les commandes
-- passees apres la mise a jour de l'application auront une ligne. Sans ce
-- rattrapage, les anciennes commandes afficheraient « — » en produit et en prix,
-- et le montant total des statistiques resterait a zero.
--
-- Le prix ecrit dans LIGNE_CMD est le PRIX D'ACHAT du catalogue du fournisseur
-- de la commande, jamais le prix de vente du stock.
--
-- Le produit retenu varie d'une commande a l'autre (MOD sur l'IDCOMMANDE) pour
-- que la demonstration ne montre pas toujours le meme produit, tout en restant
-- reproductible : deux executions donnent le meme resultat.
--
-- AUCUN COMMIT avant l'etape 4 : jusque-la, ROLLBACK annule tout.
-- ================================================================


-- ================================================================
-- ETAPE 0 : etat des lieux (ne modifie rien)
-- ================================================================

SELECT (SELECT COUNT(*) FROM COMMANDE)             AS NB_COMMANDES,
       (SELECT COUNT(*) FROM LIGNE_CMD)            AS NB_LIGNES,
       (SELECT COUNT(*) FROM PRODUIT_FOURNISSEUR)  AS NB_CATALOGUE,
       (SELECT COUNT(*) FROM COMMANDE c
        WHERE NOT EXISTS (SELECT 1 FROM LIGNE_CMD l
                          WHERE l.IDCOMMANDE = c.IDCOMMANDE)) AS A_RATTRAPER
FROM DUAL;


-- ================================================================
-- ETAPE 1 : une ligne par commande, prise dans le catalogue de SON fournisseur
-- ================================================================

INSERT INTO LIGNE_CMD (IDCOMMANDE, IDPRODUIT, QUANTITE, PRIXUNITAIRE)
SELECT c.IDCOMMANDE,
       p.IDPRODUIT,
       GREATEST(NVL(c.QUANTITE, 1), 1),
       p.PRIXACHAT
FROM   COMMANDE c
JOIN   ( SELECT pf.IDFOURNISSEUR, pf.IDPRODUIT, pf.PRIXACHAT,
                ROW_NUMBER() OVER (PARTITION BY pf.IDFOURNISSEUR
                                   ORDER BY pf.IDPRODUIT)      AS RANG,
                COUNT(*)     OVER (PARTITION BY pf.IDFOURNISSEUR) AS NB
         FROM   PRODUIT_FOURNISSEUR pf ) p
       ON p.IDFOURNISSEUR = c.IDFOURNISSEUR
      AND p.RANG = MOD(c.IDCOMMANDE, p.NB) + 1
WHERE  NOT EXISTS (SELECT 1 FROM LIGNE_CMD l
                   WHERE l.IDCOMMANDE = c.IDCOMMANDE);


-- ================================================================
-- ETAPE 2 : filet de securite
--           Commandes dont le fournisseur n'a aucun produit au catalogue
--           (ou dont le fournisseur a disparu) : on pioche dans tout le catalogue.
--           Normalement, cette requete n'insere rien.
-- ================================================================

INSERT INTO LIGNE_CMD (IDCOMMANDE, IDPRODUIT, QUANTITE, PRIXUNITAIRE)
SELECT c.IDCOMMANDE,
       p.IDPRODUIT,
       GREATEST(NVL(c.QUANTITE, 1), 1),
       p.PRIXACHAT
FROM   COMMANDE c
JOIN   ( SELECT pf.IDPRODUIT, pf.PRIXACHAT,
                ROW_NUMBER() OVER (ORDER BY pf.IDPRODFOURN) AS RANG,
                COUNT(*)     OVER ()                        AS NB
         FROM   PRODUIT_FOURNISSEUR pf ) p
       ON p.RANG = MOD(c.IDCOMMANDE, p.NB) + 1
WHERE  NOT EXISTS (SELECT 1 FROM LIGNE_CMD l
                   WHERE l.IDCOMMANDE = c.IDCOMMANDE);


-- ================================================================
-- ETAPE 3 : le montant de la commande = somme des prix totaux de ses lignes
--           PRIXTOTAL est la colonne virtuelle creee par le script 1.
-- ================================================================

UPDATE COMMANDE c
SET    c.MONTANTTOTAL = (SELECT NVL(SUM(l.PRIXTOTAL), 0)
                         FROM   LIGNE_CMD l
                         WHERE  l.IDCOMMANDE = c.IDCOMMANDE)
WHERE  EXISTS (SELECT 1 FROM LIGNE_CMD l
               WHERE l.IDCOMMANDE = c.IDCOMMANDE);


-- ================================================================
-- ETAPE 4 : verification avant de valider
-- ================================================================

-- 4.a  Plus aucune commande sans ligne : resultat attendu = 0
SELECT COUNT(*) AS COMMANDES_SANS_LIGNE
FROM   COMMANDE c
WHERE  NOT EXISTS (SELECT 1 FROM LIGNE_CMD l WHERE l.IDCOMMANDE = c.IDCOMMANDE);

-- 4.b  Chaque ligne doit figurer au catalogue de SON fournisseur : 0 ligne attendue
SELECT l.IDCOMMANDE, l.IDPRODUIT, c.IDFOURNISSEUR
FROM   LIGNE_CMD l
JOIN   COMMANDE c ON c.IDCOMMANDE = l.IDCOMMANDE
WHERE  NOT EXISTS (SELECT 1 FROM PRODUIT_FOURNISSEUR pf
                   WHERE pf.IDFOURNISSEUR = c.IDFOURNISSEUR
                   AND   pf.IDPRODUIT     = l.IDPRODUIT);

-- 4.c  Le prix de la ligne doit etre le prix d'achat, jamais le prix de vente :
--      0 ligne attendue
SELECT l.IDCOMMANDE, l.PRIXUNITAIRE AS PRIX_LIGNE, pf.PRIXACHAT, s.PRIXUNITAIRE AS PRIX_VENTE
FROM   LIGNE_CMD l
JOIN   COMMANDE c             ON c.IDCOMMANDE     = l.IDCOMMANDE
JOIN   PRODUIT_FOURNISSEUR pf ON pf.IDFOURNISSEUR = c.IDFOURNISSEUR
                             AND pf.IDPRODUIT     = l.IDPRODUIT
JOIN   STOCK s                ON s.IDPRODUIT      = l.IDPRODUIT
WHERE  ABS(l.PRIXUNITAIRE - pf.PRIXACHAT) > 0.001;

-- 4.d  Montant de la commande coherent avec ses lignes : 0 ligne attendue
SELECT c.IDCOMMANDE, c.MONTANTTOTAL,
       (SELECT SUM(l.PRIXTOTAL) FROM LIGNE_CMD l
        WHERE l.IDCOMMANDE = c.IDCOMMANDE) AS CALCULE
FROM   COMMANDE c
WHERE  ABS(NVL(c.MONTANTTOTAL, -1)
           - NVL((SELECT SUM(l.PRIXTOTAL) FROM LIGNE_CMD l
                  WHERE l.IDCOMMANDE = c.IDCOMMANDE), -1)) > 0.001;

-- 4.e  Apercu : dix commandes avec leur produit, le prix d'achat et le total
SELECT c.IDCOMMANDE, f.NOM AS FOURNISSEUR, s.NOM AS PRODUIT,
       l.QUANTITE, l.PRIXUNITAIRE AS PRIX_ACHAT, l.PRIXTOTAL, c.MONTANTTOTAL
FROM   COMMANDE c
JOIN   LIGNE_CMD l        ON l.IDCOMMANDE    = c.IDCOMMANDE
LEFT   JOIN FOURNISSEUR f ON f.IDFOURNISSEUR = c.IDFOURNISSEUR
LEFT   JOIN STOCK s       ON s.IDPRODUIT     = l.IDPRODUIT
WHERE  ROWNUM <= 10
ORDER  BY c.IDCOMMANDE;


-- ================================================================
-- ETAPE 5 : valider (ou annuler)
-- ================================================================

COMMIT;

-- En cas de probleme, remplacez la ligne ci-dessus par :
-- ROLLBACK;
