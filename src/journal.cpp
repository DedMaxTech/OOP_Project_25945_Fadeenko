#include "journal.h"

#include <QRandomGenerator>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include <windows.h>
#include <bcrypt.h>

#include <stdexcept>

namespace {

QSqlQuery run(const QSqlDatabase& db, const QString& sql, const QVariantList& values = {})
{
    QSqlQuery query(db);
    if (query.prepare(sql)) {
        for (const auto& value : values)
            query.addBindValue(value);
        if (query.exec())
            return query;
    }

    const auto error = query.lastError();
    if (error.databaseText().contains("UNIQUE"))
        throw std::runtime_error("Такая запись или логин уже есть.");
    if (error.databaseText().contains("FOREIGN KEY"))
        throw std::runtime_error("Связанная запись больше не доступна.");
    throw std::runtime_error(error.text().toStdString());
}

QString requiredText(const QString& text)
{
    const auto value = text.trimmed();
    if (value.isEmpty() || value.size() > 160)
        throw std::runtime_error("Заполните текстовые поля. Максимум 160 символов.");
    return value;
}

QByteArray makeSalt()
{
    QByteArray salt(16, Qt::Uninitialized);
    for (auto& byte : salt)
        byte = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return salt;
}

QByteArray passwordHash(const QString& password, QByteArray salt)
{
    constexpr int iterations = 600000;
    constexpr int keySize = 32;
    auto input = password.toUtf8();
    QByteArray hash(keySize, Qt::Uninitialized);
    // Use the old hash format for existing accounts
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    auto status = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (status == 0) {
        status = BCryptDeriveKeyPBKDF2(algorithm,
            reinterpret_cast<PUCHAR>(input.data()), static_cast<ULONG>(input.size()),
            reinterpret_cast<PUCHAR>(salt.data()), static_cast<ULONG>(salt.size()),
            iterations, reinterpret_cast<PUCHAR>(hash.data()), keySize, 0);
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    if (status != 0)
        throw std::runtime_error("Не удалось проверить пароль средствами Windows.");
    return hash;
}

QByteArray newHash(const QString& password, const QByteArray& salt)
{
    if (password.size() > 128 || password.trimmed().isEmpty())
        throw std::runtime_error("Введите пароль до 128 символов.");
    return passwordHash(password, salt);
}

QString cleanLogin(const QString& login)
{
    const auto value = requiredText(login);
    for (const auto character : value) {
        if (character.isSpace())
            throw std::runtime_error("В логине не должно быть пробелов.");
    }
    return value;
}

void checkLesson(const QDate& date, LessonType type)
{
    if (!date.isValid() || (type != LessonType::Lecture && type != LessonType::Seminar))
        throw std::runtime_error("Проверьте дату и тип занятия.");
}

QList<NamedItem> names(QSqlQuery query)
{
    QList<NamedItem> result;
    while (query.next())
        result.append({query.value(0).toInt(), query.value(1).toString()});
    return result;
}

QList<Person> people(QSqlQuery query)
{
    QList<Person> result;
    while (query.next())
        result.append({query.value(0).toInt(), query.value(1).toString(), query.value(2).toString(),
                       query.value(3).toInt(), query.value(4).toString()});
    return result;
}

}

QString roleLabel(Role role)
{
    switch (role) {
    case Role::Director: return "Директор";
    case Role::Teacher: return "Преподаватель";
    case Role::Student: return "Студент";
    }
    return {};
}

QString lessonTypeLabel(LessonType type)
{
    return type == LessonType::Lecture ? "Лекция" : "Семинар";
}

QString attendanceLabel(Attendance attendance)
{
    switch (attendance) {
    case Attendance::Unmarked: return "Не отмечено";
    case Attendance::Present: return "Был";
    case Attendance::Absent: return "Не был";
    case Attendance::Excused: return "Уваж. причина";
    }
    return {};
}

Journal::Journal(const QString& path)
{
    const auto connection = QUuid::createUuid().toString();
    database_ = QSqlDatabase::addDatabase("QSQLITE", connection);
    database_.setConnectOptions("QSQLITE_BUSY_TIMEOUT=3000");
    database_.setDatabaseName(path);

    try {
        if (!database_.open())
            throw std::runtime_error(database_.lastError().text().toStdString());

        // Enable foreign keys on each connection
        run(database_, "PRAGMA foreign_keys = ON");
        transaction([this] {
            run(database_, "CREATE TABLE IF NOT EXISTS accounts ("
                           "id INTEGER PRIMARY KEY, name TEXT NOT NULL, "
                           "login TEXT NOT NULL COLLATE NOCASE UNIQUE, role INTEGER NOT NULL CHECK(role IN (0,1,2)), "
                           "salt BLOB NOT NULL, password_hash BLOB NOT NULL)");
            run(database_, "CREATE UNIQUE INDEX IF NOT EXISTS one_director ON accounts(role) WHERE role = 0");
            run(database_, "CREATE TABLE IF NOT EXISTS study_groups ("
                           "id INTEGER PRIMARY KEY, name TEXT NOT NULL COLLATE NOCASE UNIQUE)");
            run(database_, "CREATE TABLE IF NOT EXISTS students ("
                           "account_id INTEGER PRIMARY KEY REFERENCES accounts(id) ON DELETE CASCADE, "
                           "group_id INTEGER NOT NULL REFERENCES study_groups(id))");
            run(database_, "CREATE TABLE IF NOT EXISTS subjects ("
                           "id INTEGER PRIMARY KEY, name TEXT NOT NULL COLLATE NOCASE UNIQUE)");
            run(database_, "CREATE TABLE IF NOT EXISTS courses ("
                           "id INTEGER PRIMARY KEY, subject_id INTEGER NOT NULL REFERENCES subjects(id) ON DELETE CASCADE, "
                           "group_id INTEGER NOT NULL REFERENCES study_groups(id) ON DELETE CASCADE, "
                           "teacher_id INTEGER NOT NULL REFERENCES accounts(id) ON DELETE CASCADE, UNIQUE(subject_id, group_id))");
            run(database_, "CREATE TABLE IF NOT EXISTS lessons ("
                           "id INTEGER PRIMARY KEY, course_id INTEGER NOT NULL REFERENCES courses(id) ON DELETE CASCADE, "
                           "date TEXT NOT NULL, type INTEGER NOT NULL CHECK(type IN (0,1)), topic TEXT NOT NULL)");
            run(database_, "CREATE TABLE IF NOT EXISTS marks ("
                           "lesson_id INTEGER NOT NULL REFERENCES lessons(id) ON DELETE CASCADE, "
                           "student_id INTEGER NOT NULL REFERENCES students(account_id) ON DELETE CASCADE, "
                           "attendance INTEGER NOT NULL DEFAULT 0 CHECK(attendance BETWEEN 0 AND 3), "
                           "grade INTEGER CHECK(grade BETWEEN 2 AND 5), PRIMARY KEY(lesson_id, student_id))");
            run(database_, "CREATE INDEX IF NOT EXISTS marks_by_student ON marks(student_id)");
            run(database_, "CREATE INDEX IF NOT EXISTS lessons_by_course ON lessons(course_id, date)");
            auto director = run(database_, "SELECT id FROM accounts WHERE role = 0");
            if (!director.next())
                seed();
        });
    } catch (...) {
        database_ = {};
        QSqlDatabase::removeDatabase(connection);
        throw;
    }
}

Journal::~Journal()
{
    const auto connection = database_.connectionName();
    database_ = {};
    QSqlDatabase::removeDatabase(connection);
}

bool Journal::signIn(const QString& login, const QString& password)
{
    signOut();
    if (password.isEmpty() || password.size() > 128)
        return false;
    auto query = run(database_, "SELECT id, name, role, salt, password_hash FROM accounts WHERE login = ?",
                     {login.trimmed()});
    if (!query.next() || passwordHash(password, query.value(3).toByteArray()) != query.value(4).toByteArray())
        return false;

    account_ = {query.value(0).toInt(), query.value(1).toString(), static_cast<Role>(query.value(2).toInt())};
    return true;
}

void Journal::signOut()
{
    account_ = {};
}

Account Journal::account() const
{
    return account_;
}

void Journal::require(Role role) const
{
    if (!account_ || account_.role != role)
        throw std::runtime_error("У этой роли нет доступа к действию.");
}

void Journal::requireCourse(int courseId) const
{
    require(Role::Teacher);
    auto query = run(database_, "SELECT id FROM courses WHERE id = ? AND teacher_id = ?",
                     {courseId, account_.id});
    if (!query.next())
        throw std::runtime_error("Эта дисциплина не назначена вам.");
}

void Journal::requireLesson(int lessonId) const
{
    require(Role::Teacher);
    auto query = run(database_, "SELECT lessons.id FROM lessons JOIN courses ON courses.id = course_id "
                                "WHERE lessons.id = ? AND teacher_id = ?", {lessonId, account_.id});
    if (!query.next())
        throw std::runtime_error("У вас нет доступа к этому занятию.");
}

void Journal::transaction(const std::function<void()>& action)
{
    if (!database_.transaction())
        throw std::runtime_error(database_.lastError().text().toStdString());

    try {
        action();
        if (!database_.commit())
            throw std::runtime_error(database_.lastError().text().toStdString());
    } catch (...) {
        database_.rollback();
        throw;
    }
}

int Journal::insertAccount(Role role, const QString& name, const QString& login, const QString& password)
{
    const auto salt = makeSalt();
    return run(database_, "INSERT INTO accounts(name, login, role, salt, password_hash) VALUES(?, ?, ?, ?, ?)",
               {requiredText(name), cleanLogin(login), static_cast<int>(role), salt, newHash(password, salt)})
        .lastInsertId().toInt();
}

int Journal::insertStudent(int groupId, const QString& name, const QString& login, const QString& password)
{
    const int id = insertAccount(Role::Student, name, login, password);
    run(database_, "INSERT INTO students(account_id, group_id) VALUES(?, ?)", {id, groupId});
    return id;
}

QList<NamedItem> Journal::groups() const
{
    require(Role::Director);
    return names(run(database_, "SELECT id, name FROM study_groups ORDER BY name"));
}

QList<NamedItem> Journal::subjects() const
{
    require(Role::Director);
    return names(run(database_, "SELECT id, name FROM subjects ORDER BY name"));
}

QList<Person> Journal::teachers() const
{
    require(Role::Director);
    return people(run(database_, "SELECT id, name, login, 0, '' FROM accounts WHERE role = 1 ORDER BY name"));
}

QList<Person> Journal::students() const
{
    require(Role::Director);
    return people(run(database_, "SELECT accounts.id, accounts.name, login, group_id, study_groups.name "
                                 "FROM accounts JOIN students ON account_id = accounts.id "
                                 "JOIN study_groups ON study_groups.id = group_id "
                                 "ORDER BY study_groups.name, accounts.name"));
}

void Journal::saveGroup(int id, const QString& name)
{
    require(Role::Director);
    if (id == 0)
        run(database_, "INSERT INTO study_groups(name) VALUES(?)", {requiredText(name)});
    else
        run(database_, "UPDATE study_groups SET name = ? WHERE id = ?", {requiredText(name), id});
}

void Journal::saveSubject(int id, const QString& name)
{
    require(Role::Director);
    if (id == 0)
        run(database_, "INSERT INTO subjects(name) VALUES(?)", {requiredText(name)});
    else
        run(database_, "UPDATE subjects SET name = ? WHERE id = ?", {requiredText(name), id});
}

void Journal::savePerson(int id, Role role, const QString& name, const QString& login,
                         const QString& password, int groupId)
{
    require(Role::Director);
    if (role != Role::Teacher && role != Role::Student)
        throw std::runtime_error("Выберите преподавателя или студента.");
    transaction([&] {
        if (!id) {
            if (role == Role::Student)
                insertStudent(groupId, name, login, password);
            else
                insertAccount(role, name, login, password);
            return;
        }
        const auto update = run(database_, "UPDATE accounts SET name = ?, login = ? WHERE id = ? AND role = ?",
                                {requiredText(name), cleanLogin(login), id, static_cast<int>(role)});
        if (update.numRowsAffected() != 1)
            throw std::runtime_error("Учётная запись не найдена.");
        if (!password.isEmpty()) {
            const auto salt = makeSalt();
            run(database_, "UPDATE accounts SET salt = ?, password_hash = ? WHERE id = ?",
                {salt, newHash(password, salt), id});
        }
        if (role == Role::Student)
            run(database_, "UPDATE students SET group_id = ? WHERE account_id = ?", {groupId, id});
    });
}

void Journal::saveCourse(int id, int subjectId, int groupId, int teacherId)
{
    require(Role::Director);
    auto teacher = run(database_, "SELECT id FROM accounts WHERE id = ? AND role = 1", {teacherId});
    if (!teacher.next())
        throw std::runtime_error("Выберите преподавателя.");

    if (id)
        run(database_, "UPDATE courses SET subject_id = ?, group_id = ?, teacher_id = ? WHERE id = ?",
            {subjectId, groupId, teacherId, id});
    else
        run(database_, "INSERT INTO courses(subject_id, group_id, teacher_id) VALUES(?, ?, ?)",
            {subjectId, groupId, teacherId});
}

void Journal::removeGroup(int id)
{
    require(Role::Director);
    transaction([&] {
        run(database_, "DELETE FROM accounts WHERE id IN (SELECT account_id FROM students WHERE group_id = ?)", {id});
        run(database_, "DELETE FROM study_groups WHERE id = ?", {id});
    });
}

void Journal::removeSubject(int id)
{
    require(Role::Director);
    run(database_, "DELETE FROM subjects WHERE id = ?", {id});
}

void Journal::removePerson(int id)
{
    require(Role::Director);
    run(database_, "DELETE FROM accounts WHERE id = ? AND role IN (1, 2)", {id});
}

void Journal::removeCourse(int id)
{
    require(Role::Director);
    run(database_, "DELETE FROM courses WHERE id = ?", {id});
}

QList<Course> Journal::courses(int subjectId) const
{
    if (!account_)
        throw std::runtime_error("Войдите в журнал.");

    const QString select = "SELECT courses.id, subjects.name, study_groups.name, accounts.name, "
                           "subject_id, courses.group_id, teacher_id "
                           "FROM courses JOIN subjects ON subjects.id = subject_id "
                           "JOIN study_groups ON study_groups.id = courses.group_id "
                           "JOIN accounts ON accounts.id = teacher_id ";
    const QString order = " ORDER BY subjects.name, study_groups.name";
    QSqlQuery query;
    switch (account_.role) {
    case Role::Director:
        query = run(database_, select + "WHERE (? = 0 OR subject_id = ?)" + order, {subjectId, subjectId});
        break;
    case Role::Teacher:
        query = run(database_, select + "WHERE teacher_id = ?" + order, {account_.id});
        break;
    case Role::Student:
        query = run(database_, select + "JOIN students ON students.group_id = courses.group_id "
                                        "WHERE students.account_id = ?" + order, {account_.id});
        break;
    }

    QList<Course> result;
    while (query.next()) {
        result.append({query.value(0).toInt(), query.value(1).toString(),
                       query.value(2).toString(), query.value(3).toString(),
                       query.value(4).toInt(), query.value(5).toInt(), query.value(6).toInt()});
    }
    return result;
}

QList<Lesson> Journal::lessons(int courseId) const
{
    requireCourse(courseId);
    auto query = run(database_, "SELECT lessons.id, date, type, topic, "
                                "SUM(CASE WHEN attendance <> 0 OR grade IS NOT NULL THEN 1 ELSE 0 END), "
                                "COUNT(student_id) FROM lessons JOIN courses ON courses.id = course_id "
                                "LEFT JOIN marks ON lesson_id = lessons.id WHERE course_id = ? AND teacher_id = ? "
                                "GROUP BY lessons.id ORDER BY date DESC, lessons.id DESC", {courseId, account_.id});
    QList<Lesson> result;
    while (query.next()) {
        result.append({query.value(0).toInt(), QDate::fromString(query.value(1).toString(), Qt::ISODate),
                       static_cast<LessonType>(query.value(2).toInt()), query.value(3).toString(),
                       query.value(4).toInt(), query.value(5).toInt()});
    }
    return result;
}

int Journal::insertLesson(int courseId, const QDate& date, LessonType type, const QString& topic)
{
    checkLesson(date, type);
    const int id = run(database_, "INSERT INTO lessons(course_id, date, type, topic) VALUES(?, ?, ?, ?)",
                       {courseId, date.toString(Qt::ISODate), static_cast<int>(type), requiredText(topic)})
                       .lastInsertId().toInt();

    // Keep the class list as it was on that date
    run(database_, "INSERT INTO marks(lesson_id, student_id) SELECT ?, students.account_id "
                   "FROM students JOIN courses ON courses.group_id = students.group_id WHERE courses.id = ?",
        {id, courseId});
    return id;
}

int Journal::createLesson(int courseId, const QDate& date, LessonType type, const QString& topic)
{
    int id = 0;
    transaction([&] {
        requireCourse(courseId);
        id = insertLesson(courseId, date, type, topic);
    });
    return id;
}

void Journal::updateLesson(int lessonId, const QDate& date, LessonType type, const QString& topic)
{
    transaction([&] {
        requireLesson(lessonId);
        checkLesson(date, type);
        run(database_, "UPDATE lessons SET date = ?, type = ?, topic = ? WHERE id = ?",
            {date.toString(Qt::ISODate), static_cast<int>(type), requiredText(topic), lessonId});
    });
}

void Journal::removeLesson(int lessonId)
{
    transaction([&] {
        requireLesson(lessonId);
        run(database_, "DELETE FROM lessons WHERE id = ?", {lessonId});
    });
}

QList<Mark> Journal::marks(int lessonId) const
{
    requireLesson(lessonId);
    auto query = run(database_, "SELECT student_id, accounts.name, attendance, grade FROM marks "
                                "JOIN accounts ON accounts.id = student_id JOIN lessons ON lessons.id = lesson_id "
                                "JOIN courses ON courses.id = course_id WHERE lesson_id = ? AND teacher_id = ? "
                                "ORDER BY accounts.name, student_id", {lessonId, account_.id});
    QList<Mark> result;
    while (query.next()) {
        result.append({query.value(0).toInt(), query.value(1).toString(),
                       static_cast<Attendance>(query.value(2).toInt()), query.value(3).toInt()});
    }
    return result;
}

void Journal::saveMarks(int lessonId, const QList<Mark>& marks)
{
    transaction([&] {
        requireLesson(lessonId);
        QSet<int> seen;
        for (const auto& mark : marks) {
            const int attendance = static_cast<int>(mark.attendance);
            if (seen.contains(mark.studentId) || attendance < 0 || attendance > 3 ||
                (mark.grade != 0 && (mark.grade < 2 || mark.grade > 5)))
                throw std::runtime_error("Проверьте посещаемость и оценки.");
            seen.insert(mark.studentId);

            const auto query = run(database_, "UPDATE marks SET attendance = ?, grade = ? "
                                              "WHERE lesson_id = ? AND student_id = ?",
                                   {attendance, mark.grade == 0 ? QVariant() : QVariant(mark.grade),
                                    lessonId, mark.studentId});
            if (query.numRowsAffected() != 1)
                throw std::runtime_error("Студента нет в списке занятия.");
        }
    });
}

QList<DiaryEntry> Journal::diary(int courseId) const
{
    require(Role::Student);
    auto query = run(database_, "SELECT course_id, date, subjects.name, accounts.name, type, topic, attendance, grade "
                                "FROM marks JOIN lessons ON lessons.id = lesson_id "
                                "JOIN courses ON courses.id = course_id JOIN subjects ON subjects.id = subject_id "
                                "JOIN accounts ON accounts.id = teacher_id "
                                "WHERE student_id = ? AND (? = 0 OR course_id = ?) "
                                "ORDER BY date DESC, lessons.id DESC", {account_.id, courseId, courseId});
    QList<DiaryEntry> result;
    while (query.next()) {
        result.append({query.value(0).toInt(), QDate::fromString(query.value(1).toString(), Qt::ISODate),
                       query.value(2).toString(), query.value(3).toString(),
                       static_cast<LessonType>(query.value(4).toInt()), query.value(5).toString(),
                       static_cast<Attendance>(query.value(6).toInt()), query.value(7).toInt()});
    }
    return result;
}

QList<StudentResult> Journal::results(int groupId) const
{
    require(Role::Director);
    // Count courses with an average below 3
    auto query = run(database_, "WITH debts AS ("
                                "SELECT student_id, COUNT(*) AS total FROM ("
                                "SELECT student_id FROM marks JOIN lessons ON lessons.id = lesson_id "
                                "GROUP BY student_id, course_id HAVING AVG(grade) < 3"
                                ") GROUP BY student_id"
                                ") SELECT accounts.name, study_groups.name, SUM(attendance = 1), "
                                "SUM(attendance IN (1, 2)), COUNT(grade), AVG(grade), debts.total "
                                "FROM students JOIN accounts ON accounts.id = account_id "
                                "JOIN study_groups ON study_groups.id = group_id "
                                "LEFT JOIN marks ON marks.student_id = account_id "
                                "LEFT JOIN debts ON debts.student_id = account_id "
                                "WHERE (? = 0 OR group_id = ?) GROUP BY account_id "
                                "ORDER BY study_groups.name, accounts.name", {groupId, groupId});
    QList<StudentResult> result;
    while (query.next()) {
        result.append({query.value(0).toString(), query.value(1).toString(), query.value(2).toInt(),
                       query.value(3).toInt(), query.value(4).toInt(), query.value(5).toDouble(),
                       query.value(6).toInt()});
    }
    return result;
}

void Journal::seed()
{
    insertAccount(Role::Director, "Иван Иванов", "1", "1");
    const int teacher = insertAccount(Role::Teacher, "Мария Иванова", "2", "2");
    const int otherTeacher = insertAccount(Role::Teacher, "Илья Миронов", "mironov", "2");
    const int group = run(database_, "INSERT INTO study_groups(name) VALUES(?)", {"25945"}).lastInsertId().toInt();
    const int otherGroup = run(database_, "INSERT INTO study_groups(name) VALUES(?)", {"25946"}).lastInsertId().toInt();
    const int student = insertStudent(group, "Фадеенко Максим", "3", "3");
    const int classmate = insertStudent(group, "Иван Петров", "petrov", "3");
    const int otherStudent = insertStudent(otherGroup, "Алина Иванова", "ivanova", "3");
    const int cpp = run(database_, "INSERT INTO subjects(name) VALUES(?)", {"Основы ООП"}).lastInsertId().toInt();
    const int math = run(database_, "INSERT INTO subjects(name) VALUES(?)", {"Математический анализ"}).lastInsertId().toInt();
    const int course = run(database_, "INSERT INTO courses(subject_id, group_id, teacher_id) VALUES(?, ?, ?)",
                           {cpp, group, teacher}).lastInsertId().toInt();
    const int mathCourse = run(database_, "INSERT INTO courses(subject_id, group_id, teacher_id) VALUES(?, ?, ?)",
                               {math, group, otherTeacher}).lastInsertId().toInt();
    const int otherCourse = run(database_, "INSERT INTO courses(subject_id, group_id, teacher_id) VALUES(?, ?, ?)",
                                {cpp, otherGroup, teacher}).lastInsertId().toInt();
    const auto today = QDate::currentDate();
    const int lecture = insertLesson(course, today.addDays(-6), LessonType::Lecture, "Классы и объекты");
    const int seminar = insertLesson(course, today.addDays(-3), LessonType::Seminar, "Конструкторы и области видимости");
    insertLesson(course, today, LessonType::Seminar, "Наследование");
    const int mathLesson = insertLesson(mathCourse, today.addDays(-4), LessonType::Seminar, "Системы линейных уравнений");
    const int otherLesson = insertLesson(otherCourse, today.addDays(-2), LessonType::Lecture, "Введение в ООП");

    const auto mark = [this](int lesson, int person, Attendance attendance, int grade = 0) {
        run(database_, "UPDATE marks SET attendance = ?, grade = ? WHERE lesson_id = ? AND student_id = ?",
            {static_cast<int>(attendance), grade ? QVariant(grade) : QVariant(), lesson, person});
    };
    mark(lecture, student, Attendance::Present);
    mark(lecture, classmate, Attendance::Absent);
    mark(seminar, student, Attendance::Present, 5);
    mark(seminar, classmate, Attendance::Present, 2);
    mark(mathLesson, student, Attendance::Present, 4);
    mark(mathLesson, classmate, Attendance::Excused);
    mark(otherLesson, otherStudent, Attendance::Present);
}
