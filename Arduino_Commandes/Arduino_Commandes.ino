// =====================================================================
//  MODULE COMMANDES - croquis autonome (branche GestionCommandes)
//
//  Sur la branche d'integration, l'onglet « commande » cohabite avec celui
//  du module Stock dans le croquis Arduino_Stock_Commandes. Ici le module
//  est seul : ce fichier fournit ce que l'onglet commun fournissait —
//  l'ecran, afficher(), setup() et loop() — sans rien changer a
//  commande.ino, qui est repris tel quel.
//
//  CABLAGE : ecran LCD 16x2 avec module I2C (PCF8574, adresse 0x27)
//
//      SDA  ----->  A4            VCC  ----->  5V
//      SCL  ----->  A5            GND  ----->  GND
//
//  Quatre fils au lieu de seize : le module I2C fait l'intermediaire.
//  Si rien ne s'affiche alors que le retroeclairage est allume, tourner
//  la petite vis bleue du module : c'est le contraste.
//
//  Bibliotheque a installer : « LiquidCrystal I2C » (Frank de Brabander)
//
//  DIALOGUE AVEC Qt (9600 bauds, une ligne terminee par \n)
//    CMD;TOT;<ligne1>;<ligne2>          total des commandes livrees
//    CMD;DET;<l1>;...;<l8>              details d'une commande livree
//    CMD;STK                            l'utilisateur est passe au Stock
//    CMD;OFF                            veille
// =====================================================================

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);

String messageQt = "";                // ligne en cours de reception

void setup() {
  Serial.begin(9600);                 // meme vitesse que la classe Arduino de Qt
  lcd.init();
  lcd.backlight();
  afficher("PetManager", "Module Commandes");
}

void loop() {
  lireQt();                           // INPUT  : messages Qt -> carte
  rafraichirCommande();               // onglet commande : rotation des pages
}

/* Les deux lignes de l'ecran, completees par des espaces pour effacer ce
 * qui restait de l'affichage precedent. */
void afficher(const String &ligne1, const String &ligne2) {
  lcd.setCursor(0, 0);
  lcd.print((ligne1 + "                ").substring(0, 16));
  lcd.setCursor(0, 1);
  lcd.print((ligne2 + "                ").substring(0, 16));
}

/* Sur la branche d'integration, cette fonction appartient a l'onglet du
 * module Stock, a qui l'ecran est rendu. Le module Commandes etant seul
 * ici, elle se contente d'un ecran de repos. */
void stockAccueil() {
  afficher("PetManager", "Module Stock");
}

// Lit une ligne complete envoyee par Qt
void lireQt() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      traiterMessageQt(messageQt);
      messageQt = "";
    } else if (c != '\r') {
      messageQt += c;
    }
  }
}

/* Seuls les messages « CMD; » concernent ce module. Les autres s'adressent
 * aux cartes des autres modules : on les laisse passer. */
void traiterMessageQt(String m) {
  if (m.startsWith("CMD;"))
    traiterCommande(m);
}
