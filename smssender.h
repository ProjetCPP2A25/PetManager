#ifndef SMSSENDER_H
#define SMSSENDER_H

#include <QObject>
#include <QString>

class QNetworkAccessManager;

// Envoi de SMS via l'API REST de Twilio.
// Les identifiants ne sont JAMAIS écrits dans le code (le dépôt Git est partagé) :
//   variables d'environnement  TWILIO_ACCOUNT_SID, TWILIO_AUTH_TOKEN, TWILIO_FROM
//   (ou, à défaut, QSettings("PetManager","PetManager") : sms/sid, sms/token, sms/from)
// Numéro qui reçoit le code : QSettings sms/destinataire (par défaut +21625625744).
class SmsSender : public QObject
{
    Q_OBJECT
public:
    explicit SmsSender(QObject *parent = nullptr);

    static bool estConfigure();
    static QString numeroDestinataire();
    static QString masquer(const QString &numero);   // "+216*****744"

    void envoyer(const QString &numero, const QString &texte);

signals:
    void envoye();
    void echec(const QString &raison);

private:
    QNetworkAccessManager *m_reseau = nullptr;
};

#endif // SMSSENDER_H
