cmake_minimum_required(VERSION 3.28)

project(sqlpp VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

find_package(SQLite3 REQUIRED)

add_library(sqlpp
    src/database.cpp
    src/statement.cpp
)

target_compile_features(sqlpp PUBLIC cxx_std_26)

target_include_directories(sqlpp PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(sqlpp PUBLIC
    SQLite3::SQLite3
)

target_compile_options(sqlpp PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

if(BUILD_TESTING)
    add_executable(database_test tests/database_test.cpp)
    target_link_libraries(database_test PRIVATE sqlpp)
    add_test(NAME database_test COMMAND database_test)

    add_executable(statement_test tests/statement_test.cpp)
    target_link_libraries(statement_test PRIVATE sqlpp)
    add_test(NAME statement_test COMMAND statement_test)

    add_executable(smoke_test tests/smoke_test.cpp)
    target_link_libraries(smoke_test PRIVATE sqlpp)
    add_test(NAME smoke_test COMMAND smoke_test)
endif()
