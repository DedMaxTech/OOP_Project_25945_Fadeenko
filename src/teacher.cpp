#include "roles.h"
#include "widgets.h"

#include <QComboBox>
#include <QDateEdit>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <stdexcept>

TeacherWorkspace::TeacherWorkspace(Journal& journal, const std::function<void()>& logout)
    : Workspace(journal, logout)
{
    views_ = new QStackedWidget;
    auto* list = new Page;
    course_ = new QComboBox;
    for (const auto& course : journal_.courses())
        course_->addItem(QString("%1 (%2)").arg(course.subject, course.group), course.id);
    list->actions->addWidget(new QLabel("Дисциплина и группа"));
    list->actions->addWidget(course_);
    list->actions->addStretch();
    auto* row = new QHBoxLayout;
    list->body->addLayout(row);
    lessons_ = new RecordTable({"Дата", "Тип", "Тема", "Заполнено"}, {2});
    list->body->addWidget(lessons_, 1);
    recordActions(list, row, lessons_->view, [this](int id) { editLesson(id); },
                  [this](int id) { journal_.removeLesson(id); showLessons(); },
                  "Удалить занятие, его оценки и посещаемость?", false);
    auto* open = new QPushButton("Открыть ведомость");
    row->addWidget(open);
    open->setEnabled(false);
    const auto openSelected = [this] {
        perform(this, [this] { openLesson(lessonRows_.at(lessons_->view->selectedItems().first()->row())); });
    };
    connect(open, &QPushButton::clicked, this, openSelected);
    connect(lessons_->view, &QTableWidget::cellDoubleClicked, this, openSelected);
    connect(lessons_->view, &QTableWidget::itemSelectionChanged, this, [this, open] {
        open->setEnabled(selectedId(lessons_->view) != 0);
    });
    connect(course_, &QComboBox::currentIndexChanged, this, [this] { perform(this, [this] { showLessons(); }); });
    views_->addWidget(list);

    auto* sheet = new Page;
    auto* back = new QPushButton("К занятиям");
    lessonInfo_ = new QLabel;
    sheet->actions->addWidget(back);
    sheet->actions->addWidget(lessonInfo_, 1);
    marks_ = new RecordTable({"Студент", "Посещаемость", "Оценка"}, {0, 1, 2});
    marks_->view->verticalHeader()->setDefaultSectionSize(32);
    sheet->body->addWidget(marks_, 1);
    auto* footer = new QHBoxLayout;
    saveStatus_ = new QLabel;
    save_ = new QPushButton("Сохранить");
    auto* markAll = new QPushButton("Все присутствовали");
    footer->addWidget(saveStatus_, 1);
    footer->addWidget(markAll);
    footer->addWidget(save_);
    sheet->body->addLayout(footer);
    views_->addWidget(sheet);
    connect(back, &QPushButton::clicked, this, [this] {
        if (canLeave())
            perform(this, [this] { showLessons(); });
    });
    connect(save_, &QPushButton::clicked, this, [this] { perform(this, [this] { saveMarks(); }); });
    connect(markAll, &QPushButton::clicked, this, [this] {
        for (int row = 0; row < marks_->view->rowCount(); ++row)
            static_cast<QComboBox*>(marks_->view->cellWidget(row, 1))->setCurrentIndex(1);
    });

    addPage("Занятия", views_, [this] { showLessons(); });
    refreshFirstTab();
}

bool TeacherWorkspace::canLeave()
{
    if (!dirty_)
        return true;
    QMessageBox message(QMessageBox::Question, "Ведомость", "Сохранить изменения?",
                        QMessageBox::NoButton, this);
    auto* save = message.addButton("Сохранить", QMessageBox::AcceptRole);
    auto* discard = message.addButton("Не сохранять", QMessageBox::DestructiveRole);
    auto* cancel = message.addButton("Отмена", QMessageBox::RejectRole);
    message.setDefaultButton(cancel);
    message.exec();
    if (message.clickedButton() == save) {
        perform(this, [this] { saveMarks(); });
        return !dirty_;
    }
    return message.clickedButton() == discard;
}

void TeacherWorkspace::showLessons()
{
    const int id = course_->currentData().toInt();
    lessonRows_ = id ? journal_.lessons(id) : QList<Lesson>{};
    QList<TableRow> rows;
    for (const auto& lesson : lessonRows_) {
        rows.append({lesson.id, {shortDate(lesson.date), lessonTypeLabel(lesson.type), lesson.topic,
                                QString("%1 из %2").arg(lesson.marked).arg(lesson.total)}});
    }
    lessons_->showRows(rows, id ? "В этой группе пока нет занятий." : "Вам пока не назначили дисциплины.");
    dirty_ = false;
    views_->setCurrentIndex(0);
}

void TeacherWorkspace::editLesson(int id)
{
    const int course = course_->currentData().toInt();
    if (!course)
        throw std::runtime_error("Вам пока не назначили дисциплины.");

    Lesson lesson{0, QDate::currentDate(), LessonType::Lecture, {}, 0, 0};
    if (id)
        lesson = lessonRows_.at(lessons_->view->selectedItems().first()->row());
    FormDialog dialog(this, "Занятие");
    const auto* topic = dialog.textField("Тема", lesson.topic);
    auto* type = new QComboBox;
    type->addItems({"Лекция", "Семинар"});
    type->setCurrentIndex(static_cast<int>(lesson.type));
    auto* date = new QDateEdit(lesson.date);
    date->setLocale(QLocale(QLocale::Russian));
    date->setDisplayFormat("dd.MM.yyyy");
    date->setCalendarPopup(true);
    dialog.addField("Тип", type);
    dialog.addField("Дата", date);
    if (dialog.save([&] {
            lesson.type = static_cast<LessonType>(type->currentIndex());
            lesson.date = date->date();
            lesson.topic = topic->text().trimmed();
            if (id)
                journal_.updateLesson(id, lesson.date, lesson.type, lesson.topic);
            else
                lesson.id = journal_.createLesson(course, lesson.date, lesson.type, lesson.topic);
        })) {
        if (id) showLessons();
        else openLesson(lesson);
    }
}

void TeacherWorkspace::openLesson(const Lesson& lesson)
{
    markRows_ = journal_.marks(lesson.id);
    lessonId_ = lesson.id;
    lessonInfo_->setText(QString("%1. %2: %3").arg(shortDate(lesson.date), lessonTypeLabel(lesson.type), lesson.topic));
    QList<TableRow> rows;
    for (const auto& mark : markRows_)
        rows.append({mark.studentId, {mark.name}});
    marks_->showRows(rows, "В списке занятия нет студентов.");

    for (int row = 0; row < markRows_.size(); ++row) {
        const auto& mark = markRows_.at(row);
        auto* attendance = new QComboBox;
        for (const auto value : {Attendance::Unmarked, Attendance::Present, Attendance::Absent, Attendance::Excused})
            attendance->addItem(attendanceLabel(value));
        attendance->setCurrentIndex(static_cast<int>(mark.attendance));
        auto* grade = new QComboBox;
        grade->addItem("-", 0);
        for (int value = 2; value <= 5; ++value)
            grade->addItem(QString::number(value), value);
        grade->setCurrentIndex(grade->findData(mark.grade));
        marks_->view->setCellWidget(row, 1, attendance);
        marks_->view->setCellWidget(row, 2, grade);
        // Observer: either box can mark the sheet dirty
        connect(attendance, &QComboBox::currentIndexChanged, this, &TeacherWorkspace::setDirty);
        connect(grade, &QComboBox::currentIndexChanged, this, &TeacherWorkspace::setDirty);
    }
    dirty_ = false;
    save_->setEnabled(false);
    saveStatus_->clear();
    views_->setCurrentIndex(1);
}

void TeacherWorkspace::setDirty()
{
    dirty_ = true;
    save_->setEnabled(true);
    saveStatus_->setText("Изменения не сохранены");
}

void TeacherWorkspace::saveMarks()
{
    for (int row = 0; row < markRows_.size(); ++row) {
        const auto* attendance = static_cast<QComboBox*>(marks_->view->cellWidget(row, 1));
        const auto* grade = static_cast<QComboBox*>(marks_->view->cellWidget(row, 2));
        markRows_[row].attendance = static_cast<Attendance>(attendance->currentIndex());
        markRows_[row].grade = grade->currentData().toInt();
    }
    journal_.saveMarks(lessonId_, markRows_);
    dirty_ = false;
    save_->setEnabled(false);
    saveStatus_->setText("Сохранено");
}
