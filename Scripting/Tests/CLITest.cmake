if(NOT DEFINED CLI OR NOT DEFINED WORK_DIR OR NOT DEFINED SAMPLE_DIR)
    message(FATAL_ERROR "CLI, WORK_DIR and SAMPLE_DIR are required")
endif()

file(REMOVE_RECURSE "${WORK_DIR}")
set(created "${WORK_DIR}/Created")
execute_process(COMMAND "${CLI}" create "${created}" "CLI Workflow"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "bitforge create failed: ${output}${error}")
endif()

set(project "${created}/Project.bfproj")
set(source "${created}/Source/Main.bf")
execute_process(COMMAND "${CLI}" validate "${project}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "1 graph\\(s\\) semantically validated")
    message(FATAL_ERROR "semantic validation failed: ${output}${error}")
endif()

file(STRINGS "${source}" asset_record REGEX "^asset [0-9]+ ")
file(STRINGS "${source}" graph_record REGEX "^graph [0-9]+ function ")
string(REGEX MATCH "^asset ([0-9]+) " matched_asset "${asset_record}")
set(asset_id "${CMAKE_MATCH_1}")
string(REGEX MATCH "^graph ([0-9]+) function " matched_graph "${graph_record}")
set(graph_id "${CMAKE_MATCH_1}")
if(asset_id STREQUAL "" OR graph_id STREQUAL "")
    message(FATAL_ERROR "created starter graph has no stable asset and graph IDs")
endif()
execute_process(COMMAND "${CLI}" test "${project}" "${asset_id}" "${graph_id}" 42
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS")
    message(FATAL_ERROR "created graph test failed: ${output}${error}")
endif()

set(generated "${WORK_DIR}/Generated")
execute_process(COMMAND "${CLI}" compile "${project}" "${generated}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT EXISTS "${generated}/BitForgeGraphs.cpp" OR NOT EXISTS "${generated}/BitForgeGraphs.h")
    message(FATAL_ERROR "project native compilation failed: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 200 201 45 10
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 200/201 returned 45")
    message(FATAL_ERROR "control-flow graph test failed: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 200 201 99 10
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "expected 99, received 45")
    message(FATAL_ERROR "graph test did not reject an unexpected result: ${output}${error}")
endif()

message(STATUS "bitforge create, semantic validate, graph test and AOT source generation passed")
