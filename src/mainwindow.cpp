#include "mainwindow.h"
#include "widgets.h"
#include "workspace.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedLayout>
#include <QStyleFactory>
#include <QVBoxLayout>

void applyWindowsStyle()
{
    if (auto* style = QStyleFactory::create("windows11"))
        QApplication::setStyle(style);
}

MainWindow::MainWindow(Journal& journal) : journal_(journal)
{
    setWindowTitle("Электронный журнал успеваемости");
    resize(960, 600);
    layout_ = new QStackedLayout(this);
    showLogin();
}

void MainWindow::replacePage(QWidget* page)
{
    auto* old = layout_->currentWidget();
    layout_->addWidget(page);
    layout_->setCurrentWidget(page);
    if (!old) return;
    layout_->removeWidget(old);
    old->deleteLater();
}

void MainWindow::showLogin()
{
    auto* page = new QWidget;
    auto* box = new QVBoxLayout(page);
    auto* panel = new QWidget;
    auto* form = new QFormLayout(panel);
    auto* login = new QLineEdit;
    auto* password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    login->setMinimumWidth(200);
    auto* button = new QPushButton("Войти");
    auto* error = new QLabel;
    form->addRow("Логин", login);
    form->addRow("Пароль", password);
    form->addRow(QString(), button);
    form->addRow(error);
    box->addWidget(panel, 1, Qt::AlignCenter);

    const auto signIn = [this, login, password, error] {
        perform(this, [this, login, password, error] {
            if (journal_.signIn(login->text(), password->text()))
                openWorkspace();
            else
                error->setText("Неверный логин или пароль.");
        });
    };
    connect(button, &QPushButton::clicked, page, signIn);
    connect(password, &QLineEdit::returnPressed, page, signIn);
    connect(login, &QLineEdit::returnPressed, page, [password] { password->setFocus(); });
    workspace_ = nullptr;
    replacePage(page);
    login->setFocus();
}

void MainWindow::openWorkspace()
{
    workspace_ = createWorkspace(journal_, [this] {
        journal_.signOut();
        showLogin();
    });
    replacePage(workspace_);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (workspace_ && !workspace_->canLeave())
        event->ignore();
    else
        QWidget::closeEvent(event);
}
