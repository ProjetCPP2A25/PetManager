-- NOTE ENCODAGE : les textes accentués sont écrits avec UNISTR('\00E9' = é ...)
-- =====================================================================
--  PET MANAGER - Données de test du MODULE ANIMAUX (avec attributs de suivi santé)
--  À exécuter APRÈS base_commune_petmanager.sql (et ajouts_modules.sql si la base existait déjà).
--  Peut être relancé : les animaux 1, 2 et 3 sont recréés à chaque fois.
--  Les emails sont fictifs (domaine example.com) : mettez une vraie adresse pour recevoir les alertes.
--    Rex  : température normale, carnet à jour
--    Mimi : fièvre (39,8 °C pour un chat), rappel de vaccin en retard
--    Max  : aucune mesure de température, carnet à jour
-- =====================================================================
ALTER SESSION SET CURRENT_SCHEMA = PETMANAGER;
DELETE FROM ANIMAL WHERE IDANIMAL IN (1, 2, 3);   -- script relançable
INSERT INTO ANIMAL (IDANIMAL, PHOTO, NOM, ESPECE, RACE, SEXE, DATENAISSANCE, POIDS, DESCRIPTION, STATUT,
                    TEMPERATURE, ETATTEMP, DATETEMP, DATEVACCIN, DATERAPPELVACCIN, DATEVERMIFUGE, EMAILPROPRIO)
VALUES (1, NULL, 'Rex',  'Chien', 'Berger allemand', UNISTR('M\00E2le'), ADD_MONTHS(TRUNC(SYSDATE), -48), 32.5, UNISTR('Vaccins \00E0 jour'), 'En bonne sant' || UNISTR('\00E9'),
        38.5, 'Normale', SYSDATE - 2/24, TRUNC(SYSDATE) - 330, TRUNC(SYSDATE) + 35, TRUNC(SYSDATE) - 45, 'proprietaire.rex@example.com');
INSERT INTO ANIMAL (IDANIMAL, PHOTO, NOM, ESPECE, RACE, SEXE, DATENAISSANCE, POIDS, DESCRIPTION, STATUT,
                    TEMPERATURE, ETATTEMP, DATETEMP, DATEVACCIN, DATERAPPELVACCIN, DATEVERMIFUGE, EMAILPROPRIO)
VALUES (2, NULL, 'Mimi', 'Chat',  'Persan',          'Femelle',          ADD_MONTHS(TRUNC(SYSDATE), -30), 4.2,  'Allergie alimentaire', 'Surveillance',
        39.8, 'Fievre', SYSDATE - 1/24, TRUNC(SYSDATE) - 400, TRUNC(SYSDATE) - 35, TRUNC(SYSDATE) - 100, 'proprietaire.mimi@example.com');
INSERT INTO ANIMAL (IDANIMAL, PHOTO, NOM, ESPECE, RACE, SEXE, DATENAISSANCE, POIDS, DESCRIPTION, STATUT,
                    TEMPERATURE, ETATTEMP, DATETEMP, DATEVACCIN, DATERAPPELVACCIN, DATEVERMIFUGE, EMAILPROPRIO)
VALUES (3, NULL, 'Max',  'Chien', 'Labrador',        UNISTR('M\00E2le'), ADD_MONTHS(TRUNC(SYSDATE), -14), 24.0, 'Suivi de croissance', 'En bonne sant' || UNISTR('\00E9'),
        NULL, NULL, NULL, TRUNC(SYSDATE) - 20, TRUNC(SYSDATE) + 345, TRUNC(SYSDATE) - 20, 'proprietaire.max@example.com');
COMMIT;

SELECT IDANIMAL, NOM, TEMPERATURE, ETATTEMP, DATEVACCIN, DATERAPPELVACCIN, DATEVERMIFUGE, EMAILPROPRIO FROM ANIMAL ORDER BY IDANIMAL;
