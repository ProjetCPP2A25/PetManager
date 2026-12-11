#ifndef ARDUINO_H
#define ARDUINO_H

#include <QtSerialPort/QSerialPort>      // echange des donnees sur la liaison serie
#include <QtSerialPort/QSerialPortInfo>  // informations sur les ports disponibles
#include <QDebug>

class Arduino
{
public:
    Arduino();
    int connect_arduino();               // connecte le PC a l'Arduino
    int close_arduino();                 // ferme la connexion
    void write_to_arduino(QByteArray);   // envoie des donnees vers l'Arduino (OUTPUT)
    QByteArray read_from_arduino();      // recoit les donnees de l'Arduino (INPUT)
    QSerialPort* getserial();
    QString getarduino_port_name();

private:
    QSerialPort *serial;
    static const quint16 arduino_uno_vendor_id = 9025;
    static const quint16 arduino_uno_producy_id = 67;
    QString arduino_port_name;
    bool arduino_is_available;
    QByteArray data;
};

#endif // ARDUINO_H
