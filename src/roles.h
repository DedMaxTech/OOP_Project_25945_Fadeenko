#pragma once

#include "workspace.h"

#include <QStringList>

class QLabel;
class QComboBox;
class QPushButton;
class QStackedWidget;
class RecordTable;
struct TableRow;

/// Groups, accounts, subjects and assignments
class DirectorWorkspace : public Workspace {
public:
    DirectorWorkspace(Journal& journal, const std::function<void()>& logout);

private:
    void addCrudTab(const QString& title, const QStringList& headers,
                    const std::function<QList<TableRow>()>& rows,
                    const std::function<void(int)>& edit, const std::function<void(int)>& remove,
                    const QString& deleteText);
    void editNamed(bool group, int id);
    void editPerson(Role role, int id);
    void editCourse(int id);
};

/// Lessons and marks for assigned groups
class TeacherWorkspace : public Workspace {
public:
    TeacherWorkspace(Journal& journal, const std::function<void()>& logout);
    bool canLeave() override;

private:
    void showLessons();
    void editLesson(int id);
    void openLesson(const Lesson& lesson);
    void setDirty();
    void saveMarks();

    QComboBox* course_;
    QStackedWidget* views_;
    RecordTable* lessons_;
    RecordTable* marks_;
    QLabel* lessonInfo_;
    QLabel* saveStatus_;
    QPushButton* save_;
    QList<Lesson> lessonRows_;
    QList<Mark> markRows_;
    int lessonId_ = 0;
    bool dirty_ = false;
};

/// Student diary
class StudentWorkspace : public Workspace {
public:
    StudentWorkspace(Journal& journal, const std::function<void()>& logout);
};
