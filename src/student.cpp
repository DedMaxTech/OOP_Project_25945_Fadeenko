#include "roles.h"
#include "widgets.h"

#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>

StudentWorkspace::StudentWorkspace(Journal& journal, const std::function<void()>& logout)
    : Workspace(journal, logout)
{
    auto* page = new Page;
    auto* subject = new QComboBox;
    subject->addItem("Все дисциплины", 0);
    for (const auto& course : journal_.courses())
        subject->addItem(course.subject, course.id);
    auto* summary = new QLabel;
    page->actions->addWidget(subject);
    page->actions->addStretch();
    page->actions->addWidget(summary);
    auto* table = new RecordTable({"Дата", "Дисциплина", "Тип", "Тема", "Посещаемость", "Оценка"}, {3});
    page->body->addWidget(table, 1);

    const auto fill = [this, subject, summary, table] {
        QList<TableRow> rows;
        int grades = 0;
        int sum = 0;
        int present = 0;
        int marked = 0;
        for (const auto& entry : journal_.diary(subject->currentData().toInt())) {
            if (entry.grade) {
                ++grades;
                sum += entry.grade;
            }
            const auto status = entry.attendance;
            if (status == Attendance::Present) ++present;
            if (status == Attendance::Present || status == Attendance::Absent) ++marked;
            rows.append({0, {shortDate(entry.date), entry.subject, lessonTypeLabel(entry.type), entry.topic,
                             attendanceLabel(entry.attendance), gradeLabel(entry.grade)}});
        }
        const auto average = grades ? decimal(static_cast<double>(sum) / grades) : "-";
        const auto visits = marked ? QString("%1 из %2").arg(present).arg(marked) : "-";
        summary->setText(QString("Средний балл: %1    Посещено: %2").arg(average, visits));
        table->showRows(rows, "Занятий пока нет.");
    };
    connect(subject, &QComboBox::currentIndexChanged, this, [this, fill] { perform(this, fill); });
    addPage("Дневник", page, fill);
    refreshFirstTab();
}
