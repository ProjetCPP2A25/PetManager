-- =====================================================================
--  PET MANAGER - Suppression des tables retirées du modèle de l'équipe
--  LIGNE_CMD (MCD validé sans cette table) et CONSOMMATION (ancien graphique
--  « évolution de la consommation », retiré du module Stock).
--  À exécuter UNE FOIS, connecté en tant que PETMANAGER (« Exécuter le script » F5),
--  seulement si votre base a été créée avec l'ancien base_commune_petmanager.sql.
--  Peut être relancé sans risque. STOCK, COMMANDE, FOURNISSEUR... ne sont pas touchées.
-- =====================================================================
DECLARE
    PROCEDURE supprimer(nom VARCHAR2) IS
        n NUMBER;
    BEGIN
        SELECT COUNT(*) INTO n FROM user_tables WHERE table_name = nom;
        IF n > 0 THEN EXECUTE IMMEDIATE 'DROP TABLE ' || nom || ' CASCADE CONSTRAINTS'; END IF;
    END;
BEGIN
    supprimer('LIGNE_CMD');
    supprimer('CONSOMMATION');
    FOR s IN (SELECT sequence_name FROM user_sequences WHERE sequence_name = 'SEQ_CONSOMMATION') LOOP
        EXECUTE IMMEDIATE 'DROP SEQUENCE ' || s.sequence_name;
    END LOOP;
END;
/

-- Vérification : LIGNE_CMD et CONSOMMATION ne doivent plus apparaître
SELECT TABLE_NAME FROM USER_TABLES ORDER BY TABLE_NAME;
