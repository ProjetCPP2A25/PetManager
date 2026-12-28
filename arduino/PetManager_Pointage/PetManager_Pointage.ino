/*
 * PetManager - Lecture de la carte RFID d'un employé (un seul composant : le module RC522)
 *
 * Scénario :
 *   1. Le système RFID est initialisé
 *   2. L'employé présente sa carte devant le lecteur RC522
 *   3. Le lecteur détecte la carte et récupère son UID
 *   4. L'Arduino lit l'identifiant et l'affiche sur le Moniteur série (9600 bauds)
 *   5. L'application Qt utilise cet UID pour identifier l'employé dans la base de données
 *      (ligne envoyée : POINTAGE;<UID>)
 *
 * Bibliothèque : "MFRC522" (Gestionnaire de bibliothèques)
 *
 * Câblage RC522 -> Arduino UNO (le module s'alimente en 3,3 V, JAMAIS en 5 V) :
 *   SDA (SS) -> D10      SCK -> D13      MOSI -> D11      MISO -> D12
 *   RST      -> D9       GND -> GND      3.3V -> 3.3V     (IRQ : non connecté)
 */

#include <SPI.h>
#include <MFRC522.h>

#define PIN_SS  10
#define PIN_RST 9

MFRC522 lecteur(PIN_SS, PIN_RST);

String dernierUid = "";
unsigned long dernierPassage = 0;

void setup() {
  Serial.begin(9600);
  SPI.begin();
  lecteur.PCD_Init();                                   // 1. initialisation du lecteur
  Serial.println("RFID initialise : presentez une carte");
}

void loop() {
  // 2-3. une carte est-elle présente et lisible ?
  if (!lecteur.PICC_IsNewCardPresent() || !lecteur.PICC_ReadCardSerial()) {
    return;
  }

  // UID en hexadécimal, par exemple DEADBEEF
  String uid = "";
  for (byte i = 0; i < lecteur.uid.size; i++) {
    if (lecteur.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(lecteur.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();

  // Anti-rebond : la même carte n'est pas relue pendant 2 secondes
  if (uid != dernierUid || millis() - dernierPassage > 2000) {
    Serial.print("UID : ");
    Serial.println(uid);                                // 4. affichage sur le Moniteur série
    Serial.print("POINTAGE;");
    Serial.println(uid);                                // 5. ligne lue par l'application Qt
    dernierUid = uid;
    dernierPassage = millis();
  }

  lecteur.PICC_HaltA();
  lecteur.PCD_StopCrypto1();
}
