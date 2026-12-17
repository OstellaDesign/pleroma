/*
 * PLEROMA C++ EDITION -- Entry Point
 * Complex-plane fractal cartography. 23 presets across Axiom / Fractura /
 * Radix / Exotica families. Real-time compute with OpenMP + SSAA.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 * AUTHOR: Star Seeker
 */

#include <QApplication>
#include <QIcon>
#include <QDebug>
#include "armistice/armistice_runtime.h"

#ifdef QT_STATICPLUGIN
#include <QtPlugin>
Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin)
Q_IMPORT_PLUGIN(QModernWindowsStylePlugin)
Q_IMPORT_PLUGIN(QICOPlugin)
#endif

#include "solutor_studio.h"
#include "armistice/armistice_launcher.h"
#include "armistice/armistice_theme.h"
#include "armistice/armistice_logging.h"

class SolutorLauncher : public ArmisticeLauncher {
public:
    SolutorLauncher() : ArmisticeLauncher(
        "ARMISTICE // PLEROMA",
        "COMPLEX PLANE CARTOGRAPHY v1.0",
        "SOLUTOR",
        "[1] INITIALIZE SEQUENCE"
    ) {}

    void launchAction() override {
        emit launched(QString());
        close();
    }
};

int main(int argc, char *argv[]) {
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    app.setApplicationName("Pleroma");
    app.setOrganizationName("Armistice");
    if (!Armistice::Runtime::initialize(QStringLiteral("pleroma"))) {
        qCritical().noquote() << Armistice::Runtime::error();
        return 2;
    }
    app.setWindowIcon(QIcon(QStringLiteral(":/pleroma/pleroma.ico")));
    app.setStyleSheet(Armistice::mundaneCss());
    Armistice::Logger::init("PLEROMA");

    auto *launcher = new SolutorLauncher;

    QObject::connect(launcher, &ArmisticeLauncher::launched,
                     [](const QString &) {
        auto *studio = new SolutorStudio;
        studio->show();
    });

    launcher->show();
    return app.exec();
}
