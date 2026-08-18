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

add_library(sqlpp_warnings INTERFACE)
target_compile_options(sqlpp_warnings INTERFACE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
)
target_link_libraries(sqlpp PRIVATE sqlpp_warnings)

if(BUILD_TESTING)
    function(add_sqlpp_test test_name)
        add_executable(${test_name} tests/${test_name}.cpp)
        target_link_libraries(${test_name} PRIVATE sqlpp sqlpp_warnings)
        add_test(NAME ${test_name} COMMAND ${test_name})
    endfunction()

    add_sqlpp_test(adapter_test)
    add_sqlpp_test(binding_test)
    add_sqlpp_test(database_test)
    add_sqlpp_test(row_view_test)
    add_sqlpp_test(statement_test)
endif()
