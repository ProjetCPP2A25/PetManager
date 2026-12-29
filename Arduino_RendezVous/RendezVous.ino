// =====================================================================
//  MODULE RENDEZ-VOUS : le bouton et le comptage des clics
//
//  Aucun delay() : le comptage repose sur millis(), la carte reste donc
//  capable de lire le port serie pendant qu'une salve est en cours.
// =====================================================================

const int BROCHE_BOUTON = 2;          // bouton entre D2 et GND
const int BROCHE_TEMOIN = 13;         // LED deja soudee sur la carte

const unsigned long ANTI_REBOND  = 40;     // ms : duree des rebonds du contact
const unsigned long FIN_DE_SALVE = 1200;   // ms sans appui = salve terminee
const unsigned long DUREE_FLASH  = 80;     // ms : clignotement d'un appui compte

static bool actif = false;            // un rendez-vous est-il ouvert dans Qt ?
static int  nbClics = 0;              // appuis comptes depuis le debut de la salve

static int  etatLu = HIGH;            // derniere valeur lue sur la broche
static int  etatStable = HIGH;        // derniere valeur confirmee (hors rebonds)
static unsigned long dernierChangement = 0;
static unsigned long dernierAppui = 0;
static unsigned long debutFlash = 0;

void rdvSetup() {
  pinMode(BROCHE_BOUTON, INPUT_PULLUP);   // pas de resistance externe a cabler
  pinMode(BROCHE_TEMOIN, OUTPUT);
  digitalWrite(BROCHE_TEMOIN, LOW);
}

void rdvLoop() {
  rdvLireBouton();
  rdvEnvoyerSalve();
  rdvMajTemoin();
}

// --------- Qt -> carte : le bouton est arme, ou il ne l'est pas ---------
void rdvTraiterMessage(const String &m) {
  if (m == "RDV;ON") {
    actif = true;
    nbClics = 0;                      // une nouvelle salve part de zero
    digitalWrite(BROCHE_TEMOIN, HIGH);
  } else if (m == "RDV;OFF") {
    actif = false;
    nbClics = 0;
    digitalWrite(BROCHE_TEMOIN, LOW);
  }
}

/* Anti-rebond : le contact d'un poussoir vibre pendant quelques
 * millisecondes, ce qui ferait compter un appui plusieurs fois. On
 * n'accepte un changement d'etat que s'il se maintient. */
void rdvLireBouton() {
  const int lecture = digitalRead(BROCHE_BOUTON);

  if (lecture != etatLu) {            // le signal bouge : on relance le chrono
    etatLu = lecture;
    dernierChangement = millis();
    return;
  }
  if (millis() - dernierChangement < ANTI_REBOND)
    return;                           // pas encore stabilise
  if (lecture == etatStable)
    return;                           // rien de nouveau

  etatStable = lecture;
  if (etatStable == LOW)              // front descendant = un appui
    rdvCompterClic();
}

void rdvCompterClic() {
  if (!actif)
    return;                           // aucun rendez-vous ouvert : appui ignore
  nbClics++;
  dernierAppui = millis();
  digitalWrite(BROCHE_TEMOIN, LOW);   // bref clignotement : l'appui est compte
  debutFlash = millis();
}

/* La salve est close quand le bouton est reste tranquille assez
 * longtemps : on envoie alors son nombre d'appuis a Qt. */
void rdvEnvoyerSalve() {
  if (nbClics == 0)
    return;
  if (millis() - dernierAppui < FIN_DE_SALVE)
    return;

  Serial.print("RDV;CLIC;");
  Serial.println(nbClics);
  nbClics = 0;
}

void rdvMajTemoin() {
  if (debutFlash == 0)
    return;
  if (millis() - debutFlash < DUREE_FLASH)
    return;
  debutFlash = 0;
  digitalWrite(BROCHE_TEMOIN, actif ? HIGH : LOW);
}
