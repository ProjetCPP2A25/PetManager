#include "smssender.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString lire(const char *variableEnv, const char *cleSettings)
{
    const QString env = qEnvironmentVariable(variableEnv).trimmed();
    if (!env.isEmpty())
        return env;
    QSettings s("PetManager", "PetManager");
    return s.value(QString::fromLatin1(cleSettings)).toString().trimmed();
}

} // namespace

SmsSender::SmsSender(QObject *parent)
    : QObject(parent), m_reseau(new QNetworkAccessManager(this))
{
}

bool SmsSender::estConfigure()
{
    return !lire("TWILIO_ACCOUNT_SID", "sms/sid").isEmpty()
        && !lire("TWILIO_AUTH_TOKEN", "sms/token").isEmpty()
        && !lire("TWILIO_FROM", "sms/from").isEmpty();
}

QString SmsSender::numeroDestinataire()
{
    QSettings s("PetManager", "PetManager");
    const QString n = s.value("sms/destinataire").toString().trimmed();
    return n.isEmpty() ? QStringLiteral("+21625625744") : n;
}

QString SmsSender::masquer(const QString &numero)
{
    if (numero.size() <= 7)
        return numero;
    return numero.left(4) + QString(numero.size() - 7, QChar('*')) + numero.right(3);
}

void SmsSender::envoyer(const QString &numero, const QString &texte)
{
    const QString sid = lire("TWILIO_ACCOUNT_SID", "sms/sid");
    const QString token = lire("TWILIO_AUTH_TOKEN", "sms/token");
    const QString from = lire("TWILIO_FROM", "sms/from");
    if (sid.isEmpty() || token.isEmpty() || from.isEmpty()) {
        emit echec(QStringLiteral("SMS non configuré"));
        return;
    }

    QNetworkRequest req(QUrl(QStringLiteral("https://api.twilio.com/2010-04-01/Accounts/%1/Messages.json").arg(sid)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    req.setRawHeader("Authorization", "Basic " + QStringLiteral("%1:%2").arg(sid, token).toUtf8().toBase64());
    req.setTransferTimeout(15000);

    QUrlQuery corps;
    corps.addQueryItem(QStringLiteral("To"), numero);
    corps.addQueryItem(QStringLiteral("From"), from);
    corps.addQueryItem(QStringLiteral("Body"), texte);

    QNetworkReply *reponse = m_reseau->post(req, corps.toString(QUrl::FullyEncoded).toUtf8());
    connect(reponse, &QNetworkReply::finished, this, [this, reponse]() {
        const int http = reponse->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reponse->readAll();
        const bool reseauOk = (reponse->error() == QNetworkReply::NoError);
        const QString erreurReseau = reponse->errorString();
        reponse->deleteLater();

        if (reseauOk && http >= 200 && http < 300) {
            emit envoye();
            return;
        }
        QString raison = QJsonDocument::fromJson(data).object().value(QStringLiteral("message")).toString();
        if (raison.isEmpty())
            raison = erreurReseau;
        emit echec(raison);
    });
}
