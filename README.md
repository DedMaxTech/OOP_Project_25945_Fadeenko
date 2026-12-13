# Электронный журнал успеваемости

## Запуск в Windows

Журнал хранится в `journal.sqlite` рядом с `GradeJournal.exe`. При первом запуске база создаётся с начальными записями.

| Роль | Логин | Пароль |
| --- | --- | --- |
| Директор | 1 | 1 |
| Преподаватель | 2 | 2 |
| Студент | 3 | 3 |

## Сборка

CMake 3.24+, MSVC, Qt 6.8 

[Скачайте Qt](https://mirror.yandex.ru/mirrors/qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_683/qt6_683/qt.qt6.683.win64_msvc2022_64/6.8.3-0-202503201308qtbase-Windows-Windows_11_23H2-MSVC2022-Windows-Windows_11_23H2-X86_64.7z) и положите в `.deps/qt`

```powershell
cmake -B build -A x64
cmake --build build --config Release
.\build\Release\GradeJournal.exe
```

## VS Code

1. Откройте папку. Нужны расширения **CMake Tools** и **C/C++**.
2. При необходимости выберите комплект Visual Studio x64 через **CMake: Select Kit**. Выполните **CMake: Configure**, затем **CMake: Build**.


## Тесты, покрытие и Doxygen

Для покрытия нужны LLVM и Ninja. 

Для цели `docs` нужен Doxygen.


```powershell
ctest --test-dir build -C Release --output-on-failure
.\tests\coverage.ps1
cmake --build build --config Release --target docs
```
