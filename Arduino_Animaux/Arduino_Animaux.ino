// =====================================================================
//  ARDUINO - Module ANIMAUX : capteur de temperature DHT11 (+ 2 LED)
//  Dossier de sketch du binome Animaux : Arduino_Animaux/Arduino_Animaux.ino
//
//  L'Arduino ne decide RIEN : il mesure et envoie. Tout le metier
//  (seuils par espece, Normale / Fievre / Hypothermie, base Oracle) est dans Qt.
//
//  Prefixe des messages : TEMP
//   Arduino -> Qt : TEMP;temperature;humidite     (toutes les 2 s)
//                   TEMP;ERR                      (capteur illisible)
//   Qt -> Arduino : TEMP;READ                     (mesure immediate)
//                   TEMP;ETAT;NORMALE | FIEVRE | HYPOTHERMIE | OFF   (pilote les LED)
//
//  Cablage : DHT11 DATA -> D2 | LED blanche -> D7 | LED rouge -> D8
//            (resistance 220 ohms en serie avec chaque LED) | LED integree -> D13
//  Vitesse serie : 9600 (identique a la classe Arduino de Qt)
// =====================================================================

const int PIN_DHT = 2;
const int PIN_LED_WHITE = 7;   // blanche : temperature NORMALE (fixe)
const int PIN_LED_RED   = 8;   // rouge   : temperature PAS normale = FIEVRE ou HYPOTHERMIE (fixe)
const int PIN_LED_BOARD = 13;  // LED integree de l'Uno, suit la rouge

enum EtatLed { LED_OFF, LED_NORMALE, LED_FIEVRE, LED_HYPOTHERMIE };
EtatLed etatLed = LED_OFF;     // impose par Qt
String messageQt = "";         // ligne en cours de reception

// Lecture brute du DHT11 (protocole 1 fil). Retourne false si la trame est invalide.
bool readDht11Raw(float &tempOut, float &humOut) {
  uint8_t data[5] = {0, 0, 0, 0, 0};

  pinMode(PIN_DHT, OUTPUT);
  digitalWrite(PIN_DHT, LOW);
  delay(20);
  digitalWrite(PIN_DHT, HIGH);
  delayMicroseconds(40);
  pinMode(PIN_DHT, INPUT_PULLUP);

  unsigned long timeout = 100000;
  unsigned long t0 = micros();
  while (digitalRead(PIN_DHT) == HIGH) {
    if (micros() - t0 > timeout) return false;
  }

  t0 = micros();
  while (digitalRead(PIN_DHT) == LOW) {
    if (micros() - t0 > timeout) return false;
  }

  t0 = micros();
  while (digitalRead(PIN_DHT) == HIGH) {
    if (micros() - t0 > timeout) return false;
  }

  for (int i = 0; i < 40; i++) {
    t0 = micros();
    while (digitalRead(PIN_DHT) == LOW) {
      if (micros() - t0 > timeout) return false;
    }

    unsigned long highStart = micros();
    while (digitalRead(PIN_DHT) == HIGH) {
      if (micros() - highStart > timeout) return false;
    }

    unsigned long highDur = micros() - highStart;
    if (highDur > 45) {
      data[i / 8] |= (1 << (7 - (i % 8)));
    }
  }

  uint8_t sum = data[0] + data[1] + data[2] + data[3];
  if (sum != data[4]) return false;

  humOut  = (float)data[0] + (float)data[1] * 0.1f;
  tempOut = (float)data[2] + (float)data[3] * 0.1f;
  return true;
}

// OUTPUT : Arduino -> Qt  (la valeur brute, sans interpretation)
void envoyerMesure() {
  float tempC = 0.0f;
  float hum   = 0.0f;

  if (!readDht11Raw(tempC, hum)) {
    Serial.println("TEMP;ERR");
    return;
  }
  Serial.print("TEMP;");
  Serial.print(tempC, 1);
  Serial.print(";");
  Serial.println(hum, 1);
}

// LED selon l'etat demande par Qt : blanche si normale, rouge si pas normale (fievre ou hypothermie)
void majLeds() {
  bool blanche = false, rouge = false;

  switch (etatLed) {
    case LED_NORMALE:      blanche = true;  break;
    case LED_FIEVRE:       rouge   = true;  break;
    case LED_HYPOTHERMIE:  rouge   = true;  break;
    default: break;
  }
  digitalWrite(PIN_LED_WHITE, blanche ? HIGH : LOW);
  digitalWrite(PIN_LED_RED,   rouge   ? HIGH : LOW);
  digitalWrite(PIN_LED_BOARD, rouge   ? HIGH : LOW);
}

// INPUT : Qt -> Arduino
void traiterMessageQt(String m) {
  if (m == "TEMP;READ") {
    envoyerMesure();
  } else if (m == "TEMP;ETAT;NORMALE") {
    etatLed = LED_NORMALE;
  } else if (m == "TEMP;ETAT;FIEVRE") {
    etatLed = LED_FIEVRE;
  } else if (m == "TEMP;ETAT;HYPOTHERMIE") {
    etatLed = LED_HYPOTHERMIE;
  } else if (m == "TEMP;ETAT;OFF") {
    etatLed = LED_OFF;
  }
}

// Lit une ligne complete envoyee par Qt (sans bloquer)
void lireQt() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\n') {
      messageQt.trim();
      traiterMessageQt(messageQt);
      messageQt = "";
    } else if (c != '\r') {
      messageQt += c;
    }
  }
}

void setup() {
  Serial.begin(9600);

  pinMode(PIN_LED_WHITE, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_BOARD, OUTPUT);

  // petit test des LED au demarrage
  digitalWrite(PIN_LED_WHITE, HIGH);
  digitalWrite(PIN_LED_RED, HIGH);
  delay(250);
  digitalWrite(PIN_LED_WHITE, LOW);
  digitalWrite(PIN_LED_RED, LOW);
}

void loop() {
  lireQt();
  majLeds();

  static unsigned long lastReadMs = 0;
  if (millis() - lastReadMs >= 2000) {
    lastReadMs = millis();
    envoyerMesure();
  }
}
