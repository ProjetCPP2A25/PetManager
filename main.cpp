#include "employespage.h"
#include "connexionpage.h"
#include "authmanager.h"
#include "connection.h"

#include <QApplication>
#include <QMessageBox>
#include <QPalette>
#include <QStyleFactory>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QApplication::setApplicationName("Pet Manager");

    a.setStyle(QStyleFactory::create("Fusion"));
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#F4F8F8"));
    palette.setColor(QPalette::WindowText, QColor("#2D3436"));
    palette.setColor(QPalette::Base, QColor("#FFFFFF"));
    palette.setColor(QPalette::AlternateBase, QColor("#F4F8F8"));
    palette.setColor(QPalette::ToolTipBase, QColor("#FFFFFF"));
    palette.setColor(QPalette::ToolTipText, QColor("#2D3436"));
    palette.setColor(QPalette::Text, QColor("#2D3436"));
    palette.setColor(QPalette::Button, QColor("#FFFFFF"));
    palette.setColor(QPalette::ButtonText, QColor("#2D3436"));
    palette.setColor(QPalette::BrightText, QColor("#FFFFFF"));
    palette.setColor(QPalette::Link, QColor("#2A8C82"));
    palette.setColor(QPalette::Highlight, QColor("#2A8C82"));
    palette.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    a.setPalette(palette);

    // Connexion Oracle (source de données ODBC "petmanager_conn", voir connection.cpp)
    if (!Connection::createInstance().createConnection()) {
        QMessageBox::critical(nullptr, "Erreur de connexion",
                              "Impossible de se connecter à la base Oracle.\n"
                              "Vérifiez la source de données ODBC « petmanager_conn » "
                              "ainsi que l'utilisateur et le mot de passe dans connection.cpp.");
        return 1;
    }

    // 1) Interface de connexion (avec "Mot de passe oublié")
    ConnexionPage login;
    login.setWindowTitle("Pet Manager - Connexion");
    login.resize(1100, 700);

    // 2) Après connexion : page de gestion des employés
    QObject::connect(&login, &ConnexionPage::connexionReussie, &login, [&login](const QString &utilisateur) {
        AuthManager::connecter(utilisateur);
        auto *employes = new EmployesPage;
        employes->setAttribute(Qt::WA_DeleteOnClose);
        employes->setWindowTitle("Pet Manager - Employés");
        employes->resize(1280, 800);
        employes->show();
        login.hide();
    });

    login.show();
    return a.exec();
}
