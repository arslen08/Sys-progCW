cmake_minimum_required(VERSION 3.15)
project(dbms CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)

# Все исходники из src (включая network)
file(GLOB_RECURSE SRC src/*.cpp)

# Отдельно собираем общие исходники БЕЗ файлов с main
set(COMMON_SRC ${SRC})
list(REMOVE_ITEM COMMON_SRC 
    "${CMAKE_SOURCE_DIR}/src/server_main.cpp"
    "${CMAKE_SOURCE_DIR}/src/client_repl.cpp"
)

# ============================================
# 1. ЛОКАЛЬНЫЙ REPL (твой старый main.cpp)
# ============================================
add_executable(dbms main.cpp ${COMMON_SRC})
target_include_directories(dbms PRIVATE include)

# ============================================
# 2. СЕРВЕР
# ============================================
add_executable(dbms_server src/server_main.cpp ${COMMON_SRC})
target_include_directories(dbms_server PRIVATE include)

# ============================================
# 3. КЛИЕНТ
# ============================================
add_executable(dbms_client src/client_repl.cpp ${COMMON_SRC})
target_include_directories(dbms_client PRIVATE include)

# ============================================
# 4. ТЕСТЫ (работают как раньше)
# ============================================
enable_testing()

file(GLOB TEST_SOURCES tests/*.cpp)
foreach(TEST_FILE ${TEST_SOURCES})
    get_filename_component(TEST_NAME ${TEST_FILE} NAME_WE)
    add_executable(${TEST_NAME} ${TEST_FILE} ${COMMON_SRC})
    target_include_directories(${TEST_NAME} PRIVATE include)
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endforeach()

# ============================================
# 5. ЛИНКОВКА (для Linux)
# ============================================
if(UNIX)
    target_link_libraries(dbms pthread)
    target_link_libraries(dbms_server pthread)
    target_link_libraries(dbms_client pthread)
    
    foreach(TEST_FILE ${TEST_SOURCES})
        get_filename_component(TEST_NAME ${TEST_FILE} NAME_WE)
        target_link_libraries(${TEST_NAME} pthread)
    endforeach()
endif()