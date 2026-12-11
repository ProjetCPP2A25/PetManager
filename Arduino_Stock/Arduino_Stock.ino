// ===================== MODULE STOCK : PROGRAMME ARDUINO =====================
// Scenario : le responsable du stock saisit un produit livre sur le clavier 4x4.
// INPUT  (Arduino -> Qt) : PROD;id;nom;type;qte;seuil;prix;JJMMAAAA;emplacement
//                          CHERCHE;id
// OUTPUT (Qt -> Arduino) : OK | ALERTE | ERR;message | INFO;nom;qte | INCONNU
//
// Cablage :
//   Clavier 4x4 : lignes D9 D8 D7 D6, colonnes D5 D4 D3 D2
//   Ecran LCD I2C : GND -> GND, VCC -> 5V, SDA -> A4, SCL -> A5
// Bibliotheques : Keypad (Mark Stanley) + LiquidCrystal_I2C
#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);   // si l'ecran reste vide : essayer 0x3F
String messageQt = "";                // ligne recue de Qt

void setup() {
  Serial.begin(9600);                 // meme vitesse que la classe Arduino de Qt
  lcd.init();
  lcd.backlight();
  stockAccueil();
}

void loop() {
  lireQt();                           // OUTPUT : messages Qt -> Arduino
  stockLoop();                        // INPUT  : clavier -> Qt
}

// Lit une ligne complete envoyee par Qt
void lireQt() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      stockTraiterReponse(messageQt);
      messageQt = "";
    } else if (c != '\r') {
      messageQt += c;
    }
  }
}

// Affichage sur l'ecran LCD (2 lignes de 16 caracteres)
void afficher(String l1, String l2) {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(l1.substring(0, 16));
  lcd.setCursor(0, 1); lcd.print(l2.substring(0, 16));
}
