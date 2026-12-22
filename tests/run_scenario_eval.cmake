if(NOT DEFINED SCENARIO_EVAL OR NOT DEFINED SCENARIO_DIR OR
   NOT DEFINED WORKDIR OR NOT DEFINED REPORT)
    message(FATAL_ERROR "run_scenario_eval.cmake requires SCENARIO_EVAL, SCENARIO_DIR, WORKDIR and REPORT")
endif()

file(REMOVE_RECURSE "${WORKDIR}")
file(MAKE_DIRECTORY "${WORKDIR}")

execute_process(
    COMMAND "${SCENARIO_EVAL}" --mock
        --workdir "${WORKDIR}"
        --scenario-dir "${SCENARIO_DIR}"
        --json-report "${REPORT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "scenario_eval failed (${result})\n${output}\n${error}")
endif()

file(READ "${REPORT}" report)
foreach(needle "\"contextTrace\"" "\"sections\":[" "\"kind\":\"UserInput\"" "\"schema\":1")
    string(FIND "${report}" "${needle}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "scenario report missing ${needle}")
    endif()
endforeach()
