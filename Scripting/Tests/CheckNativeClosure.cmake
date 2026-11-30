execute_process(COMMAND "${NM}" -C "${ARTIFACT}"
    RESULT_VARIABLE status OUTPUT_VARIABLE symbols ERROR_VARIABLE diagnostics)
if(NOT status EQUAL 0 OR NOT symbols MATCHES "bitforge::scripting::generated::graph_300_301")
    message(FATAL_ERROR "Native graph code could not be identified in the executable: ${diagnostics}")
endif()
if(symbols MATCHES "bitforge::scripting::(Execute\\(|VerifiedBytecode|BytecodeExecution|Compile\\(|WriteCpp\\(|Encode\\(|DebugSession|NativePatch|WritePatchCpp|GraphDocument)" OR
    symbols MATCHES "bitforge_script_patch_v[0-9]+")
    message(FATAL_ERROR "Native executable contains script compiler or bytecode execution symbols")
endif()
execute_process(COMMAND "${READELF}" -d "${ARTIFACT}" RESULT_VARIABLE status OUTPUT_VARIABLE dependencies)
if(NOT status EQUAL 0 OR dependencies MATCHES "NEEDED[^\n]*(BitForgeScript|BitForgeEditor)")
    message(FATAL_ERROR "Native executable records tooling dependencies")
endif()
