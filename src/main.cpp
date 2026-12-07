#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("QtFileManager"));
    QApplication::setOrganizationName(QStringLiteral("QtFileManager"));
    QApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Fast cross-platform file manager"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("path"), QStringLiteral("Folder to open"));
    parser.process(app);

    const QString start = parser.positionalArguments().value(0, QDir::homePath());
    MainWindow window(start);
    window.show();
    return app.exec();
}
