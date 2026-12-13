#pragma once

#include <QWidget>

class Journal;
class QStackedLayout;
class Workspace;

/// Shows login or journal tabs
class MainWindow : public QWidget {
public:
    explicit MainWindow(Journal& journal);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void showLogin();
    void openWorkspace();
    void replacePage(QWidget* page);

    Journal& journal_;
    QStackedLayout* layout_;
    Workspace* workspace_ = nullptr;
};

void applyWindowsStyle();
