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
				"       bitforge fingerprint <asset.bf>\n";
			return 2;
		}
		const auto path = std::filesystem::path(argv[2]);
		const auto extension = path.extension();
		if ((command != "validate" && command != "canonicalize" && command != "fingerprint") ||
			(argc == 4 && (command != "validate" || extension != ".bf")) ||
			(command == "fingerprint" && extension != ".bf"))
			return Report(path, {0, "invalid command or arguments"});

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
