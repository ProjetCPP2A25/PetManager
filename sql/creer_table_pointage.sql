-- =====================================================================
-- Pet Manager - module Employés : tables POINTAGE et CARTE_RFID (pointage RFID / Arduino)
-- La table EMPLOYE existe déjà (base_commune_petmanager.sql) : ce script ne la touche pas.
-- À exécuter dans SQL Developer avec l'utilisateur "petmanager" (Exécuter le script = F5)
-- =====================================================================

CREATE TABLE pointage (
    id             NUMBER PRIMARY KEY,
    id_employe     NUMBER(8) NOT NULL,
    type_pointage  VARCHAR2(10) NOT NULL,
    date_heure     DATE DEFAULT SYSDATE NOT NULL,
    CONSTRAINT ck_pointage_type CHECK (type_pointage IN ('ENTREE', 'SORTIE')),
    CONSTRAINT fk_pointage_employe FOREIGN KEY (id_employe)
        REFERENCES employe (idemploye) ON DELETE CASCADE
);

CREATE SEQUENCE seq_pointage START WITH 1 INCREMENT BY 1 NOCACHE;

CREATE OR REPLACE TRIGGER trg_pointage_id
BEFORE INSERT ON pointage
FOR EACH ROW
WHEN (NEW.id IS NULL)
BEGIN
    SELECT seq_pointage.NEXTVAL INTO :NEW.id FROM dual;
END;
/

-- ---------------------------------------------------------------- CARTE_RFID (UID de la carte -> employé)
CREATE TABLE carte_rfid (
    uid         VARCHAR2(30) PRIMARY KEY,
    id_employe  NUMBER(8) NOT NULL,
    CONSTRAINT fk_carte_employe FOREIGN KEY (id_employe)
        REFERENCES employe (idemploye) ON DELETE CASCADE
);

-- Vérification
SELECT table_name FROM user_tables WHERE table_name IN ('EMPLOYE', 'POINTAGE', 'CARTE_RFID');
