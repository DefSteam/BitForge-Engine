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

string(ASCII 9 tab)
execute_process(COMMAND "${CLI}" search "${SAMPLE_DIR}/NativeDemo.bfproj" "SCALE BY TWO"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "graph${tab}500${tab}540${tab}0${tab}0${tab}0${tab}Scale by two")
    message(FATAL_ERROR "case-insensitive graph search failed: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" references "${SAMPLE_DIR}/NativeDemo.bfproj" 300 member 350
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "reference${tab}300${tab}301${tab}410${tab}0${tab}350${tab}member_get"
    OR NOT output MATCHES "reference${tab}300${tab}301${tab}420${tab}0${tab}350${tab}member_set")
    message(FATAL_ERROR "member reference search failed: ${output}${error}")
endif()

set(search_project "${WORK_DIR}/Search")
file(MAKE_DIRECTORY "${search_project}/Graphs")
file(WRITE "${search_project}/Search.bfproj" [=[bitforge-project 1
name "Search"
source-root "Graphs"
]=])
file(WRITE "${search_project}/Graphs/Caller.bf" [=[bitforge-source 2
asset 701 library "Caller"
graph 710 function "Cross asset call"
  node 711 "call"
    meta "asset" "700"
    meta "graph" "720"
  endnode
  node 712 "call"
    meta "asset" "700"
    meta "graph" "720oops"
  endnode
  node 713 "call"
    meta "graph" "720"
  endnode
endgraph
]=])
execute_process(COMMAND "${CLI}" references "${search_project}/Search.bfproj" 700 graph 720
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "reference${tab}701${tab}710${tab}711${tab}0${tab}0${tab}call"
    OR output MATCHES "${tab}712${tab}|${tab}713${tab}")
    message(FATAL_ERROR "cross-asset reference search failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" references "${search_project}/Search.bfproj" 701 graph 720
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "reference${tab}701${tab}710${tab}713${tab}0${tab}0${tab}call"
    OR output MATCHES "${tab}711${tab}|${tab}712${tab}")
    message(FATAL_ERROR "local reference search failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" search "${search_project}/Search.bfproj" "nothing-matches"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output STREQUAL "")
    message(FATAL_ERROR "empty search result failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" references "${search_project}/Search.bfproj" 0 graph 720
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "nonzero IDs")
    message(FATAL_ERROR "invalid reference search did not fail: ${output}${error}")
endif()

message(STATUS "bitforge create, semantic validate, graph test, AOT source generation, search and references passed")
