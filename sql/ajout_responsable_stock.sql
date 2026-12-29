-- =====================================================================
--  PET MANAGER - Responsable du stock dans la base commune (table EMPLOYE)
--  L'alerte e-mail de réapprovisionnement lit l'adresse dans EMPLOYE.EMAIL
--  (employé dont le POSTE contient « stock »).  Ce script crée cet employé
--  s'il n'existe pas encore, sans attendre le module Employés.
--  À exécuter connecté en tant que PETMANAGER (F5).  Peut être relancé sans risque.
--  >>> Remplacez l'adresse ci-dessous par la vraie adresse du responsable. <<<
-- =====================================================================
DECLARE
    n NUMBER;
BEGIN
    SELECT COUNT(*) INTO n FROM EMPLOYE WHERE UPPER(POSTE) LIKE '%STOCK%';
    IF n = 0 THEN
        INSERT INTO EMPLOYE (IDEMPLOYE, NOM, PRENOM, EMAIL, POSTE, DATEEMBAUCHE, STATUT)
        VALUES ((SELECT NVL(MAX(IDEMPLOYE), 0) + 1 FROM EMPLOYE),
                'Responsable', 'Stock', 'votre.adresse@gmail.com',
                'Responsable du stock', TRUNC(SYSDATE), 'Actif');
        COMMIT;
    END IF;
END;
/

-- Vérification
SELECT IDEMPLOYE, NOM, PRENOM, EMAIL, POSTE, STATUT FROM EMPLOYE WHERE UPPER(POSTE) LIKE '%STOCK%';
