#include "roles.h"
#include "widgets.h"

#include <QComboBox>
#include <QLineEdit>
#include <QVBoxLayout>

#include <stdexcept>

namespace {

template <typename Item>
Item byId(const QList<Item>& items, int id)
{
    if (!id)
        return {};
    for (const auto& item : items)
        if (item.id == id) return item;
    throw std::runtime_error("Запись не найдена.");
}

QList<TableRow> namedRows(const QList<NamedItem>& items)
{
    QList<TableRow> rows;
    for (const auto& item : items)
        rows.append({item.id, {item.name}});
    return rows;
}

QList<TableRow> peopleRows(const QList<Person>& items, bool students)
{
    QList<TableRow> rows;
    for (const auto& person : items) {
        QStringList cells{person.name, person.login};
        if (students)
            cells.append(person.group);
        rows.append({person.id, cells});
    }
    return rows;
}

}

DirectorWorkspace::DirectorWorkspace(Journal& journal, const std::function<void()>& logout)
    : Workspace(journal, logout)
{
    addCrudTab("Группы", {"Название"}, [this] { return namedRows(journal_.groups()); },
               [this](int id) { editNamed(true, id); }, [this](int id) { journal_.removeGroup(id); },
               "Удалить группу, её студентов, назначения и связанные записи журнала?");
    addCrudTab("Студенты", {"ФИО", "Логин", "Группа"},
               [this] { return peopleRows(journal_.students(), true); },
               [this](int id) { editPerson(Role::Student, id); }, [this](int id) { journal_.removePerson(id); },
               "Удалить студента, его оценки и посещаемость?");
    addCrudTab("Преподаватели", {"ФИО", "Логин"},
               [this] { return peopleRows(journal_.teachers(), false); },
               [this](int id) { editPerson(Role::Teacher, id); }, [this](int id) { journal_.removePerson(id); },
               "Удалить преподавателя, его назначения, занятия и ведомости?");
    addCrudTab("Дисциплины", {"Название"}, [this] { return namedRows(journal_.subjects()); },
               [this](int id) { editNamed(false, id); }, [this](int id) { journal_.removeSubject(id); },
               "Удалить дисциплину, её назначения, занятия и ведомости?");
    addCrudTab("Назначения", {"Дисциплина", "Группа", "Преподаватель"}, [this] {
        QList<TableRow> rows;
        for (const auto& course : journal_.courses())
            rows.append({course.id, {course.subject, course.group, course.teacher}});
        return rows;
    }, [this](int id) { editCourse(id); }, [this](int id) { journal_.removeCourse(id); },
       "Удалить назначение вместе с его занятиями и ведомостями?");

    auto* page = new Page;
    auto* table = new RecordTable({"ФИО", "Группа", "Посещаемость", "Оценок", "Средний балл", "Долгов"}, {0});
    page->body->addWidget(table, 1);
    addPage("Успеваемость", page, [this, table] {
        QList<TableRow> rows;
        for (const auto& result : journal_.results()) {
            const auto attendance = result.marked ? QString("%1 из %2").arg(result.present).arg(result.marked) : "-";
            rows.append({0, {result.name, result.group, attendance, QString::number(result.grades),
                             result.grades ? decimal(result.average) : "-", QString::number(result.debts)}});
        }
        table->showRows(rows, "В журнале пока нет студентов.");
    });
    refreshFirstTab();
}

void DirectorWorkspace::addCrudTab(const QString& title, const QStringList& headers,
                                    const std::function<QList<TableRow>()>& rows,
                                    const std::function<void(int)>& edit, const std::function<void(int)>& remove,
                                    const QString& deleteText)
{
    auto* page = new Page;
    QList<int> wide{0};
    if (headers.size() > 1)
        wide.append(static_cast<int>(headers.size()) - 1);
    auto* table = new RecordTable(headers, wide);
    page->body->addWidget(table, 1);
    const auto refresh = [=] { table->showRows(rows(), "Нет записей"); };
    recordActions(page, page->actions, table->view,
                  [=](int id) { edit(id); refresh(); },
                  [=](int id) { remove(id); refresh(); }, deleteText);
    addPage(title, page, refresh);
}

void DirectorWorkspace::editNamed(bool group, int id)
{
    const auto item = byId(group ? journal_.groups() : journal_.subjects(), id);
    FormDialog dialog(this, group ? "Группа" : "Дисциплина");
    const auto* name = dialog.textField("Название", item.name);
    dialog.save([&] {
        if (group)
            journal_.saveGroup(id, name->text());
        else
            journal_.saveSubject(id, name->text());
    });
}

void DirectorWorkspace::editPerson(Role role, int id)
{
    const bool student = role == Role::Student;
    const auto person = byId(student ? journal_.students() : journal_.teachers(), id);
    FormDialog dialog(this, roleLabel(role));
    const auto* name = dialog.textField("ФИО", person.name);
    const auto* login = dialog.textField("Логин", person.login);
    auto* password = dialog.passwordField();
    if (id)
        password->setPlaceholderText("Оставьте пустым, чтобы сохранить пароль");
    QComboBox* group = nullptr;
    if (student) {
        const auto groups = journal_.groups();
        if (groups.isEmpty())
            throw std::runtime_error("Сначала добавьте группу.");
        group = new QComboBox;
        setChoices(group, groups);
        if (id)
            group->setCurrentIndex(group->findData(person.groupId));
        dialog.addField("Группа", group);
    }
    dialog.save([&] {
        journal_.savePerson(id, role, name->text(), login->text(), password->text(),
                            group ? group->currentData().toInt() : 0);
    });
}

void DirectorWorkspace::editCourse(int id)
{
    const auto course = byId(journal_.courses(), id);
    const auto groups = journal_.groups();
    const auto subjects = journal_.subjects();
    const auto teachers = journal_.teachers();
    if (groups.isEmpty() || subjects.isEmpty() || teachers.isEmpty())
        throw std::runtime_error("Сначала добавьте дисциплину, группу и преподавателя.");

    FormDialog dialog(this, "Назначение");
    auto* subject = new QComboBox;
    auto* group = new QComboBox;
    auto* teacher = new QComboBox;
    setChoices(subject, subjects);
    setChoices(group, groups);
    for (const auto& person : teachers)
        teacher->addItem(QString("%1 (%2)").arg(person.name, person.login), person.id);
    if (id) {
        subject->setCurrentIndex(subject->findData(course.subjectId));
        group->setCurrentIndex(group->findData(course.groupId));
        teacher->setCurrentIndex(teacher->findData(course.teacherId));
    }
    dialog.addField("Дисциплина", subject);
    dialog.addField("Группа", group);
    dialog.addField("Преподаватель", teacher);
    dialog.save([&] {
        journal_.saveCourse(id, subject->currentData().toInt(), group->currentData().toInt(),
                            teacher->currentData().toInt());
    });
}
