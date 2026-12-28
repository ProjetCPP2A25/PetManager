#include "arduinopointage.h"
#include "pointagedao.h"

#ifdef HAS_SERIALPORT

#include <QDebug>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QSettings>
#include <QWidget>
#include <QTimer>

ArduinoPointage::ArduinoPointage(QObject *parent)
    : QObject(parent)
    , m_port(new QSerialPort(this))
    , m_timerReconnexion(new QTimer(this))
{
    connect(m_port, &QSerialPort::readyRead, this, &ArduinoPointage::lireDonnees);
    connect(m_port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError e) {
        if (e != QSerialPort::NoError)
            surErreur();
    });

    // L'Arduino peut être branché après le lancement : on réessaie toutes les 5 s
    connect(m_timerReconnexion, &QTimer::timeout, this, &ArduinoPointage::tenterConnexion);
    m_timerReconnexion->start(5000);
    tenterConnexion();
}

void ArduinoPointage::tenterConnexion()
{
    if (m_port->isOpen())
        return;

    QSettings s("PetManager", "PetManager");
    QString nomPort = s.value("arduino/port").toString().trimmed();

    if (nomPort.isEmpty()) {
        for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
            const QString desc = (info.description() + " " + info.manufacturer()).toLower();
            const bool arduino = desc.contains("arduino") || desc.contains("ch340")
                              || desc.contains("usb-serial") || desc.contains("usb serial")
                              || info.vendorIdentifier() == 0x2341 || info.vendorIdentifier() == 0x1A86;
            if (arduino) {
                nomPort = info.portName();
                break;
            }
        }
    }
    if (nomPort.isEmpty())
        return;

    m_port->setPortName(nomPort);
    m_port->setBaudRate(QSerialPort::Baud9600);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);

    if (m_port->open(QIODevice::ReadOnly)) {
        m_tampon.clear();
        qDebug() << "Arduino connecté sur" << nomPort;
        emit connectedChanged(true);
    }
}

void ArduinoPointage::surErreur()
{
    if (m_port->isOpen())
        m_port->close();           // le timer retentera la connexion
    emit connectedChanged(false);
}

void ArduinoPointage::lireDonnees()
{
    m_tampon += m_port->readAll();
    int fin;
    while ((fin = m_tampon.indexOf('\n')) >= 0) {
        const QString ligne = QString::fromUtf8(m_tampon.left(fin)).trimmed();
        m_tampon.remove(0, fin + 1);
        if (!ligne.isEmpty())
            traiterLigne(ligne);
    }
}

void ArduinoPointage::traiterLigne(const QString &ligne)
{
    qDebug() << "Arduino:" << ligne;
    const QStringList parties = ligne.split(';');
    if (parties.size() < 2 || parties.at(0) != QLatin1String("POINTAGE"))
        return;                    // autres lignes (messages de debug, carte refusée...) : ignorées

    const QString texte = PointageDAO::traiterCarte(parties.at(1), qobject_cast<QWidget *>(parent()));
    if (!texte.isEmpty())
        emit message(texte);
}

#else   // Module Qt Serial Port absent : le projet compile quand même, sans lecture de l'Arduino

#include <QDebug>

ArduinoPointage::ArduinoPointage(QObject *parent) : QObject(parent)
{
    qDebug() << "Qt Serial Port non installé : lecture de l'Arduino désactivée";
}
void ArduinoPointage::tenterConnexion() {}
void ArduinoPointage::lireDonnees() {}
void ArduinoPointage::surErreur() {}
void ArduinoPointage::traiterLigne(const QString &) {}

#endif

bool ArduinoPointage::estConnecte() const
{
#ifdef HAS_SERIALPORT
    return m_port && m_port->isOpen();
#else
    return false;
#endif
}
