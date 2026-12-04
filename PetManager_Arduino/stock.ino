// ===================== PARTIE GESTION DE STOCK =====================
// Touches : A = ajouter | B = chercher par Id | # = valider | C = effacer
//           D = annuler | * = point decimal (prix)
//           Nom / emplacement : lettres comme sur un telephone (2 = ABC2, 1 = espace)
//           Type : 1 = Alimentation, 2 = Medicament, 3 = Equipement

const byte LIGNES = 4, COLONNES = 4;
char touches[LIGNES][COLONNES] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte brochesLignes[LIGNES]     = {9, 8, 7, 6};
byte brochesColonnes[COLONNES] = {5, 4, 3, 2};
Keypad clavier = Keypad(makeKeymap(touches), brochesLignes, brochesColonnes, LIGNES, COLONNES);

const byte NB_CHAMPS = 8;
const char* NOMS_CHAMPS[NB_CHAMPS] = {
  "ID PRODUIT", "NOM", "TYPE (1-3)", "QTE LIVREE",
  "SEUIL MINIMAL", "PRIX (*=point)", "EXPIRATION", "EMPLACEMENT"
};
const bool CHAMP_TEXTE[NB_CHAMPS] = {false, true, false, false, false, false, false, true};
const byte CHAMP_PRIX = 5;
const byte CHAMP_DATE = 6;

enum ModeStock { STOCK_ATTENTE, STOCK_AJOUT, STOCK_RECHERCHE };
ModeStock modeStock = STOCK_ATTENTE;

String valeurs[NB_CHAMPS];
String saisie = "";
int champ = 0;

const char* LETTRES[10] = {"0", " -1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9"};
char derniereTouche = 0;
unsigned long dernierAppui = 0;
byte indexLettre = 0;
const unsigned long DELAI_MULTITAP = 1000;

// ---------- appele dans loop() ----------
void stockLoop() {
  char t = clavier.getKey();
  if (t) {
    Serial.print("TOUCHE;");   // controle : chaque touche appuyee est envoyee
    Serial.println(t);
    stockTouche(t);
  }
}

void stockAccueil() {
  modeStock = STOCK_ATTENTE;
  afficher("Gestion Stock", "A:Ajout B:Cherch");
}

void stockAfficherChamp() {
  String titre = (modeStock == STOCK_AJOUT) ? NOMS_CHAMPS[champ] : "ID a chercher";
  String fin = saisie.length() > 16 ? saisie.substring(saisie.length() - 16) : saisie;
  afficher(titre, fin);
}

// ---------- INPUT : clavier -> Qt ----------
void stockTouche(char t) {
  if (t == 'A') { modeStock = STOCK_AJOUT; champ = 0; saisie = ""; derniereTouche = 0; stockAfficherChamp(); return; }
  if (t == 'B') { modeStock = STOCK_RECHERCHE; saisie = ""; derniereTouche = 0; stockAfficherChamp(); return; }
  if (modeStock == STOCK_ATTENTE) return;
  if (t == 'D') { afficher("Saisie annulee", ""); delay(1000); stockAccueil(); return; }
  if (t == 'C') {
    if (saisie.length() > 0) saisie.remove(saisie.length() - 1);
    derniereTouche = 0;
    stockAfficherChamp();
    return;
  }
  if (t == '#') { stockValiderChamp(); return; }
  if (t == '*') {
    if (modeStock == STOCK_AJOUT && champ == CHAMP_PRIX && saisie.indexOf('.') < 0) saisie += '.';
    stockAfficherChamp();
    return;
  }

  if (modeStock == STOCK_AJOUT && CHAMP_TEXTE[champ]) multiTap(t);
  else saisie += t;
  stockAfficherChamp();
}

void multiTap(char t) {
  const char* l = LETTRES[t - '0'];
  unsigned long maintenant = millis();
  if (t == derniereTouche && maintenant - dernierAppui < DELAI_MULTITAP && saisie.length() > 0) {
    indexLettre = (indexLettre + 1) % strlen(l);
    saisie.setCharAt(saisie.length() - 1, l[indexLettre]);
  } else {
    indexLettre = 0;
    saisie += l[0];
  }
  derniereTouche = t;
  dernierAppui = maintenant;
}

void stockValiderChamp() {
  if (saisie.length() == 0) return;

  if (modeStock == STOCK_RECHERCHE) {
    Serial.println("CHERCHE;" + saisie);          // Qt fera un SELECT dans STOCK
    afficher("Recherche BD...", "");
    modeStock = STOCK_ATTENTE;
    return;
  }

  if (champ == CHAMP_DATE && saisie.length() != 8) {
    afficher("Date JJMMAAAA", "8 chiffres !");
    delay(1500);
    stockAfficherChamp();
    return;
  }

  valeurs[champ] = saisie;
  saisie = "";
  derniereTouche = 0;
  champ++;

  if (champ == NB_CHAMPS) {                        // Qt fera un INSERT dans STOCK
    String trame = "PROD";
    for (byte i = 0; i < NB_CHAMPS; i++) trame += ";" + valeurs[i];
    Serial.println(trame);
    afficher("Envoi a la BD...", "");
    modeStock = STOCK_ATTENTE;
  } else {
    stockAfficherChamp();
  }
}

// ---------- OUTPUT : reponse de Qt -> ecran LCD ----------
void stockTraiterReponse(String m) {
  if (m == "OK")                  afficher("Produit ajoute", "dans la BD :)");
  else if (m == "ALERTE")         afficher("Produit ajoute", "! Sous le seuil");
  else if (m == "INCONNU")        afficher("Produit", "introuvable");
  else if (m.startsWith("ERR;"))  afficher("Erreur :", m.substring(4));
  else if (m.startsWith("INFO;")) {               // INFO;nom;quantite
    int p = m.indexOf(';', 5);
    afficher(m.substring(5, p), "Qte : " + m.substring(p + 1));
  }
  else return;                                    // message qui ne concerne pas le stock
  delay(3000);
  stockAccueil();
}
