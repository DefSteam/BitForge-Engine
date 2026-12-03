#include "ProjectContentRegistry.h"

#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv)
{
	try
	{
		if (argc != 3)
			throw std::runtime_error("expected a package manifest and stable asset ID");
		std::uint64_t id = 0;
		const std::string id_text = argv[2];
		const auto parsed = std::from_chars(id_text.data(), id_text.data() + id_text.size(), id);
		if (parsed.ec != std::errc{} || parsed.ptr != id_text.data() + id_text.size() || id == 0)
			throw std::runtime_error("invalid stable asset ID");
		bitforge::scripting::ProjectContentRegistry registry;
		std::string error;
		if (!registry.LoadManifest(argv[1], error))
			throw std::runtime_error(error);
		const auto* asset = registry.Find(id);
		if (asset == nullptr || !asset->resource.IsValid() || asset->resource.GetScript().empty())
			throw std::runtime_error("packaged asset did not resolve to a retained engine resource");
		std::cout << "Packaged asset " << id << " loaded from " << asset->file << '\n';
		return 0;
	}
	catch (const std::exception& exception)
	{
		std::cerr << exception.what() << '\n';
		return 1;
	}
}
