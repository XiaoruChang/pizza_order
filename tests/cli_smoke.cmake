execute_process(COMMAND "${DEMO}"
    INPUT_FILE "${FIXTURES}/demo_input.txt"
    OUTPUT_VARIABLE demo_output ERROR_VARIABLE demo_error
    RESULT_VARIABLE demo_result TIMEOUT 10)
if(NOT "${demo_result}" STREQUAL "0")
    message(FATAL_ERROR "Demo failed (${demo_result}): ${demo_error}")
endif()
foreach(expected "DEMO ONLY" "Paid orders: 2" "Pizzas sold: 5"
        "Sales amount: 151.50" "1 | Margherita | 3 | 86.50"
        "2 | Hawaiian | 2 | 65.00" "DEMO customer session" "Module not connected.")
    string(FIND "${demo_output}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Demo missing '${expected}':\n${demo_output}")
    endif()
endforeach()

file(MAKE_DIRECTORY "${WORK}")
set(data "${WORK}/cli-test.pizza")
file(REMOVE "${data}")
file(WRITE "${WORK}/first.txt" "manager\nmanager-pass\n2\nmanager\nmanager-pass\n1\n2\n1\nCrust\n10\n2\n2\nSize\n2\n2\n3\nFlavour\n3\n0\n0\n3\nAlice\n123\ncustomer-pass\n1\n1\ncustomer-pass\n3\n100\n1\n1\n1\n1\n2\n2\n1\n2\n4\n0\n2\nmanager\nmanager-pass\n3\n0\n0\n")
execute_process(COMMAND "${APP}" "${data}"
    INPUT_FILE "${WORK}/first.txt"
    OUTPUT_VARIABLE app_output ERROR_VARIABLE app_error
    RESULT_VARIABLE app_result TIMEOUT 60)
if(NOT "${app_result}" STREQUAL "0")
    message(FATAL_ERROR "App failed (${app_result}): ${app_error}")
endif()
foreach(expected "Customer created. Account ID: 1" "Order saved. Confirmation: 1" "Balance: 70.00"
        "Order # 1" "Paid orders: 1" "Pizzas sold: 2" "Sales amount: 30.00")
    string(FIND "${app_output}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Real app missing '${expected}':\n${app_output}")
    endif()
endforeach()
if(app_output MATCHES "Module not connected|Operation failed|login failed")
    message(FATAL_ERROR "Real app flow failed:\n${app_output}")
endif()
file(WRITE "${WORK}/restart.txt" "1\n1\ncustomer-pass\n2\n4\n0\n2\nmanager\nmanager-pass\n3\n0\n0\n")
execute_process(COMMAND "${APP}" "${data}" INPUT_FILE "${WORK}/restart.txt"
    OUTPUT_VARIABLE restart_output ERROR_VARIABLE restart_error RESULT_VARIABLE restart_result TIMEOUT 60)
if(NOT "${restart_result}" STREQUAL "0")
    message(FATAL_ERROR "Restart failed: ${restart_error}")
endif()
foreach(expected "Balance: 70.00" "Order # 1" "Sales amount: 30.00")
    string(FIND "${restart_output}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Restart missing '${expected}':\n${restart_output}")
    endif()
endforeach()
file(REMOVE "${data}")
message(STATUS "Demo plus real registration, checkout, history, sales and restart passed")
