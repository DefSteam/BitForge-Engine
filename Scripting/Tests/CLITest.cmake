if(NOT DEFINED CLI OR NOT DEFINED WORK_DIR OR NOT DEFINED SAMPLE_DIR)
    message(FATAL_ERROR "CLI, WORK_DIR and SAMPLE_DIR are required")
endif()
cmake_policy(SET CMP0054 NEW)

file(REMOVE_RECURSE "${WORK_DIR}")
set(created "${WORK_DIR}/Created")
execute_process(COMMAND "${CLI}" create "${created}" "CLI Workflow"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "bitforge create failed: ${output}${error}")
endif()

set(project "${created}/Project.bfproj")
set(source "${created}/Source/Main.bf")

file(READ "${source}" invalid_source)
string(REPLACE "\"42\"" "\"not-a-number\"" invalid_source "${invalid_source}")
set(invalid_source_path "${WORK_DIR}/Invalid source.bf")
file(WRITE "${invalid_source_path}" "${invalid_source}")
execute_process(COMMAND "${CLI}" --json validate "${invalid_source_path}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 1 OR NOT error STREQUAL "")
    message(FATAL_ERROR "JSON validation diagnostic returned the wrong streams or exit code: ${output}${error}")
endif()
string(JSON severity ERROR_VARIABLE json_error GET "${output}" severity)
if(NOT "${json_error}" STREQUAL "NOTFOUND" OR NOT "${severity}" STREQUAL "error")
    message(FATAL_ERROR "validation diagnostic is not valid JSON: ${output} (${json_error})")
endif()
string(JSON diagnostic_path ERROR_VARIABLE json_error GET "${output}" path)
string(JSON asset_id ERROR_VARIABLE json_error GET "${output}" asset_id)
string(JSON graph_id ERROR_VARIABLE json_error GET "${output}" graph_id)
string(JSON node_id ERROR_VARIABLE json_error GET "${output}" node_id)
string(JSON pin_id ERROR_VARIABLE json_error GET "${output}" pin_id)
string(JSON exit_code ERROR_VARIABLE json_error GET "${output}" exit_code)
if(NOT "${diagnostic_path}" STREQUAL "${invalid_source_path}" OR "${asset_id}" STREQUAL "0" OR
    "${graph_id}" STREQUAL "0" OR "${node_id}" STREQUAL "0" OR "${pin_id}" STREQUAL "0" OR
    NOT "${exit_code}" STREQUAL "1")
    message(FATAL_ERROR "JSON diagnostic lost its source or graph location: ${output}")
endif()

set(malformed_source_path "${WORK_DIR}/Malformed source.bf")
file(WRITE "${malformed_source_path}" "bitforge-source 99\n")
execute_process(COMMAND "${CLI}" --json validate "${malformed_source_path}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 1 OR NOT error STREQUAL "")
    message(FATAL_ERROR "JSON parse diagnostic returned the wrong streams or exit code: ${output}${error}")
endif()
string(JSON severity ERROR_VARIABLE json_error GET "${output}" severity)
string(JSON diagnostic_path ERROR_VARIABLE json_error GET "${output}" path)
string(JSON line ERROR_VARIABLE json_error GET "${output}" line)
string(JSON exit_code ERROR_VARIABLE json_error GET "${output}" exit_code)
if(NOT "${json_error}" STREQUAL "NOTFOUND" OR NOT "${severity}" STREQUAL "error" OR
    NOT "${diagnostic_path}" STREQUAL "${malformed_source_path}" OR NOT "${line}" STREQUAL "1" OR
    NOT "${exit_code}" STREQUAL "1")
    message(FATAL_ERROR "JSON parse diagnostic lost its source line: ${output} (${json_error})")
endif()

execute_process(COMMAND "${CLI}" --json unknown-command
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 2 OR NOT error STREQUAL "")
    message(FATAL_ERROR "JSON usage error returned the wrong streams or exit code: ${output}${error}")
endif()
string(JSON exit_code ERROR_VARIABLE json_error GET "${output}" exit_code)
string(JSON severity ERROR_VARIABLE json_error GET "${output}" severity)
if(NOT "${json_error}" STREQUAL "NOTFOUND" OR NOT "${exit_code}" STREQUAL "2" OR
    NOT "${severity}" STREQUAL "error")
    message(FATAL_ERROR "usage diagnostic is not valid JSON with exit code 2: ${output} (${json_error})")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4900 4901 18446744073709551615
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 4900/4901 returned 18446744073709551615")
    message(FATAL_ERROR "cross-asset enum default failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4800 4841 false 124
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "invalid enum:4890 argument")
    message(FATAL_ERROR "unknown enum case was accepted: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5301 42 42
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 5200/5301 returned 42")
    message(FATAL_ERROR "struct copy and field read failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5381 57
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 5200/5381 returned 57")
    message(FATAL_ERROR "struct replacement and field read failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5534 17
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 5200/5534 returned 17")
    message(FATAL_ERROR "nested struct defaults and replacement failed: ${output}${error}")
endif()
set(item_literal [=[struct:5290{2=42,10="Café",27=18446744073709551615}]=])
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5221 42 "${item_literal}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 5200/5221 returned 42")
    message(FATAL_ERROR "typed struct CLI argument failed: ${output}${error}")
endif()
set(slot_literal [=[struct:5292{1=struct:5290{2=17,10="slot",27=18446744073709551615}}]=])
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5501 17 "${slot_literal}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 5200/5501 returned 17")
    message(FATAL_ERROR "nested struct CLI argument failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5201
    "struct:5290{2=42,10=\"Café\",27=18446744073709551615}" 42
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 5200/5201 returned struct:5290")
    message(FATAL_ERROR "struct return assertion failed: ${output}${error}")
endif()
set(default_slot_literal [=[struct:5292{1=struct:5290{2=0,10="",27=18446744073709551615}}]=])
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5570
    "${default_slot_literal}" "${default_slot_literal}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 5200/5570 returned struct:5292")
    message(FATAL_ERROR "nested struct return assertion failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5201
    "struct:5290{2=43,10=\"Café\",27=18446744073709551615}" 42
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "returned struct does not match the expected literal")
    message(FATAL_ERROR "struct result mismatch was not rejected: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 5200 5221 42 "struct:5290{2=42}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "invalid struct:5290 argument at slot 0")
    message(FATAL_ERROR "incomplete struct CLI argument was accepted: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 390 730 valid self
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 390/730 returned valid")
    message(FATAL_ERROR "strong object retain test failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 390 740 valid self
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 390/740 returned valid")
    message(FATAL_ERROR "strong object weaken test failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 390 740 null null
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 390/740 returned null")
    message(FATAL_ERROR "null strong object test failed: ${output}${error}")
endif()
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

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 3700 3921 true true 2
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 3700/3921 returned 1")
    message(FATAL_ERROR "Boolean argument or result failed: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4000 4021 0 -9223372036854775808 -1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 4000/4021 returned 0")
    message(FATAL_ERROR "signed remainder failed at the quotient overflow boundary: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4000 4201 0
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "arithmetic fault at node 4204")
    message(FATAL_ERROR "literal negation overflow did not surface at the original node: ${output}${error}")
endif()

set(string_literal [=[Café "quote" \ path]=])
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4400 4421 "${string_literal}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 4400/4421 returned")
    message(FATAL_ERROR "string default did not survive the call and local: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4400 4441 true "${string_literal}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 4400/4441 returned 1")
    message(FATAL_ERROR "string argument did not compare equal: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4400 4481 "Café λ" "Café" " λ"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 4400/4481 returned")
    message(FATAL_ERROR "string concatenation failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 4400 4521 8
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 4400/4521 returned 8")
    message(FATAL_ERROR "concatenated UTF-8 byte length failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 3700 3921 false false 0
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "arithmetic fault at node 3926")
    message(FATAL_ERROR "Boolean graph skipped a faulting right operand: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 3700 3901 0 2
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "invalid bool argument at slot 0")
    message(FATAL_ERROR "Boolean argument accepted a value outside its type: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 700 840 4294967295 4294967294 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 700/840 returned 4294967295")
    message(FATAL_ERROR "unsigned graph arguments or result failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 700 840 0 -1 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "invalid 32-bit integer argument")
    message(FATAL_ERROR "unsigned graph did not reject a negative input: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 1000 1001 2147483647 2147483647
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 1000/1001 returned 2147483647")
    message(FATAL_ERROR "explicit i32 to u32 conversion failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 1000 1001 0 -1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "arithmetic fault at node 1005")
    message(FATAL_ERROR "explicit conversion did not report its range fault: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 1700 1780 2.0000000000000004 1.0000000000000002
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 1700/1780 returned 2\\.0000000000000004")
    message(FATAL_ERROR "binary64 CLI test lost precision: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 500 540 0.200000003 0.1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 500/540 returned 0\\.200000003")
    message(FATAL_ERROR "binary32 CLI parsing or result formatting lost precision: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 500 520 true 1.25 2.0
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 500/520 returned 1")
    message(FATAL_ERROR "binary32 function arguments were not parsed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 500 560 inf 1.0 0.0
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 500/560 returned inf")
    message(FATAL_ERROR "binary32 infinity result could not be asserted: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 500 560 nan 0.0 0.0
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 500/560 returned nan")
    message(FATAL_ERROR "binary32 NaN result could not be asserted: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 500 540 1.0 not-a-float
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "invalid f32 argument at slot 0")
    message(FATAL_ERROR "binary32 argument validation accepted malformed input: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 1700 1760 nan 0.0 0.0
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 1700/1760 returned nan")
    message(FATAL_ERROR "binary64 NaN result could not be asserted: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 2000 2321 18446744073709551615 18446744073709551614 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 2000/2321 returned 18446744073709551615")
    message(FATAL_ERROR "u64 CLI round trip failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 2000 2321 0 18446744073709551616 1
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "invalid u64 argument at slot 0")
    message(FATAL_ERROR "u64 CLI accepted an out-of-range argument: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 2000 2461 -9223372036854775808
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 2000/2461 returned -9223372036854775808")
    message(FATAL_ERROR "i64 minimum CLI result failed: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 3000 3141 4294967295
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 3000/3141 returned 4294967295")
    message(FATAL_ERROR "wide call argument validation failed: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 3300 3301 -17 1e20
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 3300/3301 returned -17")
    message(FATAL_ERROR "graph conversion did not recover: ${output}${error}")
endif()

execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 3400 3441 -1 -9223372036854775808 63
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 3400/3441 returned -1")
    message(FATAL_ERROR "signed shift did not extend its sign: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 3400 3401 0 1 32
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "arithmetic fault at node 3406")
    message(FATAL_ERROR "shift accepted its bit width as a count: ${output}${error}")
endif()

string(ASCII 9 tab)
execute_process(COMMAND "${CLI}" test "${SAMPLE_DIR}/NativeDemo.bfproj" 1300 1341 42
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "PASS 1300/1341 returned 42")
    message(FATAL_ERROR "graph call did not use both declared defaults: ${output}${error}")
endif()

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

set(diff_base "${WORK_DIR}/DiffBase.bf")
set(diff_edited "${WORK_DIR}/DiffEdited.bf")
file(WRITE "${diff_base}" [=[bitforge-source 2
asset 801 class "Diff fixture"
member 802 variable "speed" "i32" "1"
endmember
graph 810 event "Tick"
  node 811 "entry"
    pin 812 exec-out "then" "" ""
    endpin
  endnode
  node 813 "return"
    pin 814 exec-in "in" "" ""
    endpin
    pin 815 data-in "value" "i32" "1"
    endpin
  endnode
  node 816 "return"
    pin 817 exec-in "in" "" ""
    endpin
  endnode
  edge 812 814
endgraph
graph 820 function "Removed"
endgraph
]=])
file(READ "${diff_base}" diff_text)
string(REPLACE "variable \"speed\" \"i32\" \"1\"" "variable \"rate\" \"i32\" \"2\"" diff_text "${diff_text}")
string(REPLACE "data-in \"value\" \"i32\" \"1\"" "data-in \"value\" \"i32\" \"7\"\n      meta \"marker\" \"\"" diff_text "${diff_text}")
string(REPLACE "  edge 812 814" "  node 818 \"not_a_compiled_operation\"\n  endnode\n  edge 812 817" diff_text "${diff_text}")
string(REPLACE "graph 820 function \"Removed\"" "graph 830 function \"Added\"" diff_text "${diff_text}")
file(WRITE "${diff_edited}" "${diff_text}")
execute_process(COMMAND "${CLI}" diff "${diff_base}" "${diff_edited}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
string(CONCAT expected_diff
    "modified${tab}member${tab}801${tab}0${tab}0${tab}0${tab}802${tab}0${tab}0${tab}name${tab}=speed${tab}=rate\n"
    "modified${tab}member${tab}801${tab}0${tab}0${tab}0${tab}802${tab}0${tab}0${tab}default${tab}=1${tab}=2\n"
    "modified${tab}pin${tab}801${tab}810${tab}813${tab}815${tab}0${tab}0${tab}0${tab}default${tab}=1${tab}=7\n"
    "added${tab}pin${tab}801${tab}810${tab}813${tab}815${tab}0${tab}0${tab}0${tab}meta.marker${tab}-${tab}=\n"
    "added${tab}node${tab}801${tab}810${tab}818${tab}0${tab}0${tab}0${tab}0${tab}record${tab}-${tab}=not_a_compiled_operation\n"
    "removed${tab}edge${tab}801${tab}810${tab}0${tab}0${tab}0${tab}812${tab}814${tab}record${tab}-${tab}-\n"
    "added${tab}edge${tab}801${tab}810${tab}0${tab}0${tab}0${tab}812${tab}817${tab}record${tab}-${tab}-\n"
    "removed${tab}graph${tab}801${tab}820${tab}0${tab}0${tab}0${tab}0${tab}0${tab}record${tab}=Removed${tab}-\n"
    "added${tab}graph${tab}801${tab}830${tab}0${tab}0${tab}0${tab}0${tab}0${tab}record${tab}-${tab}=Added\n")
if(NOT result EQUAL 0 OR NOT output STREQUAL expected_diff)
    message(FATAL_ERROR "structured graph comparison failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" diff "${diff_base}" "${diff_base}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output STREQUAL "")
    message(FATAL_ERROR "identical graph comparison failed: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" diff "${diff_base}" "${WORK_DIR}/Missing.bf"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "could not open graph source")
    message(FATAL_ERROR "missing graph comparison did not fail: ${output}${error}")
endif()

set(merge_base "${WORK_DIR}/MergeBase.bf")
set(merge_ours "${WORK_DIR}/MergeOurs.bf")
set(merge_theirs "${WORK_DIR}/MergeTheirs.bf")
file(READ "${SAMPLE_DIR}/Source/Answer.bf" base_text)
string(REPLACE "\"42\"" "\"8\"" ours_text "${base_text}")
string(REPLACE "\"Answer\"" "\"Renamed\"" theirs_text "${base_text}")
file(WRITE "${merge_base}" "${base_text}")
file(WRITE "${merge_ours}" "${ours_text}")
file(WRITE "${merge_theirs}" "${theirs_text}")
execute_process(COMMAND "${CLI}" merge "${merge_base}" "${merge_ours}" "${merge_theirs}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "\"8\"" OR NOT output MATCHES "\"Renamed\"" OR NOT error STREQUAL "")
    message(FATAL_ERROR "independent graph merge failed: ${output}${error}")
endif()
set(merged_source "${WORK_DIR}/Merged.bf")
file(WRITE "${merged_source}" "${output}")
execute_process(COMMAND "${CLI}" validate "${merged_source}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "merged source failed semantic validation: ${output}${error}")
endif()

string(REPLACE "\"42\"" "\"9\"" theirs_text "${theirs_text}")
file(WRITE "${merge_theirs}" "${theirs_text}")
execute_process(COMMAND "${CLI}" merge "${merge_base}" "${merge_ours}" "${merge_theirs}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 3 OR NOT output STREQUAL "" OR
    NOT error MATCHES "conflict${tab}pin${tab}100${tab}101${tab}104${tab}106${tab}0${tab}0${tab}0${tab}default${tab}=42${tab}=8${tab}=9")
    message(FATAL_ERROR "graph merge did not report a conflict: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" merge "${merge_base}" "${merge_ours}" "${merge_theirs}" --favor theirs
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "\"9\"" OR NOT output MATCHES "\"Renamed\"" OR NOT error STREQUAL "")
    message(FATAL_ERROR "explicit graph merge resolution failed: ${output}${error}")
endif()
file(READ "${merge_base}" checked_base)
file(READ "${merge_ours}" checked_ours)
file(READ "${merge_theirs}" checked_theirs)
if(NOT checked_base STREQUAL base_text OR NOT checked_ours STREQUAL ours_text OR NOT checked_theirs STREQUAL theirs_text)
    message(FATAL_ERROR "graph merge modified its inputs")
endif()

file(READ "${diff_base}" wired_text)
string(REPLACE "  edge 812 814\n" "" unwired_text "${wired_text}")
string(REPLACE "edge 812 814" "edge 812 817" rewired_text "${wired_text}")
file(WRITE "${merge_base}" "${unwired_text}")
file(WRITE "${merge_ours}" "${wired_text}")
file(WRITE "${merge_theirs}" "${rewired_text}")
execute_process(COMMAND "${CLI}" merge "${merge_base}" "${merge_ours}" "${merge_theirs}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 3 OR NOT output STREQUAL "" OR
    NOT error MATCHES "conflict${tab}edge${tab}801${tab}810${tab}811${tab}812${tab}0${tab}0${tab}0${tab}connection${tab}-${tab}=812 → 814${tab}=812 → 817")
    message(FATAL_ERROR "competing wiring did not report a selectable conflict: ${output}${error}")
endif()
execute_process(COMMAND "${CLI}" merge "${merge_base}" "${merge_ours}" "${merge_theirs}" --favor theirs
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output STREQUAL rewired_text OR NOT error STREQUAL "")
    message(FATAL_ERROR "preferred-side wiring resolution failed: ${output}${error}")
endif()

message(STATUS "bitforge create, semantic validate, graph test, AOT source generation, search, references, diff and merge passed")
