cmake_minimum_required(VERSION 3.24)
project(GradeJournal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
list(APPEND CMAKE_PREFIX_PATH "$ENV{QT_ROOT}" "${CMAKE_CURRENT_SOURCE_DIR}/.deps/qt")
find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Sql)

add_library(journal_app STATIC
    src/journal.cpp
    src/mainwindow.cpp
    src/workspace.cpp
    src/widgets.cpp
    src/director.cpp
    src/teacher.cpp
    src/student.cpp
)
target_include_directories(journal_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(journal_app PUBLIC Qt6::Widgets Qt6::Sql PRIVATE bcrypt)
if(MSVC)
    target_compile_options(journal_app PUBLIC /utf-8)
endif()

add_executable(GradeJournal WIN32 src/main.cpp)
target_link_libraries(GradeJournal PRIVATE journal_app)

if(TARGET Qt6::windeployqt)
    add_custom_command(TARGET GradeJournal POST_BUILD
        COMMAND Qt6::windeployqt --no-translations --no-compiler-runtime "$<TARGET_FILE:GradeJournal>"
        VERBATIM
    )
endif()

option(JOURNAL_COVERAGE "Build with clang-cl coverage" OFF)
if(JOURNAL_COVERAGE)
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-resource-dir
        OUTPUT_VARIABLE clang_resource OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    target_compile_options(journal_app PUBLIC -fprofile-instr-generate -fcoverage-mapping)
    target_link_options(journal_app INTERFACE "/LIBPATH:${clang_resource}/lib/windows")
endif()

include(FetchContent)
set(gtest_force_shared_crt ON)
set(BUILD_GMOCK OFF)
FetchContent_Declare(googletest
    URL https://codeload.github.com/google/googletest/zip/refs/tags/v1.17.0
    URL_HASH SHA256=40d4ec942217dcc84a9ebe2a68584ada7d4a33a8ee958755763278ea1c5e18ff
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(googletest)

add_executable(journal_tests tests/journal_tests.cpp tests/startup.cpp tests/password.cpp)
target_link_libraries(journal_tests PRIVATE journal_app GTest::gtest)
enable_testing()
add_test(NAME journal_tests COMMAND journal_tests)
set_tests_properties(journal_tests PROPERTIES TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")

find_package(Doxygen QUIET)
if(Doxygen_FOUND)
    add_custom_target(docs
        COMMAND Doxygen::doxygen Doxyfile
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
