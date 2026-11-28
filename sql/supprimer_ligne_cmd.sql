-- =====================================================================
--  PET MANAGER - Suppression de la table LIGNE_CMD de la base commune
--  La table a été retirée du modèle de l'équipe (MCD validé) mais existe encore
--  dans la base.  À exécuter UNE FOIS, connecté en tant que PETMANAGER
--  (« Exécuter le script » F5).  Peut être relancé sans risque.
--  Les tables COMMANDE, STOCK, FOURNISSEUR... ne sont pas touchées.
-- =====================================================================
DECLARE
    n NUMBER;
BEGIN
    SELECT COUNT(*) INTO n FROM user_tables WHERE table_name = 'LIGNE_CMD';
    IF n > 0 THEN
        EXECUTE IMMEDIATE 'DROP TABLE LIGNE_CMD CASCADE CONSTRAINTS';
    END IF;
END;
/

-- Vérification : LIGNE_CMD ne doit plus apparaître dans cette liste
SELECT TABLE_NAME FROM USER_TABLES ORDER BY TABLE_NAME;
