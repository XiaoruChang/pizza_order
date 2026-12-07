cmake_minimum_required(VERSION 3.20)
project(pizza_wallet VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
if(MINGW)
    add_compile_definitions(__USE_MINGW_ANSI_STDIO=1)
endif()

function(wallet_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

set(PIZZA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

# Scoped module build, independent of the existing public-header checks.
# No placeholder implementations for pending storage/order dependencies.
add_library(pizza_wallet STATIC
    "${PIZZA_ROOT}/src/wallet.c"
    "${PIZZA_ROOT}/src/wallet_calculate_debit.c")
target_include_directories(pizza_wallet PUBLIC "${PIZZA_ROOT}/include")
wallet_warnings(pizza_wallet)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_wallet_debit "${PIZZA_ROOT}/tests/wallet/test_wallet_debit.c")
    target_link_libraries(test_wallet_debit PRIVATE pizza_wallet)
    wallet_warnings(test_wallet_debit)
    add_test(NAME wallet_debit COMMAND test_wallet_debit)

    add_executable(test_wallet_reads "${PIZZA_ROOT}/tests/wallet/test_wallet_reads.c")
    target_link_libraries(test_wallet_reads PRIVATE pizza_wallet)
    wallet_warnings(test_wallet_reads)
    add_test(NAME wallet_reads COMMAND test_wallet_reads)
endif()
