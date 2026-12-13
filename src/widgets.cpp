#include "widgets.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedLayout>
#include <QTableWidget>
#include <QVBoxLayout>

#include <exception>

void perform(QWidget* owner, const std::function<void()>& action)
{
    try {
        action();
    } catch (const std::exception& error) {
        QMessageBox::warning(owner, "Электронный журнал", QString::fromUtf8(error.what()));
    }
}

void setChoices(QComboBox* box, const QList<NamedItem>& items)
{
    for (const auto& item : items)
        box->addItem(item.name, item.id);
}

int selectedId(const QTableWidget* table)
{
    const auto selected = table->selectedItems();
    return selected.isEmpty() ? 0 : selected.first()->data(Qt::UserRole).toInt();
}

void recordActions(QWidget* owner, QHBoxLayout* bar, QTableWidget* table,
                   const std::function<void(int)>& edit, const std::function<void(int)>& remove,
                   const QString& deleteText, bool editOnDoubleClick)
{
    auto* add = new QPushButton("Добавить");
    auto* change = new QPushButton("Изменить");
    auto* erase = new QPushButton("Удалить");
    bar->addWidget(add);
    bar->addWidget(change);
    bar->addWidget(erase);
    bar->addStretch();
    const auto update = [=] {
        const bool picked = selectedId(table) != 0;
        change->setEnabled(picked);
        erase->setEnabled(picked);
    };
    update();
    QObject::connect(table, &QTableWidget::itemSelectionChanged, owner, update);
    QObject::connect(add, &QPushButton::clicked, owner, [=] { perform(owner, [&] { edit(0); }); });
    const auto editSelected = [=] { perform(owner, [&] { edit(selectedId(table)); }); };
    QObject::connect(change, &QPushButton::clicked, owner, editSelected);
    if (editOnDoubleClick)
        QObject::connect(table, &QTableWidget::cellDoubleClicked, owner, editSelected);
    QObject::connect(erase, &QPushButton::clicked, owner, [=] {
        const int id = selectedId(table);
        QMessageBox confirmation(QMessageBox::Question, "Удаление", deleteText,
                                 QMessageBox::Yes | QMessageBox::Cancel, owner);
        confirmation.button(QMessageBox::Yes)->setText("Удалить");
        confirmation.button(QMessageBox::Cancel)->setText("Отмена");
        confirmation.setDefaultButton(QMessageBox::Cancel);
        if (confirmation.exec() == QMessageBox::Yes)
            perform(owner, [&] { remove(id); });
    });
}

Page::Page()
{
    body = new QVBoxLayout(this);
    actions = new QHBoxLayout;
    body->addLayout(actions);
}

RecordTable::RecordTable(const QStringList& headers, const QList<int>& stretchColumns)
{
    view = new QTableWidget(0, static_cast<int>(headers.size()));
    view->setHorizontalHeaderLabels(headers);
    view->verticalHeader()->hide();
    view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    view->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    for (const int column : stretchColumns)
        view->horizontalHeader()->setSectionResizeMode(column, QHeaderView::Stretch);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setAlternatingRowColors(true);

    empty_ = new QLabel;
    empty_->setAlignment(Qt::AlignCenter);
    empty_->setWordWrap(true);
    auto* layout = new QStackedLayout(this);
    layout->addWidget(view);
    layout->addWidget(empty_);
}

void RecordTable::showRows(const QList<TableRow>& rows, const QString& emptyText)
{
    // Keep the selected row when it still exists
    const int id = selectedId(view);
    view->clearSelection();
    view->setRowCount(0);
    view->setRowCount(static_cast<int>(rows.size()));
    int picked = -1;
    for (int row = 0; row < rows.size(); ++row) {
        const auto& record = rows.at(row);
        if (id && record.id == id)
            picked = row;
        for (int column = 0; column < record.cells.size(); ++column) {
            const auto& text = record.cells.at(column);
            auto* cell = new QTableWidgetItem(text);
            cell->setData(Qt::UserRole, record.id);
            cell->setToolTip(text);
            view->setItem(row, column, cell);
        }
    }
    if (picked >= 0) view->selectRow(picked);
    empty_->setText(emptyText);
    static_cast<QStackedLayout*>(layout())->setCurrentWidget(rows.isEmpty() ? static_cast<QWidget*>(empty_) : view);
}

FormDialog::FormDialog(QWidget* parent, const QString& title) : QDialog(parent)
{
    setWindowTitle(title);
    setMinimumWidth(360);
    form_ = new QFormLayout(this);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
}

QLineEdit* FormDialog::textField(const QString& label, const QString& value)
{
    auto* edit = new QLineEdit(value);
    edit->setMaxLength(160);
    addField(label, edit);
    return edit;
}

QLineEdit* FormDialog::passwordField()
{
    auto* edit = textField("Пароль");
    edit->setEchoMode(QLineEdit::Password);
    edit->setMaxLength(128);
    return edit;
}

void FormDialog::addField(const QString& label, QWidget* field)
{
    form_->addRow(label, field);
}

bool FormDialog::save(const std::function<void()>& action, const QString& buttonText)
{
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText(buttonText);
    buttons->button(QDialogButtonBox::Cancel)->setText("Отмена");
    form_->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, [this, action] {
        perform(this, [this, &action] {
            action();
            accept();
        });
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    return exec() == QDialog::Accepted;
}

QString shortDate(const QDate& date)
{
    return date.toString("dd.MM.yyyy");
}

QString decimal(double number)
{
    return QLocale(QLocale::Russian).toString(number, 'f', 2);
}

QString gradeLabel(int grade)
{
    return grade ? QString::number(grade) : QString("-");
}
