#ifndef ARDUINOPOINTAGE_H
#define ARDUINOPOINTAGE_H

#include <QObject>
#include <QByteArray>

class QSerialPort;
class QTimer;

// Lit le port série de l'Arduino (lecteur RFID RC522).
// Ligne reçue : "POINTAGE;<UID de la carte>"  -> identifie l'employé et enregistre l'entrée / sortie.
// Port : QSettings("PetManager","PetManager") arduino/port (ex. "COM3"), sinon détection automatique.
class ArduinoPointage : public QObject
{
    Q_OBJECT
public:
    explicit ArduinoPointage(QObject *parent = nullptr);
    bool estConnecte() const;

signals:
    void message(const QString &texte);                             // résultat du pointage (pour l'affichage)
    void connectedChanged(bool connecte);

private slots:
    void tenterConnexion();
    void lireDonnees();
    void surErreur();

private:
    void traiterLigne(const QString &ligne);

    QSerialPort *m_port = nullptr;
    QTimer *m_timerReconnexion = nullptr;
    QByteArray m_tampon;
};

#endif // ARDUINOPOINTAGE_H
