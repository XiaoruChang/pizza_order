cmake_minimum_required(VERSION 3.20)
project(pizza_menu VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

function(menu_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

set(PIZZA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

# Scoped module build, independent of the public-header checks and of the
# future whole-system build entry. Pending storage integration is provided by
# the real menu_backend_* implementation, not by placeholder code here.
add_library(pizza_menu STATIC
    "${PIZZA_ROOT}/src/menu.c"
    "${PIZZA_ROOT}/src/pricing.c")
target_include_directories(pizza_menu PUBLIC "${PIZZA_ROOT}/include")
target_include_directories(pizza_menu PRIVATE "${PIZZA_ROOT}/src")
menu_warnings(pizza_menu)

include(CTest)
if(BUILD_TESTING)
    # Test-only AppState and menu_backend_* seam; never linked into the app.
    add_library(pizza_menu_test_support STATIC
        "${PIZZA_ROOT}/tests/menu/test_support.c")
    target_include_directories(pizza_menu_test_support
        PUBLIC "${PIZZA_ROOT}/tests/menu"
        PRIVATE "${PIZZA_ROOT}/include" "${PIZZA_ROOT}/src")
    menu_warnings(pizza_menu_test_support)

    add_executable(test_menu "${PIZZA_ROOT}/tests/menu/test_menu.c")
    target_include_directories(test_menu PRIVATE "${PIZZA_ROOT}/src")
    target_link_libraries(test_menu PRIVATE pizza_menu pizza_menu_test_support)
    menu_warnings(test_menu)
    add_test(NAME menu_api COMMAND test_menu)

    add_executable(test_pricing "${PIZZA_ROOT}/tests/menu/test_pricing.c")
    target_include_directories(test_pricing PRIVATE "${PIZZA_ROOT}/src")
    target_link_libraries(test_pricing PRIVATE pizza_menu
        pizza_menu_test_support)
    menu_warnings(test_pricing)
    add_test(NAME menu_pricing COMMAND test_pricing)
endif()
