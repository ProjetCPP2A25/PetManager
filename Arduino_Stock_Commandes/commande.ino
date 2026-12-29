/* ================================================================
 *  PetManager - onglet « commande »   (module Commandes)
 *
 *  Cet onglet remplace celui du guide commun. Il ne touche a rien d'autre :
 *  l'ecran « lcd », la fonction « afficher(l1, l2) », setup() et loop()
 *  restent dans l'onglet principal, et l'onglet « stock » n'est pas modifie.
 *
 *  SCENARIO
 *  L'ecran ne travaille pour les commandes que lorsque la page Commandes de
 *  l'application est ouverte :
 *    - a l'ouverture de la page : le nombre total de commandes LIVREES,
 *      compte par Oracle ;
 *    - a chaque clic sur une commande livree : ses informations, deux par
 *      page, trois secondes par page, quatre pages, puis retour au total ;
 *    - en quittant la page : message de veille, la carte reste disponible
 *      pour le module Stock.
 *
 *  MESSAGES RECUS (prefixe « CMD; », les autres prefixes sont au module Stock)
 *    CMD;TOT;<ligne1>;<ligne2>   total des commandes livrees
 *    CMD;STK                     rendre la main au module Stock
 *    CMD;DET;<l1>;<l2>;<l3>;<l4>;<l5>;<l6>;<l7>;<l8>
 *    CMD;OFF                     mise en veille (autre page)
 *  Les lignes arrivent deja pretes : sans accent, seize caracteres au plus.
 *  C'est Qt qui les prepare, la ou on peut les verifier.
 *
 *  POURQUOI AUCUN delay() ICI
 *  Un delay(3000) fige tout le programme : pendant ces trois secondes,
 *  loop() ne tourne plus, donc keypad.getKey() n'est pas appele et une touche
 *  tapee par le responsable du stock est PERDUE. Les pages tournent donc sur
 *  millis() : le programme ne s'arrete jamais, et le clavier reste reactif.
 *
 *  A AJOUTER DANS loop() DE L'ONGLET PRINCIPAL, une seule ligne :
 *      rafraichirCommande();
 * ================================================================ */

const unsigned long DUREE_PAGE_CMD = 3000;   // 3 secondes par page
const int NB_PAGES_CMD = 4;                  // 4 pages de 2 informations

static String lignesDetailCmd[8];            // les huit lignes recues
static int    pageCmd = -1;                  // -1 : on affiche le total
static unsigned long derniereBasculeCmd = 0;

// Ce qui est affiche quand aucune commande n'est selectionnee
static String totalCmd1 = "PetManager";
static String totalCmd2 = "Module Commandes";

/* Renvoie le n-ieme champ du message, les champs etant separes par ';'.
 * champCmd("CMD;TOT;abc;def", 2) vaut "abc". */
String champCmd(const String &message, int n)
{
  int debut = 0;
  for (int i = 0; i < n; i++) {
    debut = message.indexOf(';', debut);
    if (debut < 0) return "";
    debut++;
  }
  int fin = message.indexOf(';', debut);
  if (fin < 0) fin = message.length();
  return message.substring(debut, fin);
}

// Revient a l'ecran de repos du module : le nombre de commandes livrees
void afficherTotalCmd()
{
  pageCmd = -1;
  afficher(totalCmd1, totalCmd2);
}

/* Appelee par l'onglet principal quand un message commence par « CMD; ». */
void traiterCommande(const String &message)
{
  const String type = champCmd(message, 1);

  if (type == "STK") {
    /* L'utilisateur est sur la page Stock : on rend la main a ce module en
     * reaffichant SON accueil, pour que le menu A / B du clavier soit visible. */
    pageCmd = -1;
    stockAccueil();
    return;
  }

  if (type == "OFF") {
    /* Une page qui n'appartient ni aux Commandes ni au Stock : on n'affiche le
     * menu d'aucun des deux, l'ecran se met en veille. */
    pageCmd = -1;
    afficher("PetManager", "En veille");
    return;
  }

  if (type == "TOT") {                       // total des commandes livrees
    totalCmd1 = champCmd(message, 2);
    totalCmd2 = champCmd(message, 3);
    afficherTotalCmd();
    return;
  }

  if (type == "DET") {                       // une commande livree a ete cliquee
    for (int i = 0; i < 8; i++)
      lignesDetailCmd[i] = champCmd(message, i + 2);
    pageCmd = 0;
    derniereBasculeCmd = millis();
    afficher(lignesDetailCmd[0], lignesDetailCmd[1]);
  }
}

/* A appeler a chaque tour de loop(). Fait tourner les pages de details sans
 * jamais bloquer le programme, puis revient au total. */
void rafraichirCommande()
{
  if (pageCmd < 0) return;                                   // rien a faire tourner
  if (millis() - derniereBasculeCmd < DUREE_PAGE_CMD) return; // la page est encore jeune

  derniereBasculeCmd = millis();
  pageCmd++;
  if (pageCmd >= NB_PAGES_CMD) {                             // fin des quatre pages
    afficherTotalCmd();
    return;
  }
  afficher(lignesDetailCmd[pageCmd * 2], lignesDetailCmd[pageCmd * 2 + 1]);
}
