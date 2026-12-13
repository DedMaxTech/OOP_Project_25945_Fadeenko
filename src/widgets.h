#pragma once

#include "journal.h"

#include <QDialog>
#include <QStringList>

#include <functional>

class QComboBox;
class QFormLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QVBoxLayout;

void perform(QWidget* owner, const std::function<void()>& action);
void setChoices(QComboBox* box, const QList<NamedItem>& items);
int selectedId(const QTableWidget* table);
/// Shared buttons for record lists
void recordActions(QWidget* owner, QHBoxLayout* bar, QTableWidget* table,
                   const std::function<void(int)>& edit, const std::function<void(int)>& remove,
                   const QString& deleteText, bool editOnDoubleClick = true);

class Page : public QWidget {
public:
    Page();
    QVBoxLayout* body;
    QHBoxLayout* actions;
};

struct TableRow {
    int id;
    QStringList cells;
};

/// Shows rows or an empty message
class RecordTable : public QWidget {
public:
    RecordTable(const QStringList& headers, const QList<int>& stretchColumns);
    void showRows(const QList<TableRow>& rows, const QString& emptyText);
    QTableWidget* view;

private:
    QLabel* empty_;
};

/// Keep the form open if save fails
class FormDialog : public QDialog {
public:
    FormDialog(QWidget* parent, const QString& title);
    QLineEdit* textField(const QString& label, const QString& value = {});
    QLineEdit* passwordField();
    void addField(const QString& label, QWidget* field);
    bool save(const std::function<void()>& action, const QString& buttonText = "Сохранить");

private:
    QFormLayout* form_;
};

QString shortDate(const QDate& date);
QString decimal(double number);
QString gradeLabel(int grade);
