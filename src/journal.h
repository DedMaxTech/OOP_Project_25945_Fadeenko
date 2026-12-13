#pragma once

#include <QDate>
#include <QList>
#include <QSqlDatabase>
#include <QString>

#include <functional>

enum class Role { Director, Teacher, Student };
enum class LessonType { Lecture, Seminar };
enum class Attendance { Unmarked, Present, Absent, Excused };

/// The user signed in right now
struct Account {
    int id = 0;
    QString name;
    Role role = Role::Student;

    explicit operator bool() const { return id != 0; }
};

struct NamedItem {
    int id;
    QString name;
};

struct Person {
    int id;
    QString name;
    QString login;
    int groupId;
    QString group;
};

/// A subject taught to one group by one teacher
struct Course {
    int id;
    QString subject;
    QString group;
    QString teacher;
    int subjectId;
    int groupId;
    int teacherId;
};

struct Lesson {
    int id;
    QDate date;
    LessonType type;
    QString topic;
    int marked;
    int total;
};

/// Grade 0 means no grade
struct Mark {
    int studentId;
    QString name;
    Attendance attendance = Attendance::Unmarked;
    int grade = 0;
};

/// One lesson in the student diary
struct DiaryEntry {
    int courseId;
    QDate date;
    QString subject;
    QString teacher;
    LessonType type;
    QString topic;
    Attendance attendance;
    int grade;
};

/// Totals for the director
struct StudentResult {
    QString name;
    QString group;
    int present;
    int marked;
    int grades;
    double average;
    int debts;
};

/// Checks access and reads or writes the journal
class Journal {
public:
    /// Open the database and seed it on first run
    explicit Journal(const QString& path);
    ~Journal();

    /// Check the password and sign in
    bool signIn(const QString& login, const QString& password);
    void signOut();
    Account account() const;

    QList<NamedItem> groups() const;
    QList<NamedItem> subjects() const;
    QList<Person> teachers() const;
    QList<Person> students() const;
    void saveGroup(int id, const QString& name);
    void saveSubject(int id, const QString& name);
    /// ID 0 adds a user. Empty password keeps the old one
    void savePerson(int id, Role role, const QString& name, const QString& login,
                    const QString& password, int groupId = 0);
    void saveCourse(int id, int subjectId, int groupId, int teacherId);
    /// Also deletes students and courses in the group
    void removeGroup(int id);
    void removeSubject(int id);
    void removePerson(int id);
    void removeCourse(int id);
    QList<StudentResult> results(int groupId = 0) const;

    /// Lists the courses this user can see
    QList<Course> courses(int subjectId = 0) const;
    QList<Lesson> lessons(int courseId) const;
    /// Copy the group list when adding a lesson
    int createLesson(int courseId, const QDate& date, LessonType type, const QString& topic);
    void updateLesson(int lessonId, const QDate& date, LessonType type, const QString& topic);
    void removeLesson(int lessonId);
    QList<Mark> marks(int lessonId) const;
    /// Save the whole sheet in one transaction
    void saveMarks(int lessonId, const QList<Mark>& marks);
    QList<DiaryEntry> diary(int courseId = 0) const;

private:
    Q_DISABLE_COPY(Journal)
    void require(Role role) const;
    void requireCourse(int courseId) const;
    void requireLesson(int lessonId) const;
    void transaction(const std::function<void()>& action);
    int insertAccount(Role role, const QString& name, const QString& login, const QString& password);
    int insertStudent(int groupId, const QString& name, const QString& login, const QString& password);
    int insertLesson(int courseId, const QDate& date, LessonType type, const QString& topic);
    void seed();

    QSqlDatabase database_;
    Account account_;
};

QString roleLabel(Role role);
QString lessonTypeLabel(LessonType type);
QString attendanceLabel(Attendance attendance);
