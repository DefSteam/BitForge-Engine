execute_process(COMMAND "${NM}" -C "${ARTIFACT}"
    RESULT_VARIABLE status OUTPUT_VARIABLE symbols ERROR_VARIABLE diagnostics)
if(NOT status EQUAL 0 OR NOT symbols MATCHES "bitforge::scripting::generated::graph_")
    message(FATAL_ERROR "Package is missing generated native graph code: ${diagnostics}")
endif()
if(symbols MATCHES "bitforge::scripting::(Execute\\(|VerifiedBytecode|BytecodeExecution|Compile\\(|WriteCpp\\(|Encode\\(|DebugSession|NativePatch|WritePatchCpp|GraphDocument)" OR
    symbols MATCHES "bitforge_script_patch_v[0-9]+")
    message(FATAL_ERROR "Native package contains script compiler, bytecode or patch infrastructure")
endif()
execute_process(COMMAND "${READELF}" -d "${ARTIFACT}"
    RESULT_VARIABLE status OUTPUT_VARIABLE dependencies ERROR_VARIABLE diagnostics)
if(NOT status EQUAL 0 OR dependencies MATCHES "NEEDED[^\n]*(BitForgeScript|BitForgeEditor)")
    message(FATAL_ERROR "Native package has tooling runtime dependencies: ${diagnostics}")
endif()
