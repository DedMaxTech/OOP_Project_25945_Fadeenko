#include "journal.h"
#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QMessageBox>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("GradeJournal");
    applyWindowsStyle();

    try {
        Journal journal(QDir(QApplication::applicationDirPath()).filePath("journal.sqlite"));
        MainWindow window(journal);
        window.show();
        return app.exec();
    } catch (const std::exception& error) {
        QMessageBox::critical(nullptr, "Не удалось открыть журнал", QString::fromUtf8(error.what()));
        return 1;
    }
}
