// ===================== PARTIE COMMUNE =====================
#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);   // ecran partage (SDA -> A4, SCL -> A5)
String messageQt = "";                // ligne recue de Qt

void setup() {
  Serial.begin(9600);                 // meme vitesse que la classe Arduino de Qt
  lcd.init();
  lcd.backlight();
  stockAccueil();
  // commandeSetup();                 // partie de ton amie (plus tard)
}

void loop() {
  lireQt();                           // OUTPUT : messages Qt -> Arduino
  stockLoop();                        // ta partie : clavier
  // commandeLoop();                  // partie de ton amie (plus tard)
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
    // traiterCommande(m);            // partie de ton amie (plus tard)
  } else {
    stockTraiterReponse(m);           // ta partie
  }
}

// Affichage sur l'ecran LCD (utilisable par vous deux)
void afficher(String l1, String l2) {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(l1.substring(0, 16));
  lcd.setCursor(0, 1); lcd.print(l2.substring(0, 16));
}
