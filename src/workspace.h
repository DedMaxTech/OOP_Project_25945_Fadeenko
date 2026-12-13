#pragma once

#include "journal.h"

#include <QWidget>

#include <functional>

class QTabWidget;

/// Tabs shared by all three roles
class Workspace : public QWidget {
public:
    Workspace(Journal& journal, const std::function<void()>& logout);
    /// Check for unsaved marks before leaving
    virtual bool canLeave();

protected:
    void addPage(const QString& label, QWidget* page, const std::function<void()>& refresh = {});
    void refreshFirstTab();
    Journal& journal_;

private:
    QTabWidget* pages_;
    QList<std::function<void()>> refresh_;
};

/// Simple factory: picks tabs by role
Workspace* createWorkspace(Journal& journal, const std::function<void()>& logout);
