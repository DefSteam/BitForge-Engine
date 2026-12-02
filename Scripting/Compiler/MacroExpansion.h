#pragma once

#include "Compiler.h"

#include <vector>

namespace bitforge::scripting::detail
{
	struct MacroDefinition
	{
		const Graph* graph = nullptr;
		std::map<Id, Pin> ports;
		std::map<std::string, std::string> parameters;
	};
	using MacroDefinitions = std::map<FunctionId, MacroDefinition>;
	bool PrepareGenericFunctions(std::span<const Source* const> input, std::vector<Source>& sources,
		CompileError& error);
	bool LoadMacros(std::span<const Source* const> assets, MacroDefinitions& macros, CompileError& error);
	bool HasMacroCalls(const Graph& graph);
	bool ExpandMacroCalls(Graph& graph, FunctionId caller, const MacroDefinitions& macros,
		std::map<Id, Id>& node_origins, std::map<Id, Id>& pin_origins, CompileError& error);
}
