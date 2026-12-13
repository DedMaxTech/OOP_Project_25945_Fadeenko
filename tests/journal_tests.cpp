#include "journal.h"
#include "mainwindow.h"
#include "workspace.h"

#include <gtest/gtest.h>

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStackedLayout>
#include <QSqlQuery>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <stdexcept>

int startForTest(int argc, char** argv);
extern bool failPasswordHash;

class HiddenApp : public QApplication {
public:
    using QApplication::QApplication;
    bool notify(QObject* object, QEvent* event) override
    {
        if (event->type() == QEvent::Polish) {
            auto* widget = qobject_cast<QWidget*>(object);
            if (widget && widget->isWindow())
                widget->setAttribute(Qt::WA_DontShowOnScreen);
        }
        return QApplication::notify(object, event);
    }
};

QPushButton* button(QWidget* root, const QString& text)
{
    for (auto* candidate : root->findChildren<QPushButton*>()) {
        if (candidate->isVisible() && candidate->text() == text)
            return candidate;
    }
    ADD_FAILURE() << "Button not found";
    return nullptr;
}

QWidget* current(MainWindow& window)
{
    return static_cast<QStackedLayout*>(window.layout())->currentWidget();
}

void login(MainWindow& window, const QString& login, const QString& password)
{
    auto* page = current(window);
    const auto fields = page->findChildren<QLineEdit*>();
    ASSERT_TRUE(fields.size() == 2) << "Expected login without setup screen";
    fields[0]->setText(login);
    fields[1]->setText(password);
    QMetaObject::invokeMethod(fields[0], "returnPressed", Qt::DirectConnection);
    QMetaObject::invokeMethod(fields[1], "returnPressed", Qt::DirectConnection);
}

QWidget* tab(MainWindow& window, const QString& name)
{
    auto* tabs = current(window)->findChild<QTabWidget*>();
    if (!tabs) {
        ADD_FAILURE() << "Missing tabs";
        return nullptr;
    }
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->tabText(i) == name) {
            tabs->setCurrentIndex(i);
            return tabs->currentWidget();
        }
    }
    ADD_FAILURE() << "Tab not found";
    return nullptr;
}

void select(QTableWidget* table, int id)
{
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->item(row, 0)->data(Qt::UserRole).toInt() == id) {
            table->selectRow(row);
            return;
        }
    }
    ASSERT_TRUE(false) << "Row not found";
}

void erase(QWidget* parent, bool confirmed = true)
{
    QTimer::singleShot(0, [confirmed] {
        auto* confirm = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        ASSERT_TRUE(confirm != nullptr) << "Missing delete confirmation";
        confirm->button(confirmed ? QMessageBox::Yes : QMessageBox::Cancel)->click();
    });
    button(parent, "Удалить")->click();
}

void saveForm(QWidget* page, const QString& action, const std::function<void(QDialog*)>& fill)
{
    QTimer::singleShot(0, [fill] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        ASSERT_TRUE(dialog != nullptr) << "Form not open";
        fill(dialog);
        button(dialog, "Сохранить")->click();
    });
    button(page, action)->click();
}

void dismissWarning(QWidget* page, const QString& action, const QString& message)
{
    QTimer::singleShot(0, [message] {
        auto* warning = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        ASSERT_TRUE(warning && warning->text().contains(message)) << "Wrong warning";
        warning->accept();
    });
    button(page, action)->click();
}

void databaseTest(const QString& path)
{
    EXPECT_THROW({ Journal bad(path + "/missing/journal.sqlite"); }, std::runtime_error);
    Journal journal(path);
    ASSERT_TRUE(!journal.signIn("1", "") && !journal.signIn("1", QString(129, 'x')) &&
          !journal.signIn("missing", "1") && !journal.signIn("1", "wrong")) << "Bad login accepted";
    failPasswordHash = true;
    EXPECT_THROW({ journal.signIn("1", "1"); }, std::runtime_error);
    failPasswordHash = false;
    ASSERT_TRUE(!journal.account()) << "Login passed after a password error";
    EXPECT_THROW({ journal.courses(); }, std::runtime_error);
    EXPECT_THROW({ journal.groups(); }, std::runtime_error);
    ASSERT_TRUE(journal.signIn(" 1 ", "1")) << "Login failed";
    const auto group = journal.groups().first();
    auto subject = journal.subjects().first();
    const auto teacher = journal.teachers().first();
    journal.saveGroup(group.id, "Group A");
    journal.saveSubject(subject.id, "Math");
    journal.saveSubject(0, "Physics");
    EXPECT_THROW({ journal.saveGroup(0, "   "); }, std::runtime_error);
    EXPECT_THROW({ journal.saveGroup(0, QString(161, 'x')); }, std::runtime_error);
    EXPECT_THROW({ journal.saveSubject(0, "Physics"); }, std::runtime_error);
    EXPECT_THROW({ journal.savePerson(0, Role::Director, "New", "new", "pw"); }, std::runtime_error);
    EXPECT_THROW({ journal.savePerson(0, Role::Teacher, "New", "bad login", "pw"); }, std::runtime_error);
    EXPECT_THROW({ journal.savePerson(0, Role::Teacher, "New", "new", "   "); }, std::runtime_error);
    EXPECT_THROW({ journal.savePerson(0, Role::Teacher, "New", "new", QString(129, 'x')); }, std::runtime_error);
    EXPECT_THROW({ journal.savePerson(0, Role::Student, "New", "temp", "pw", -1); }, std::runtime_error);
    ASSERT_TRUE(!journal.signIn("temp", "pw") && journal.signIn("1", "1")) << "Partial student account saved";
    journal.savePerson(0, Role::Student, "New", "temp", "pw", group.id);
    journal.savePerson(0, Role::Teacher, "New teacher", "another", "pw");
    EXPECT_THROW({ journal.savePerson(-1, Role::Student, "New", "invalid", "pw", group.id); }, std::runtime_error);
    journal.savePerson(teacher.id, Role::Teacher, "Renamed", teacher.login, {});
    ASSERT_TRUE(journal.teachers().size() == 3 && journal.students().size() == 4) << "Accounts not saved";
    EXPECT_THROW({ journal.saveCourse(0, subject.id, group.id, -1); }, std::runtime_error);
    for (const auto& item : journal.subjects()) {
        if (item.name == "Physics")
            subject = item;
    }
    journal.saveCourse(0, subject.id, group.id, teacher.id);
    const auto courses = journal.courses(subject.id);
    ASSERT_TRUE(courses.size() == 1) << "Course filter failed";
    const int course = courses.first().id;
    ASSERT_TRUE(journal.results(group.id).size() == 3) << "Group report filter failed";
    ASSERT_TRUE(journal.signIn(teacher.login, "2")) << "Teacher login failed";
    EXPECT_THROW({ journal.saveGroup(0, "Forbidden"); }, std::runtime_error);
    EXPECT_THROW({ journal.lessons(-1); }, std::runtime_error);
    EXPECT_THROW({ journal.marks(-1); }, std::runtime_error);
    EXPECT_THROW({ journal.createLesson(course, {}, LessonType::Lecture, "Topic"); }, std::runtime_error);
    auto date = QDate::currentDate();
    EXPECT_THROW({ journal.createLesson(course, date, static_cast<LessonType>(-1), "Topic"); }, std::runtime_error);
    const int lesson = journal.createLesson(course, date, LessonType::Lecture, "Topic");
    journal.updateLesson(lesson, date.addDays(-1), LessonType::Seminar, "New topic");
    ASSERT_TRUE(journal.lessons(course).first().topic == "New topic") << "Lesson edit failed";
    auto marks = journal.marks(lesson);
    ASSERT_TRUE(marks.size() == 3) << "Wrong lesson roster";
    marks[0].grade = 5;
    marks[0].attendance = Attendance::Present;
    journal.saveMarks(lesson, marks);
    auto invalid = marks;
    invalid[0].grade = 2;
    invalid[1].studentId = -1;
    EXPECT_THROW({ journal.saveMarks(lesson, invalid); }, std::runtime_error);
    invalid = marks;
    invalid[1].studentId = invalid[0].studentId;
    EXPECT_THROW({ journal.saveMarks(lesson, invalid); }, std::runtime_error);
    invalid[1] = marks[1];
    invalid[1].grade = 6;
    EXPECT_THROW({ journal.saveMarks(lesson, invalid); }, std::runtime_error);
    invalid[1].grade = 0;
    invalid[1].attendance = static_cast<Attendance>(-1);
    EXPECT_THROW({ journal.saveMarks(lesson, invalid); }, std::runtime_error);
    invalid[1].attendance = static_cast<Attendance>(4);
    EXPECT_THROW({ journal.saveMarks(lesson, invalid); }, std::runtime_error);
    invalid[1].attendance = Attendance::Unmarked;
    invalid[1].grade = 1;
    EXPECT_THROW({ journal.saveMarks(lesson, invalid); }, std::runtime_error);
    ASSERT_TRUE(journal.marks(lesson).first().grade == 5) << "Rollback lost the old mark";
    ASSERT_TRUE(journal.signIn("3", "3") && journal.diary(course).size() == 1 && journal.diary(-1).isEmpty()) << "Student filter failed";
    EXPECT_THROW({ journal.saveMarks(lesson, marks); }, std::runtime_error);
    EXPECT_THROW({ journal.results(); }, std::runtime_error);

    ASSERT_TRUE(journal.signIn("1", "1")) << "Director login failed";
    auto db = QSqlDatabase::database(QSqlDatabase::connectionNames().first());
    ASSERT_TRUE(db.transaction()) << "Could not start a test transaction";
    EXPECT_THROW({ journal.savePerson(0, Role::Teacher, "New", "blocked", "pw"); }, std::runtime_error);
    ASSERT_TRUE(db.rollback()) << "Could not clear the test transaction";
    QSqlQuery query(db);
    ASSERT_TRUE(query.exec("PRAGMA defer_foreign_keys = ON")) << "Cannot defer the test constraint";
    EXPECT_THROW({ journal.savePerson(0, Role::Student, "New", "temp2", "pw", -1); }, std::runtime_error);
    ASSERT_TRUE(!journal.signIn("temp2", "pw")) << "Commit error left an account";
    ASSERT_TRUE(query.exec("PRAGMA ignore_check_constraints = ON") &&
          query.exec("UPDATE accounts SET role = 99 WHERE login = '1'")) << "Cannot make the bad role";
    ASSERT_TRUE(journal.signIn("1", "1") && roleLabel(journal.account().role).isEmpty()) << "Bad role label";
    EXPECT_THROW({ delete createWorkspace(journal, {}); }, std::runtime_error);
    ASSERT_TRUE(attendanceLabel(static_cast<Attendance>(99)).isEmpty()) << "Bad attendance label";
    ASSERT_TRUE(query.exec("DROP TABLE subjects")) << "Could not remove the test table";
    ASSERT_TRUE(journal.signIn(teacher.login, "2")) << "Teacher login failed";
    EXPECT_THROW({ journal.courses(); }, std::runtime_error);
}

void interfaceTest(const QString& path)
{
    {
        Journal journal(path);
        MainWindow window(journal);
        window.show();
        QApplication::processEvents();
        login(window, "1", "wrong");
        ASSERT_TRUE(!journal.account()) << "Wrong password signed in";
        login(window, "1", "1");
        ASSERT_TRUE(journal.account().role == Role::Director && journal.groups().size() == 2) << "Seed missing";
        auto* profile = current(window)->findChild<QTabWidget*>()->cornerWidget();
        auto* name = profile ? profile->findChild<QLabel*>() : nullptr;
        ASSERT_TRUE(name && !name->text().isEmpty() && name->text() == journal.account().name
              && button(profile, "Выйти")) << "Name not shown next to sign out";
        const auto initial = journal.courses();
        ASSERT_TRUE(initial.size() == 3 && journal.results().size() == 3) << "Seed is incomplete";
        auto* subjectsPage = tab(window, "Дисциплины");
        saveForm(subjectsPage, "Добавить", [](QDialog* dialog) {
            dialog->findChild<QLineEdit*>()->setText("Алгоритмы");
        });
        int extraSubject = 0;
        for (const auto& subject : journal.subjects()) {
            if (subject.name == "Алгоритмы")
                extraSubject = subject.id;
        }
        ASSERT_TRUE(extraSubject != 0) << "Subject not added";
        auto* teachersPage = tab(window, "Преподаватели");
        saveForm(teachersPage, "Добавить", [](QDialog* dialog) {
            const auto fields = dialog->findChildren<QLineEdit*>();
            fields.at(0)->setText("Ольга Сидорова");
            fields.at(1)->setText("olga");
            fields.at(2)->setText("pw");
        });
        button(current(window), "Выйти")->click();
        login(window, "olga", "pw");
        dismissWarning(tab(window, "Занятия"), "Добавить", "не назначили");
        button(current(window), "Выйти")->click();
        login(window, "1", "1");
        for (const auto& teacher : journal.teachers()) {
            if (teacher.login == "olga")
                journal.removePerson(teacher.id);
        }

        auto* extraAssignments = tab(window, "Назначения");
        saveForm(extraAssignments, "Добавить", [extraSubject](QDialog* dialog) {
            const auto boxes = dialog->findChildren<QComboBox*>();
            boxes.at(0)->setCurrentIndex(boxes.at(0)->findData(extraSubject));
        });
        const auto extraCourses = journal.courses(extraSubject);
        ASSERT_TRUE(extraCourses.size() == 1) << "Assignment not added";
        select(extraAssignments->findChild<QTableWidget*>(), extraCourses.first().id);
        erase(extraAssignments, false);
        ASSERT_TRUE(journal.courses(extraSubject).size() == 1) << "Cancel deleted the assignment";
        journal.removeSubject(extraSubject);
        dismissWarning(extraAssignments, "Изменить", "Запись не найдена");

        auto* groupsPage = tab(window, "Группы");
        saveForm(groupsPage, "Добавить", [](QDialog* dialog) {
            dialog->findChild<QLineEdit*>()->setText("ПИ-301");
        });
        const int group = journal.groups().last().id;
        ASSERT_TRUE(journal.groups().last().name == "ПИ-301") << "Group not added";
        select(groupsPage->findChild<QTableWidget*>(), group);
        saveForm(groupsPage, "Изменить", [](QDialog* dialog) {
            dialog->findChild<QLineEdit*>()->setText("ПИ-302");
        });
        ASSERT_TRUE(journal.groups().last().name == "ПИ-302") << "Group not renamed";

        int courseId = 0;
        for (const auto& course : initial) {
            if (course.subject == "Основы ООП" && course.group == "25945")
                courseId = course.id;
        }
        ASSERT_TRUE(courseId != 0) << "Seed course missing";
        auto* assignments = tab(window, "Назначения");
        select(assignments->findChild<QTableWidget*>(), courseId);
        saveForm(assignments, "Изменить", [group](QDialog* dialog) {
            const auto boxes = dialog->findChildren<QComboBox*>();
            ASSERT_TRUE(boxes.size() == 3) << "Missing assignment fields";
            boxes[1]->setCurrentIndex(boxes[1]->findData(group));
        });
        bool moved = false;
        for (const auto& course : journal.courses())
            moved |= course.id == courseId && course.groupId == group;
        ASSERT_TRUE(moved && journal.courses().size() == initial.size()) << "Course changed by adding a duplicate";
        tab(window, "Успеваемость");
        button(current(window), "Выйти")->click();

        login(window, "2", "2");
        auto* teaching = tab(window, "Занятия");
        auto* courseCombo = teaching->findChild<QComboBox*>();
        courseCombo->setCurrentIndex(courseCombo->findData(courseId));
        const auto sessions = journal.lessons(courseId);
        ASSERT_TRUE(sessions.size() == 3 && !journal.marks(sessions.at(1).id).isEmpty()) << "Move erased old worksheets";
        QTableWidget* sessionsTable = nullptr;
        for (auto* table : teaching->findChildren<QTableWidget*>()) {
            if (table->isVisible())
                sessionsTable = table;
        }
        ASSERT_TRUE(sessionsTable != nullptr) << "Missing lesson table";
        saveForm(teaching, "Добавить", [](QDialog* dialog) {
            dialog->findChild<QLineEdit*>()->setText("Extra lesson");
        });
        const auto newLesson = journal.lessons(courseId).first();
        ASSERT_TRUE(newLesson.topic == "Extra lesson") << "Lesson not added";
        button(teaching, "К занятиям")->click();
        select(sessionsTable, newLesson.id);
        saveForm(teaching, "Изменить", [](QDialog* dialog) {
            dialog->findChild<QLineEdit*>()->setText("Extra seminar");
        });
        ASSERT_TRUE(journal.lessons(courseId).first().topic == "Extra seminar") << "Lesson not changed";
        select(sessionsTable, newLesson.id);
        erase(teaching);
        select(sessionsTable, sessions.at(1).id);
        button(teaching, "Открыть ведомость")->click();
        QTableWidget* sheet = nullptr;
        for (auto* table : teaching->findChildren<QTableWidget*>()) {
            if (table->isVisible())
                sheet = table;
        }
        ASSERT_TRUE(sheet && sheet->rowCount() == 2) << "Worksheet did not open";
        auto* attendance = qobject_cast<QComboBox*>(sheet->cellWidget(0, 1));
        auto* grade = qobject_cast<QComboBox*>(sheet->cellWidget(0, 2));
        ASSERT_TRUE(attendance != nullptr && grade != nullptr) << "Missing mark editors";
        button(teaching, "Все присутствовали")->click();
        attendance->setCurrentIndex(2);
        grade->setCurrentIndex(0);
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            button(dialog, "Отмена")->click();
        });
        ASSERT_TRUE(!window.close()) << "Closing dropped unsaved changes";
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            button(dialog, "Сохранить")->click();
        });
        button(teaching, "К занятиям")->click();
        const auto marks = journal.marks(sessions.at(1).id);
        ASSERT_TRUE(marks.first().grade == 0 && marks.first().attendance == Attendance::Absent) << "Changing attendance and clearing a grade failed";
        select(sessionsTable, sessions.at(1).id);
        button(teaching, "Открыть ведомость")->click();
        button(teaching, "Все присутствовали")->click();
        button(teaching, "Сохранить")->click();
        ASSERT_TRUE(journal.marks(sessions.at(1).id).first().attendance == Attendance::Present) << "Save button did not save";
        button(teaching, "К занятиям")->click();
        select(sessionsTable, sessions.first().id);
        erase(teaching);
        ASSERT_TRUE(journal.lessons(courseId).size() == 2) << "Lesson not deleted";
        button(current(window), "Выйти")->click();

        login(window, "3", "3");
        ASSERT_TRUE(journal.account().role == Role::Student && journal.diary().size() == 3) << "Student lost history on move";
        tab(window, "Дневник")->findChild<QComboBox*>()->setCurrentIndex(1);
        button(current(window), "Выйти")->click();
        login(window, "1", "1");

        auto* students = tab(window, "Студенты");
        int student = 0;
        for (const auto& item : journal.students()) {
            if (item.login == "3")
                student = item.id;
        }
        ASSERT_TRUE(student != 0) << "Seed student missing";
        select(students->findChild<QTableWidget*>(), student);
        saveForm(students, "Изменить", [group](QDialog* dialog) {
            auto fields = dialog->findChildren<QLineEdit*>();
            fields[0]->setText("Анна Соколова");
            fields[1]->setText("anna");
            fields[2]->setText("new");
            auto* groups = dialog->findChild<QComboBox*>();
            groups->setCurrentIndex(groups->findData(group));
        });
        button(current(window), "Выйти")->click();
        login(window, "anna", "new");
        ASSERT_TRUE(journal.account().id == student && journal.account().name == "Анна Соколова") << "Student edit failed";
        ASSERT_TRUE(journal.courses().size() == 1 && journal.courses().first().id == courseId) << "Student group did not change";
        button(current(window), "Выйти")->click();
        login(window, "1", "1");

        assignments = tab(window, "Назначения");
        select(assignments->findChild<QTableWidget*>(), courseId);
        erase(assignments);
        ASSERT_TRUE(journal.courses().size() == 2) << "Assignment not deleted";
        auto* teachers = tab(window, "Преподаватели");
        const int teacherId = journal.teachers().first().id;
        select(teachers->findChild<QTableWidget*>(), teacherId);
        erase(teachers);
        ASSERT_TRUE(journal.teachers().size() == 1 && journal.courses().size() == 1) << "Teacher cascade failed";
        groupsPage = tab(window, "Группы");
        select(groupsPage->findChild<QTableWidget*>(), group);
        students = tab(window, "Студенты");
        select(students->findChild<QTableWidget*>(), student);
        erase(students);
        groupsPage = tab(window, "Группы");
        erase(groupsPage);
        ASSERT_TRUE(journal.groups().size() == 2 && journal.students().size() == 2) << "Group cascade failed";

        auto* subjects = tab(window, "Дисциплины");
        const auto remaining = journal.courses().first();
        select(subjects->findChild<QTableWidget*>(), remaining.subjectId);
        erase(subjects);
        ASSERT_TRUE(journal.subjects().size() == 1 && journal.courses().isEmpty()) << "Subject cascade failed";
        for (const auto& group : journal.groups())
            journal.removeGroup(group.id);
        dismissWarning(tab(window, "Студенты"), "Добавить", "Сначала добавьте группу");
        dismissWarning(tab(window, "Назначения"), "Добавить", "Сначала добавьте дисциплину");
        ASSERT_TRUE(window.close()) << "Clean window did not close";
    }
    Journal reopened(path);
    ASSERT_TRUE(reopened.signIn("1", "1") && reopened.courses().isEmpty()) << "Startup reran seed after changes";
    ASSERT_TRUE(!reopened.signIn("anna", "new")) << "Deleting group left an active login";
}

void startupTest(const QTemporaryDir& directory)
{
    const auto copy = directory.filePath(QFileInfo(QCoreApplication::applicationFilePath()).fileName());
    ASSERT_TRUE(QFile::copy(QCoreApplication::applicationFilePath(), copy)) << "Could not copy startup test";
    const auto db = directory.filePath("journal.sqlite");
    const auto start = [&](int expected) {
        QProcess child;
        child.start(copy, {"startup-child"});
        ASSERT_TRUE(child.waitForFinished(10000)) << "Startup timed out";
        ASSERT_TRUE(child.exitStatus() == QProcess::NormalExit && child.exitCode() == expected) << "Wrong startup result";
    };
    start(0);
    ASSERT_TRUE(QFile::exists(db)) << "Startup did not create its database";
    ASSERT_TRUE(QFile::remove(db) && QDir().mkdir(db)) << "Could not make a blocked database path";
    start(1);
}

TEST(JournalTest, Database)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    databaseTest(directory.filePath("journal.sqlite"));
}

TEST(JournalTest, Interface)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    interfaceTest(directory.filePath("journal.sqlite"));
}

TEST(JournalTest, Startup)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    startupTest(directory);
}

int main(int argc, char** argv)
{
    if (argc > 1 && QString::fromUtf8(argv[1]) == "startup-child")
        return startForTest(argc, argv);

    testing::InitGoogleTest(&argc, argv);
    HiddenApp app(argc, argv);
    applyWindowsStyle();
    return RUN_ALL_TESTS();
}
