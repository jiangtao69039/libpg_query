cmake_minimum_required(VERSION 3.10)
project(libpg_query C)

set(CMAKE_C_STANDARD 99)

# Compiler flags
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g -Wall -Wno-unused-function -Wno-unused-value -Wno-unused-variable -fno-strict-aliasing -fwrapv")

# Include directories
include_directories(${CMAKE_SOURCE_DIR})
include_directories(${CMAKE_SOURCE_DIR}/vendor)
include_directories(${CMAKE_SOURCE_DIR}/src/include)
include_directories(${CMAKE_SOURCE_DIR}/src/postgres/include)

# Link libraries
set(COMMON_LIBS pthread)

# ============== Build static library using make ==============
add_custom_target(build
    COMMAND make libpg_query.a
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Building libpg_query.a"
)

add_custom_target(build_shared
    COMMAND make build_shared
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Building shared library"
)

add_custom_target(clean_all
    COMMAND make clean
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Cleaning build artifacts"
)

# Import the pre-built static library
add_library(pg_query STATIC IMPORTED)
set_target_properties(pg_query PROPERTIES
    IMPORTED_LOCATION ${CMAKE_SOURCE_DIR}/libpg_query.a
)

# ============== Helper macro for adding test/example targets ==============
macro(add_pg_query_executable target_name source_file)
    add_executable(${target_name} ${source_file})
    target_link_libraries(${target_name} pg_query ${COMMON_LIBS})
    add_dependencies(${target_name} build)
endmacro()

# ============== Examples ==============
add_pg_query_executable(simple examples/simple.c)
add_pg_query_executable(scan_example examples/scan.c)
add_pg_query_executable(normalize_example examples/normalize.c)
add_pg_query_executable(simple_error examples/simple_error.c)
add_pg_query_executable(normalize_error examples/normalize_error.c)
add_pg_query_executable(simple_plpgsql examples/simple_plpgsql.c)
add_pg_query_executable(sql2json examples/sql2json.c)

# ============== Tests ==============
# Basic tests
add_pg_query_executable(parse test/parse.c)
add_pg_query_executable(parse_opts test/parse_opts.c)
add_pg_query_executable(parse_protobuf test/parse_protobuf.c)
add_pg_query_executable(parse_protobuf_opts test/parse_protobuf_opts.c)
add_pg_query_executable(parse_plpgsql test/parse_plpgsql.c)
add_pg_query_executable(scan test/scan.c)
add_pg_query_executable(split test/split.c)
add_pg_query_executable(normalize test/normalize.c)
add_pg_query_executable(normalize_utility test/normalize_utility.c)
add_pg_query_executable(deparse test/deparse.c)
add_pg_query_executable(concurrency test/concurrency.c)

# Tests with extra include directories
add_executable(complex test/complex.c)
target_link_libraries(complex pg_query ${COMMON_LIBS})
target_include_directories(complex PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_dependencies(complex build)

add_executable(fingerprint test/fingerprint.c)
target_link_libraries(fingerprint pg_query ${COMMON_LIBS})
target_include_directories(fingerprint PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_dependencies(fingerprint build)

add_executable(fingerprint_opts test/fingerprint_opts.c)
target_link_libraries(fingerprint_opts pg_query ${COMMON_LIBS})
target_include_directories(fingerprint_opts PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_dependencies(fingerprint_opts build)

add_executable(is_utility_stmt test/framework/main.c test/is_utility_stmt.c)
target_link_libraries(is_utility_stmt pg_query ${COMMON_LIBS})
target_include_directories(is_utility_stmt PRIVATE ${CMAKE_SOURCE_DIR}/src/postgres/include)
add_dependencies(is_utility_stmt build)

add_executable(summary test/framework/main.c test/summary.c)
target_link_libraries(summary pg_query ${COMMON_LIBS})
target_include_directories(summary PRIVATE ${CMAKE_SOURCE_DIR}/src/postgres/include)
add_dependencies(summary build)

add_executable(summary_truncate test/framework/main.c test/summary_truncate.c)
target_link_libraries(summary_truncate pg_query ${COMMON_LIBS})
target_include_directories(summary_truncate PRIVATE ${CMAKE_SOURCE_DIR}/src/postgres/include)
add_dependencies(summary_truncate build)

# ============== My custom tests ==============
add_pg_query_executable(mysplitscanner test/mysplitscanner.c)
add_pg_query_executable(mysplitparser test/mysplitparser.c)

# ============== Test target (runs all tests) ==============
add_custom_target(test_all
    COMMAND make test
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running all tests"
    DEPENDS build
)

# ============== All target ==============
add_custom_target(all_targets
    DEPENDS build simple scan_example normalize_example simple_error normalize_error simple_plpgsql sql2json
    COMMENT "Building all examples"
)
