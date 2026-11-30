-- =====================================================================
--  PET MANAGER - AJOUTS aux tables de la base commune, pour une base DEJA CREEE
--  (si vous venez d'executer base_commune_petmanager.sql, la table ANIMAL est
--  deja a jour : ce script ne fait alors que les ajouts COMMANDE / RENDEZVOUS).
--  A executer UNE FOIS, connecte en SYSTEM, "Executer le script" (F5).
--  Peut etre relance sans risque (rien n'est fait si c'est deja la).
--
--  Ce que les modules de l'application utilisent en plus du modele papier :
--    ANIMAL     : STATUT et les attributs de suivi sante (TEMPERATURE, ETATTEMP,
--                 DATETEMP, DATEVACCIN, DATERAPPELVACCIN, DATEVERMIFUGE, EMAILPROPRIO)
--                 -> aucune table supplementaire
--    COMMANDE   : QUANTITE
--    COMMANDE.IDEMPLOYE et RENDEZVOUS.IDEMPLOYE : doivent accepter NULL
--                 (l'interface ne demande pas l'employe)
--
--  Retire aussi l'ANCIEN module Animaux : colonnes IDPERE / IDMERE (arbre
--  genealogique), animaux de demonstration 901 a 906 de l'ancien script, et les
--  anciennes tables TEMPERATURE_ANIMAL / CARNET_SANTE / EMAIL_LOG si elles existent.
-- =====================================================================
ALTER SESSION SET CURRENT_SCHEMA = PETMANAGER;

DECLARE
  PROCEDURE colonne(tab VARCHAR2, col VARCHAR2, ddl VARCHAR2) IS
    n NUMBER;
  BEGIN
    SELECT COUNT(*) INTO n FROM all_tab_columns
     WHERE owner = 'PETMANAGER' AND table_name = tab AND column_name = col;
    IF n = 0 THEN EXECUTE IMMEDIATE 'ALTER TABLE ' || tab || ' ADD (' || col || ' ' || ddl || ')'; END IF;
  END;
  PROCEDURE contrainte(tab VARCHAR2, nom VARCHAR2, ddl VARCHAR2) IS
    n NUMBER;
  BEGIN
    SELECT COUNT(*) INTO n FROM all_constraints
     WHERE owner = 'PETMANAGER' AND table_name = tab AND constraint_name = nom;
    IF n = 0 THEN EXECUTE IMMEDIATE 'ALTER TABLE ' || tab || ' ADD CONSTRAINT ' || nom || ' ' || ddl; END IF;
  END;
  PROCEDURE nullable(tab VARCHAR2, col VARCHAR2) IS
  BEGIN
    EXECUTE IMMEDIATE 'ALTER TABLE ' || tab || ' MODIFY (' || col || ' NULL)';
  EXCEPTION WHEN OTHERS THEN
    IF SQLCODE != -1451 THEN RAISE; END IF;      -- ORA-01451 : deja nullable
  END;
BEGIN
  -- ANIMAL : retrait de l'ancien module (arbre genealogique)
  DELETE FROM PETMANAGER.ANIMAL
   WHERE IDANIMAL BETWEEN 901 AND 907
     AND NOM IN ('Atlas', 'Bella', 'Zeus', 'Nala', 'Rocky', 'Kira');
  FOR c IN (SELECT column_name FROM all_tab_columns
             WHERE owner = 'PETMANAGER' AND table_name = 'ANIMAL'
               AND column_name IN ('IDPERE', 'IDMERE')) LOOP
    EXECUTE IMMEDIATE 'ALTER TABLE PETMANAGER.ANIMAL DROP COLUMN ' || c.column_name || ' CASCADE CONSTRAINTS';
  END LOOP;
  FOR t IN (SELECT table_name FROM all_tables WHERE owner = 'PETMANAGER'
             AND table_name IN ('TEMPERATURE_ANIMAL', 'CARNET_SANTE', 'EMAIL_LOG')) LOOP
    EXECUTE IMMEDIATE 'DROP TABLE PETMANAGER."' || t.table_name || '" CASCADE CONSTRAINTS PURGE';
  END LOOP;
  FOR s IN (SELECT sequence_name FROM all_sequences WHERE sequence_owner = 'PETMANAGER'
             AND sequence_name IN ('SEQ_TEMPERATURE', 'SEQ_SOIN', 'SEQ_EMAIL_LOG')) LOOP
    EXECUTE IMMEDIATE 'DROP SEQUENCE PETMANAGER."' || s.sequence_name || '"';
  END LOOP;

  -- ANIMAL : statut + attributs de suivi sante
  colonne('ANIMAL', 'STATUT',           'VARCHAR2(20)');
  colonne('ANIMAL', 'TEMPERATURE',      'NUMBER(4,2)');
  colonne('ANIMAL', 'ETATTEMP',         'VARCHAR2(12)');
  colonne('ANIMAL', 'DATETEMP',         'DATE');
  colonne('ANIMAL', 'DATEVACCIN',       'DATE');
  colonne('ANIMAL', 'DATERAPPELVACCIN', 'DATE');
  colonne('ANIMAL', 'DATEVERMIFUGE',    'DATE');
  colonne('ANIMAL', 'EMAILPROPRIO',     'VARCHAR2(100)');
  contrainte('ANIMAL', 'CK_ANIMAL_STATUT',
             'CHECK (STATUT IS NULL OR STATUT = ''Surveillance'' OR STATUT LIKE ''En bonne sant_'')');
  contrainte('ANIMAL', 'CK_ANIMAL_TEMP',
             'CHECK (TEMPERATURE IS NULL OR TEMPERATURE BETWEEN 20 AND 50)');
  contrainte('ANIMAL', 'CK_ANIMAL_ETATT',
             'CHECK (ETATTEMP IS NULL OR ETATTEMP IN (''Normale'', ''Fievre'', ''Hypothermie''))');
  contrainte('ANIMAL', 'CK_ANIMAL_RAPPEL',
             'CHECK (DATERAPPELVACCIN IS NULL OR DATEVACCIN IS NULL OR DATERAPPELVACCIN >= DATEVACCIN)');

  -- COMMANDE
  colonne('COMMANDE', 'QUANTITE', 'NUMBER(8)');
  contrainte('COMMANDE', 'CK_CMD_QUANTITE', 'CHECK (QUANTITE IS NULL OR QUANTITE > 0)');
  nullable('COMMANDE', 'IDEMPLOYE');

  -- RENDEZVOUS
  nullable('RENDEZVOUS', 'IDEMPLOYE');
END;
/

-- Verification
SELECT table_name, column_name, nullable FROM all_tab_columns
 WHERE owner = 'PETMANAGER'
   AND ((table_name = 'ANIMAL'     AND column_name IN ('STATUT', 'TEMPERATURE', 'ETATTEMP', 'DATETEMP',
                                                       'DATEVACCIN', 'DATERAPPELVACCIN', 'DATEVERMIFUGE',
                                                       'EMAILPROPRIO', 'IDPERE', 'IDMERE'))
     OR (table_name = 'COMMANDE'   AND column_name IN ('QUANTITE', 'IDEMPLOYE'))
     OR (table_name = 'RENDEZVOUS' AND column_name = 'IDEMPLOYE'))
 ORDER BY table_name, column_name;
