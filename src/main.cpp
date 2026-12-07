#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("QtFileManager"));
    QApplication::setOrganizationName(QStringLiteral("QtFileManager"));
    QApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    QApplication::setApplicationDisplayName(QStringLiteral("Qt File Manager"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/qfilemanager.png")));
    QGuiApplication::setDesktopFileName(QStringLiteral("qfilemanager")); // matches the .desktop file

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Fast cross-platform file manager"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("path"), QStringLiteral("Folder to open"));
    parser.process(app);

    // Empty = restore the previous session (tabs, split view).
    const QString start = parser.positionalArguments().value(0);
    MainWindow window(start);
    window.show();
    return app.exec();
}
