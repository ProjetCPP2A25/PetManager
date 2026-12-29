-- =====================================================================
--  Donnees de test : table EMPLOYE
--  A executer dans SQL Developer, sur l'utilisateur Oracle de l'application.
--  Necessaire pour que la liste deroulante « Employe » du formulaire
--  « Ajouter une commande » propose des employes.
--  (Pas d'accents dans ce fichier : evite les problemes d'encodage Oracle.)
-- =====================================================================

INSERT INTO EMPLOYE (IDEMPLOYE, NOM, PRENOM, EMAIL, TELEPHONE, POSTE, SALAIRE, DATEEMBAUCHE, STATUT)
VALUES (1, 'Ben Ali', 'Sami', 'sami.benali@petmanager.tn', '20100100', 'Veterinaire', 2500.000, DATE '2023-01-15', 'Actif');

INSERT INTO EMPLOYE (IDEMPLOYE, NOM, PRENOM, EMAIL, TELEPHONE, POSTE, SALAIRE, DATEEMBAUCHE, STATUT)
VALUES (2, 'Trabelsi', 'Nour', 'nour.trabelsi@petmanager.tn', '20200200', 'Assistante', 1400.000, DATE '2023-06-01', 'Actif');

INSERT INTO EMPLOYE (IDEMPLOYE, NOM, PRENOM, EMAIL, TELEPHONE, POSTE, SALAIRE, DATEEMBAUCHE, STATUT)
VALUES (3, 'Gharbi', 'Mehdi', 'mehdi.gharbi@petmanager.tn', '20300300', 'Responsable achats', 1800.000, DATE '2024-02-10', 'Actif');

INSERT INTO EMPLOYE (IDEMPLOYE, NOM, PRENOM, EMAIL, TELEPHONE, POSTE, SALAIRE, DATEEMBAUCHE, STATUT)
VALUES (4, 'Khelifi', 'Ines', 'ines.khelifi@petmanager.tn', '20400400', 'Gestionnaire stock', 1600.000, DATE '2024-09-05', 'Actif');

COMMIT;

-- Verification
SELECT IDEMPLOYE, NOM, PRENOM, POSTE FROM EMPLOYE ORDER BY IDEMPLOYE;

-- =====================================================================
--  L'employe est maintenant OBLIGATOIRE dans le formulaire d'ajout d'une
--  commande (controle de saisie cote application). La colonne IDEMPLOYE de
--  la table COMMANDE peut rester NULL en base, pour les commandes deja
--  enregistrees avant cette regle.
-- =====================================================================
