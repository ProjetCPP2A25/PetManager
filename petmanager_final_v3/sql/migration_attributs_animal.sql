-- =====================================================================
--  PET MANAGER - MIGRATION : ajoute les attributs de suivi sante a la table
--  ANIMAL EXISTANTE (sans relancer base_commune_petmanager.sql).
--  SQL Developer, utilisateur SYSTEM, "Executer le script" (F5). Relancable.
--  Si vous relancez base_commune_petmanager.sql, ce script est INUTILE.
-- =====================================================================
ALTER SESSION SET CURRENT_SCHEMA = PETMANAGER;

DECLARE
  PROCEDURE ajoute(p_col VARCHAR2, p_def VARCHAR2) IS
    n NUMBER;
  BEGIN
    SELECT COUNT(*) INTO n FROM all_tab_columns
     WHERE owner = 'PETMANAGER' AND table_name = 'ANIMAL' AND column_name = p_col;
    IF n = 0 THEN
      EXECUTE IMMEDIATE 'ALTER TABLE ANIMAL ADD (' || p_col || ' ' || p_def || ')';
    END IF;
  END;
  PROCEDURE contrainte(p_nom VARCHAR2, p_def VARCHAR2) IS
    n NUMBER;
  BEGIN
    SELECT COUNT(*) INTO n FROM all_constraints
     WHERE owner = 'PETMANAGER' AND table_name = 'ANIMAL' AND constraint_name = p_nom;
    IF n = 0 THEN
      EXECUTE IMMEDIATE 'ALTER TABLE ANIMAL ADD CONSTRAINT ' || p_nom || ' CHECK (' || p_def || ')';
    END IF;
  END;
BEGIN
  ajoute('TEMPERATURE',      'NUMBER(4,2)');
  ajoute('ETATTEMP',         'VARCHAR2(12)');
  ajoute('DATETEMP',         'DATE');
  ajoute('DATEVACCIN',       'DATE');
  ajoute('DATERAPPELVACCIN', 'DATE');
  ajoute('DATEVERMIFUGE',    'DATE');
  ajoute('EMAILPROPRIO',     'VARCHAR2(100)');
  contrainte('CK_ANIMAL_TEMP',   'TEMPERATURE IS NULL OR TEMPERATURE BETWEEN 20 AND 50');
  contrainte('CK_ANIMAL_ETATT',  'ETATTEMP IS NULL OR ETATTEMP IN (''Normale'', ''Fievre'', ''Hypothermie'')');
  contrainte('CK_ANIMAL_RAPPEL', 'DATERAPPELVACCIN IS NULL OR DATEVACCIN IS NULL OR DATERAPPELVACCIN >= DATEVACCIN');
END;
/

-- nettoyage des anciennes tables / sequences du premier essai (si elles existent)
BEGIN
  FOR t IN (SELECT table_name FROM all_tables WHERE owner = 'PETMANAGER'
             AND table_name IN ('TEMPERATURE_ANIMAL', 'CARNET_SANTE', 'EMAIL_LOG')) LOOP
    EXECUTE IMMEDIATE 'DROP TABLE PETMANAGER."' || t.table_name || '" CASCADE CONSTRAINTS PURGE';
  END LOOP;
  FOR s IN (SELECT sequence_name FROM all_sequences WHERE sequence_owner = 'PETMANAGER'
             AND sequence_name IN ('SEQ_TEMPERATURE', 'SEQ_SOIN', 'SEQ_EMAIL_LOG')) LOOP
    EXECUTE IMMEDIATE 'DROP SEQUENCE PETMANAGER."' || s.sequence_name || '"';
  END LOOP;
END;
/

SELECT IDANIMAL, NOM, TEMPERATURE, ETATTEMP, DATEVACCIN, DATERAPPELVACCIN, DATEVERMIFUGE, EMAILPROPRIO FROM ANIMAL ORDER BY IDANIMAL;
