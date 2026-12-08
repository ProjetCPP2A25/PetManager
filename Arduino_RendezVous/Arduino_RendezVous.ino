// =====================================================================
//  MODULE RENDEZ-VOUS - carte Arduino dediee (atelier 4)
//
//  Cette carte est independante de celle du binome Stock / Commandes :
//  elle a son propre dossier, son propre sketch et son propre port USB.
//  Elle ne traite que les messages qui commencent par "RDV;".
//
//  CABLAGE : un seul composant, un bouton poussoir.
//
//          bouton broche 1  ----->  D2
//          bouton broche 2  ----->  GND
//
//  Aucune resistance n'est necessaire : INPUT_PULLUP active la
//  resistance de tirage interne de l'Uno. Le bouton relache laisse
//  donc D2 a HIGH, et l'appui le tire a LOW.
//
//  La LED deja soudee sur la carte (D13) sert de temoin :
//      allumee  -> un rendez-vous est ouvert dans l'application
//      eteinte  -> le bouton ne sert a rien pour l'instant
//      un bref clignotement a chaque appui compte
//
//  DIALOGUE AVEC Qt (9600 bauds, une ligne terminee par \n) :
//      Qt    -> carte   RDV;ON       un rendez-vous est affiche
//                       RDV;OFF      aucun : le bouton est ignore
//      carte -> Qt      RDV;CLIC;n   n appuis comptes dans la meme salve
//
//  La carte ne connait ni les statuts ni les motifs : elle compte les
//  appuis, et c'est Qt qui en deduit le statut, par la methode metier
//  Rendezvous::statutSelonClics(motif, nbClics).
// =====================================================================

String messageQt = "";                // ligne en cours de reception

void setup() {
  Serial.begin(9600);                 // meme vitesse que la classe Arduino de Qt
  rdvSetup();                         // broches du bouton et du temoin

  /* Temoin de demarrage : cette ligne s'affiche dans le moniteur serie et
   * dans la console de Qt des que la carte redemarre. Si on ne la voit
   * nulle part, le probleme est avant le croquis (port, vitesse, cable).
   * Elle ne commence pas par "RDV;" : Qt la journalise et l'ignore. */
  Serial.println("# Carte RendezVous prete");
}

void loop() {
  lireQt();                           // INPUT  : messages Qt -> carte
  rdvLoop();                          // bouton, temoin, envoi des salves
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

// Seuls les messages "RDV;" nous concernent. Les autres ("CMD;", "PROD;",
// ...) s'adressent a la carte Stock / Commandes : on les laisse passer
// sans rien en faire.
void traiterMessageQt(String m) {
  if (m.startsWith("RDV;"))
    rdvTraiterMessage(m);
}
