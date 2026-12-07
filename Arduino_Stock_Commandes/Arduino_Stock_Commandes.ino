// ===================== PARTIE COMMUNE =====================
#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

/* Ecran 16x2 avec module I2C : quatre fils seulement.
 *   GND -> GND      VCC -> 5V      SDA -> A4      SCL -> A5
 * A4 et A5 sont imposees : c'est le bus I2C materiel de l'Uno, aucune autre
 * paire ne fonctionne. Le clavier du module Stock occupe D2 a D9, il n'y a
 * donc aucun conflit.
 * Si l'ecran reste vide apres reglage du contraste, remplacer 0x27 par 0x3F. */
LiquidCrystal_I2C lcd(0x27, 16, 2);   // ecran partage (SDA -> A4, SCL -> A5)

String messageQt = "";                // ligne recue de Qt

void setup() {
  Serial.begin(9600);                 // meme vitesse que la classe Arduino de Qt
  lcd.init();
  lcd.backlight();
  stockAccueil();
}

void loop() {
  lireQt();                           // OUTPUT : messages Qt -> Arduino
  stockLoop();                        // module Stock : clavier
  rafraichirCommande();               // module Commandes : rotation des pages (sans delay)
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

// Envoie chaque message a la bonne partie selon son debut
void traiterMessageQt(String m) {
  if (m.startsWith("CMD;")) {
    traiterCommande(m);               // module Commandes
  } else {
    stockTraiterReponse(m);           // module Stock
  }
}

// Affichage sur l'ecran LCD (utilisable par vous deux)
void afficher(String l1, String l2) {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(l1.substring(0, 16));
  lcd.setCursor(0, 1); lcd.print(l2.substring(0, 16));
}
