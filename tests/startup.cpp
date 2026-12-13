#define main journalMain
#include "main.cpp"
#undef main

#include <QTimer>

int startForTest(int argc, char** argv)
{
    // Close the real window once startup is done
    qAddPreRoutine([] {
        QTimer::singleShot(0, [] {
            for (auto* window : QApplication::topLevelWidgets()) {
                if (window->isVisible())
                    window->close();
            }
        });
    });
    return journalMain(argc, argv);
}
