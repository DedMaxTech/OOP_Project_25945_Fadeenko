#include "workspace.h"
#include "roles.h"
#include "widgets.h"

#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>

#include <stdexcept>

Workspace::Workspace(Journal& journal, const std::function<void()>& logout) : journal_(journal)
{
    auto* layout = new QVBoxLayout(this);
    pages_ = new QTabWidget;
    auto* profile = new QWidget;
    auto* bar = new QHBoxLayout(profile);
    bar->setContentsMargins(0, 0, 0, 0);
    const auto account = journal.account();
    auto* name = new QLabel;
    name->setTextFormat(Qt::PlainText);
    name->setText(name->fontMetrics().elidedText(account.name, Qt::ElideRight, 200));
    name->setToolTip(QString("%1: %2").arg(roleLabel(account.role), account.name));
    auto* exit = new QPushButton("Выйти");
    bar->addWidget(name);
    bar->addWidget(exit);
    pages_->setCornerWidget(profile);
    layout->addWidget(pages_);
    connect(exit, &QPushButton::clicked, this, [this, logout] {
        if (canLeave())
            perform(this, logout);
    });
    connect(pages_, &QTabWidget::currentChanged, this, [this](int index) {
        if (index >= 0 && refresh_.at(index))
            perform(this, refresh_.at(index));
    });
}

bool Workspace::canLeave()
{
    return true;
}

void Workspace::addPage(const QString& label, QWidget* page, const std::function<void()>& refresh)
{
    const QSignalBlocker quiet(pages_);
    refresh_.append(refresh);
    pages_->addTab(page, label);
}

void Workspace::refreshFirstTab()
{
    perform(this, refresh_.first());
}

Workspace* createWorkspace(Journal& journal, const std::function<void()>& logout)
{
    switch (journal.account().role) {
    case Role::Director: return new DirectorWorkspace(journal, logout);
    case Role::Teacher: return new TeacherWorkspace(journal, logout);
    case Role::Student: return new StudentWorkspace(journal, logout);
    }
    throw std::runtime_error("Неизвестная роль.");
}
