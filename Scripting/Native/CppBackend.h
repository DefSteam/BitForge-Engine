#pragma once

#include "Compiler.h"

#include <set>

namespace bitforge::scripting
{
	// Emits a translation unit or its matching declaration header. Input is
	// compiler-produced IR. User-provided names and strings never become C++.
	void WriteCpp(std::ostream& output, const ProgramIR& program, bool declarations);
	void WritePatchCpp(std::ostream& output, const ProgramIR& program, const std::set<FunctionId>& functions,
		std::uint64_t generation);
}
