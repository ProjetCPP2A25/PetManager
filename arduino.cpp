#include "arduino.h"

Arduino::Arduino()
{
    data = "";
    arduino_port_name = "";
    arduino_is_available = false;
    serial = new QSerialPort;
}

QString Arduino::getarduino_port_name()
{
    return arduino_port_name;
}

QSerialPort* Arduino::getserial()
{
    return serial;
}

int Arduino::connect_arduino()
{
    // recherche du port sur lequel la carte Arduino (vendor id 9025) est connectee
    foreach (const QSerialPortInfo &serial_port_info, QSerialPortInfo::availablePorts()) {
        if (serial_port_info.hasVendorIdentifier() && serial_port_info.hasProductIdentifier()) {
            if (serial_port_info.vendorIdentifier() == arduino_uno_vendor_id
                && serial_port_info.productIdentifier() == arduino_uno_producy_id) {
                arduino_is_available = true;
                arduino_port_name = serial_port_info.portName();
            }
        }
    }

    /* Carte clone (puce CH340) : son identifiant USB n'est pas celui de
     * l'Uno officiel, et Windows lui attribue un numero de COM different
     * a chaque branchement. La boucle ci-dessus ne la retient donc pas.
     * On se rabat sur le premier port serie qui soit un vrai peripherique
     * USB : les ports virtuels (Bluetooth, modems) n'ont pas
     * d'identifiant de fabricant et sont ainsi ecartes. */
    if (!arduino_is_available) {
        foreach (const QSerialPortInfo &info, QSerialPortInfo::availablePorts()) {
            if (info.hasVendorIdentifier()) {
                arduino_is_available = true;
                arduino_port_name = info.portName();
                qDebug() << "carte non officielle, port retenu :" << arduino_port_name
                         << "| fabricant :" << info.vendorIdentifier();
                break;
            }
        }
    }

    qDebug() << "arduino_port_name is :" << arduino_port_name;

    if (arduino_is_available) {
        serial->setPortName(arduino_port_name);
        if (serial->open(QSerialPort::ReadWrite)) {
            serial->setBaudRate(QSerialPort::Baud9600);
            serial->setDataBits(QSerialPort::Data8);
            serial->setParity(QSerialPort::NoParity);
            serial->setStopBits(QSerialPort::OneStop);
            serial->setFlowControl(QSerialPort::NoFlowControl);
            qDebug() << "port ouvert :" << arduino_port_name;
            return 0;
        }
        /* L'ouverture a echoue. Sans ce message on ne sait pas pourquoi :
         * PermissionError = le port est deja pris par un autre programme,
         * DeviceNotFoundError = le port n'existe plus (carte debranchee). */
        qDebug() << "ECHEC ouverture" << arduino_port_name
                 << "| code :" << serial->error()
                 << "| cause :" << serial->errorString();
        return 1;
    }
    return -1;
}

int Arduino::close_arduino()
{
    if (serial->isOpen()) {
        serial->close();
        return 0;
    }
    return 1;
}

QByteArray Arduino::read_from_arduino()
{
    if (serial->isReadable()) {
        data = serial->readAll();
    } else {
        data.clear();
    }
    return data;
}

void Arduino::write_to_arduino(QByteArray d)
{
    if (serial->isWritable()) {
        serial->write(d);
    } else {
        qDebug() << "Couldn't write to serial!";
    }
}
