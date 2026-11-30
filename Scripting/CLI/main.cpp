#include "Compiler.h"
#include "CppBackend.h"
#include "EngineBindingSignatures.h"
#include "GraphSource.h"
#include "Project.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>

using namespace bitforge::scripting;

namespace
{
	int Report(const std::filesystem::path& path, Diagnostic diagnostic)
	{
		std::cerr << path.string();
		if (diagnostic.line)
			std::cerr << ':' << diagnostic.line;
		std::cerr << ": error: " << diagnostic.message << '\n';
		return 1;
	}
	int CompileCommand(const std::filesystem::path& path, std::span<const Source* const> sources,
		std::string_view command, const std::filesystem::path& destination)
	{
		using namespace wi::gameplay;
		TypeRegistry registry;
		if (!RegisterExampleActorType(registry) || !registry.Freeze())
			return Report(path, {0, "could not initialize engine bindings"});
		const TypeId actor_types[]{ACTOR_COMPONENT_TYPE};
		const auto bindings = ExportActorCommands(registry, actor_types);
		ProgramIR program;
		CompileError error;
		if (!Compile(sources, bindings, program, error))
		{
			const auto& where = error.location;
			return Report(path, {0, "[" + std::to_string(where.function.asset) + "/" +
				std::to_string(where.function.graph) + "/" + std::to_string(where.node) + "/" +
				std::to_string(where.pin) + "] " + error.message});
		}
		if (command == "ir")
		{
			WriteIR(std::cout, program);
			return std::cout ? 0 : Report(path, {0, "could not write output"});
		}

		std::ofstream output(destination, std::ios::binary | std::ios::trunc);
		if (!output)
			return Report(destination, {0, "could not open generated output"});
		WriteCpp(output, program, command == "emit-header");
		output.close();
		return output ? 0 : Report(destination, {0, "could not write generated output"});
	}

}

int main(int argc, char** argv)
{
	try
	{
		const std::string_view command = argc > 1 ? argv[1] : "";
		if (argc != 3 && argc != 4)
		{
			std::cerr << "Usage: bitforge validate <asset.bf> [layout.bflayout]\n"
				"       bitforge validate <project.bfproj>\n"
				"       bitforge canonicalize <asset.bf|layout.bflayout|project.bfproj>\n"
				"       bitforge ir <asset.bf|project.bfproj>\n"
				"       bitforge emit-cpp <asset.bf|project.bfproj> <output.cpp>\n"
				"       bitforge emit-header <asset.bf|project.bfproj> <output.h>\n"
				"       bitforge fingerprint <asset.bf>\n";
			return 2;
		}
		const auto path = std::filesystem::path(argv[2]);
		const auto extension = path.extension();
		const bool emit_cpp = command == "emit-cpp" || command == "emit-header";
		const bool compile = emit_cpp || command == "ir";
		const bool with_layout = command == "validate" && extension == ".bf" && argc == 4;
		if ((command != "validate" && command != "canonicalize" && command != "fingerprint" && !compile) ||
			(emit_cpp && argc != 4) || (argc == 4 && !with_layout && !emit_cpp) ||
			(command == "fingerprint" && extension != ".bf"))
			return Report(path, {0, "invalid command or arguments"});
		const auto destination = emit_cpp ? std::filesystem::path(argv[3]) : std::filesystem::path();
		if (emit_cpp && destination.extension() != (command == "emit-header" ? ".h" : ".cpp"))
			return Report(destination, {0, "incorrect extension for generated output"});

		std::ifstream input(path, std::ios::binary);
		if (!input)
			return Report(path, {0, "could not open file"});
		Diagnostic diagnostic;
		if (extension == ".bfproj")
		{
			Project project;
			if (!ReadProject(input, project, diagnostic))
				return Report(path, diagnostic);
			if (command == "canonicalize")
				WriteProject(std::cout, project);
			else
			{
				std::map<Id, SourceAsset> assets;
				std::filesystem::path problem;
				if (!LoadProjectAssets(path, project, assets, problem, diagnostic))
					return Report(problem, diagnostic);
				if (compile)
				{
					std::vector<const Source*> sources;
					for (const auto& [id, asset] : assets)
						sources.push_back(&asset.source);
					return CompileCommand(path, sources, command, destination);
				}
				std::cout << assets.size() << " graph asset(s) validated\n";
			}
		}
		else if (extension == ".bflayout" && command == "canonicalize")
		{
			Layout layout;
			if (!ReadLayout(input, layout, diagnostic))
				return Report(path, diagnostic);
			WriteLayout(std::cout, layout);
		}
		else if (extension == ".bf")
		{
			Source source;
			if (!ReadSource(input, source, diagnostic))
				return Report(path, diagnostic);
			if (compile)
			{
				const Source* sources[]{&source};
				return CompileCommand(path, sources, command, destination);
			}
			if (command == "canonicalize")
				WriteSource(std::cout, source);
			else if (command == "fingerprint")
				std::cout << std::hex << std::setfill('0') << std::setw(16) << SemanticFingerprint(source) << '\n';
			else if (argc == 4)
			{
				const auto layout_path = std::filesystem::path(argv[3]);
				std::ifstream layout_input(layout_path, std::ios::binary);
				if (!layout_input)
					return Report(layout_path, {0, "could not open file"});
				Layout layout;
				if (!ReadLayout(layout_input, layout, diagnostic) || !CheckLayout(source, layout, diagnostic))
					return Report(layout_path, diagnostic);
			}
		}
		else
			return Report(path, {0, "unsupported file extension for this command"});
		if (!std::cout)
			return Report(path, {0, "could not write output"});
		return 0;
	}
	catch (const std::exception& error)
	{
		return Report({}, {0, error.what()});
	}
}
