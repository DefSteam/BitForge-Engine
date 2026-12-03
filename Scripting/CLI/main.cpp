#include "Bytecode.h"
#include "Compiler.h"
#include "CppBackend.h"
#include "EngineBinding.h"
#include "EngineBindingSignatures.h"
#include "GraphDiff.h"
#include "GraphMerge.h"
#include "GraphSource.h"
#include "GraphSearch.h"
#include "NativeModule.h"
#include "Project.h"
#include "ScriptObjectStorage.h"
#include "StringStorage.h"
#include "StructStorage.h"
#include "wiScene.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <random>
#include <sstream>
#include <string_view>

using namespace bitforge::scripting;

namespace
{
	bool json_diagnostics = false;

	void WriteJsonString(std::ostream& output, std::string_view value)
	{
		static constexpr char hex[] = "0123456789abcdef";
		output << '"';
		for (const unsigned char character : value)
		{
			switch (character)
			{
			case '"': output << "\\\""; break;
			case '\\': output << "\\\\"; break;
			case '\b': output << "\\b"; break;
			case '\f': output << "\\f"; break;
			case '\n': output << "\\n"; break;
			case '\r': output << "\\r"; break;
			case '\t': output << "\\t"; break;
			default:
				if (character < 0x20)
					output << "\\u00" << hex[character >> 4] << hex[character & 0x0f];
				else
					output << static_cast<char>(character);
				break;
			}
		}
		output << '"';
	}

	std::string PathUtf8(const std::filesystem::path& path)
	{
		const auto value = path.u8string();
		return {reinterpret_cast<const char*>(value.data()), value.size()};
	}

	Diagnostic LocatedDiagnostic(std::string message, SourceLocation location)
	{
		Diagnostic diagnostic{0, std::move(message)};
		diagnostic.asset = location.function.asset;
		diagnostic.graph = location.function.graph;
		diagnostic.node = location.node;
		diagnostic.pin = location.pin;
		return diagnostic;
	}

	std::filesystem::path PathFromUtf8(std::string_view text)
	{
		std::u8string encoded;
		encoded.reserve(text.size());
		for (const auto ch : text)
			encoded.push_back(static_cast<char8_t>(static_cast<unsigned char>(ch)));
		return std::filesystem::path(encoded);
	}

	int Report(const std::filesystem::path& path, Diagnostic diagnostic)
	{
		if (json_diagnostics)
		{
			std::cout << "{\"severity\":\"error\",\"message\":";
			WriteJsonString(std::cout, diagnostic.message);
			if (!path.empty())
			{
				std::cout << ",\"path\":";
				WriteJsonString(std::cout, PathUtf8(path));
			}
			if (diagnostic.line)
				std::cout << ",\"line\":" << diagnostic.line;
			if (diagnostic.asset || diagnostic.graph || diagnostic.node || diagnostic.pin)
				std::cout << ",\"asset_id\":" << diagnostic.asset << ",\"graph_id\":" << diagnostic.graph
					<< ",\"node_id\":" << diagnostic.node << ",\"pin_id\":" << diagnostic.pin;
			std::cout << ",\"exit_code\":1}\n";
			return 1;
		}
		if (!path.empty())
			std::cerr << path.string();
		if (diagnostic.line)
			std::cerr << ':' << diagnostic.line;
		if (!path.empty())
			std::cerr << ": ";
		std::cerr << "error: " << diagnostic.message << '\n';
		return 1;
	}

	std::string CompileMessage(const CompileError& error)
	{
		const auto& where = error.location;
		return "[" + std::to_string(where.function.asset) + "/" +
			std::to_string(where.function.graph) + "/" + std::to_string(where.node) + "/" +
			std::to_string(where.pin) + "] " + error.message;
	}

	bool InitializeBindings(wi::gameplay::TypeRegistry& registry, BindingSignatures& bindings,
		std::span<const Source* const> sources, std::span<const std::string_view> native_modules)
	{
		if (!wi::gameplay::RegisterExampleActorType(registry) ||
			!RegisterProjectNativeModules(registry, native_modules) || !registry.Freeze())
			return false;
		const wi::gameplay::TypeId actor_types[]{wi::gameplay::ACTOR_COMPONENT_TYPE};
		return ExportProjectActorBindings(registry, sources, actor_types, bindings);
	}

	bool CompileSources(const std::filesystem::path& path, std::span<const Source* const> sources,
		std::span<const std::string_view> native_modules,
		wi::gameplay::TypeRegistry& registry, BindingSignatures& bindings, ProgramIR& program,
		Diagnostic& diagnostic)
	{
		if (!InitializeBindings(registry, bindings, sources, native_modules))
		{
			diagnostic = {0, "could not initialize engine bindings or project native modules; configure CMake with this project to link its native-module sources"};
			return false;
		}
		if (!ExtendScriptVariableBindings(sources, bindings))
		{
			diagnostic = {0, "script variable binding IDs collide or use unsupported declarations"};
			return false;
		}
		CompileError error;
		if (!Compile(sources, bindings, program, error))
		{
			diagnostic = LocatedDiagnostic(CompileMessage(error), error.location);
			return false;
		}
		if (program.functions.empty())
		{
			diagnostic = {0, "project contains no compilable graphs"};
			return false;
		}
		return true;
	}

	bool ReadProjectAssets(const std::filesystem::path& path, Project& project,
		std::map<Id, SourceAsset>& assets, std::filesystem::path& problem, Diagnostic& diagnostic)
	{
		std::ifstream input(path, std::ios::binary);
		if (!input)
		{
			diagnostic = {0, "could not open file"};
			problem = path;
			return false;
		}
		if (!ReadProject(input, project, diagnostic))
		{
			problem = path;
			return false;
		}
		return LoadProjectAssets(path, project, assets, problem, diagnostic);
	}

	std::vector<const Source*> SourcePointers(const std::map<Id, SourceAsset>& assets)
	{
		std::vector<const Source*> sources;
		sources.reserve(assets.size());
		for (const auto& [id, asset] : assets)
			sources.push_back(&asset.source);
		return sources;
	}

	bool WriteCppFile(const std::filesystem::path& destination, const ProgramIR& program, bool declarations,
		Diagnostic& diagnostic)
	{
		std::ofstream output(destination, std::ios::binary | std::ios::trunc);
		if (!output)
		{
			diagnostic = {0, "could not open generated output"};
			return false;
		}
		WriteCpp(output, program, declarations);
		output.close();
		if (!output)
		{
			diagnostic = {0, "could not write generated output"};
			return false;
		}
		return true;
	}

	int CompileCommand(const std::filesystem::path& path, std::span<const Source* const> sources,
		std::span<const std::string_view> native_modules,
		std::string_view command, const std::filesystem::path& destination)
	{
		wi::gameplay::TypeRegistry registry;
		BindingSignatures bindings;
		ProgramIR program;
		Diagnostic diagnostic;
		if (!CompileSources(path, sources, native_modules, registry, bindings, program, diagnostic))
			return Report(path, std::move(diagnostic));
		if (command == "validate")
		{
			std::cout << program.functions.size() << " graph(s) semantically validated\n";
			return 0;
		}
		if (command == "ir")
		{
			WriteIR(std::cout, program);
			return std::cout ? 0 : Report(path, {0, "could not write output"});
		}
		if (command == "compile")
		{
			std::error_code error;
			std::filesystem::create_directories(destination, error);
			if (error)
				return Report(destination, {0, "could not create generated output directory: " + error.message()});
			const auto cpp = destination / "BitForgeGraphs.cpp";
			const auto header = destination / "BitForgeGraphs.h";
			if (!WriteCppFile(cpp, program, false, diagnostic))
				return Report(cpp, std::move(diagnostic));
			if (!WriteCppFile(header, program, true, diagnostic))
				return Report(header, std::move(diagnostic));
			std::cout << "Compiled " << program.functions.size() << " graph(s) to " << destination.string() << '\n';
			return 0;
		}
		if (destination.extension() != (command == "emit-header" ? ".h" : ".cpp"))
			return Report(destination, {0, "incorrect extension for generated output"});
		if (!WriteCppFile(destination, program, command == "emit-header", diagnostic))
			return Report(destination, std::move(diagnostic));
		return 0;
	}

	bool ParseInteger(std::string_view text, std::int32_t& value)
	{
		const auto* first = text.data();
		const auto* last = first + text.size();
		const auto result = std::from_chars(first, last, value);
		return result.ec == std::errc{} && result.ptr == last;
	}

	bool ParseId(std::string_view text, Id& value)
	{
		const auto* first = text.data();
		const auto* last = first + text.size();
		const auto result = std::from_chars(first, last, value);
		return result.ec == std::errc{} && result.ptr == last && value != 0;
	}

	void WriteTabField(std::ostream& output, std::string_view text)
	{
		for (const char value : text)
		{
			switch (value)
			{
			case '\\': output << "\\\\"; break;
			case '\t': output << "\\t"; break;
			case '\r': output << "\\r"; break;
			case '\n': output << "\\n"; break;
			default: output << value; break;
			}
		}
	}

	bool ReadComparisonSource(const std::filesystem::path& path, Source& source, Diagnostic& diagnostic)
	{
		if (path.extension() != ".bf")
		{
			diagnostic = {0, "graph comparison expects .bf source files"};
			return false;
		}
		std::ifstream input(path, std::ios::binary);
		if (!input)
		{
			diagnostic = {0, "could not open graph source"};
			return false;
		}
		return ReadSource(input, source, diagnostic);
	}

	void WriteOptionalTabField(std::ostream& output, const std::optional<std::string>& value)
	{
		output << (value ? '=' : '-');
		if (value)
			WriteTabField(output, *value);
	}

	int DiffCommand(const std::filesystem::path& base, const std::filesystem::path& edited)
	{
		Source before, after;
		for (const auto& [path, source] : {std::pair{&base, &before}, std::pair{&edited, &after}})
		{
			Diagnostic diagnostic;
			if (!ReadComparisonSource(*path, *source, diagnostic))
				return Report(*path, std::move(diagnostic));
		}
		for (const auto& change : DiffGraphSources(before, after))
		{
			const auto& where = change.location;
			std::cout << GraphChangeName(change.kind) << '\t' << GraphChangeName(change.record) << '\t'
				<< where.function.asset << '\t' << where.function.graph << '\t' << where.node << '\t' << where.pin
				<< '\t' << change.member << '\t' << change.edge.source << '\t' << change.edge.destination << '\t';
			WriteTabField(std::cout, change.field);
			std::cout << '\t';
			WriteOptionalTabField(std::cout, change.before);
			std::cout << '\t';
			WriteOptionalTabField(std::cout, change.after);
			std::cout << '\n';
		}
		return 0;
	}

	int MergeCommand(const std::filesystem::path& base, const std::filesystem::path& ours,
		const std::filesystem::path& theirs, GraphMergePreference preference)
	{
		Source ancestor, local, incoming;
		for (const auto& [path, source] : {std::pair{&base, &ancestor}, std::pair{&ours, &local}, std::pair{&theirs, &incoming}})
		{
			Diagnostic diagnostic;
			if (!ReadComparisonSource(*path, *source, diagnostic))
				return Report(*path, std::move(diagnostic));
		}

		const auto merged = MergeGraphSources(ancestor, local, incoming, preference);
		if (merged.source)
		{
			WriteSource(std::cout, *merged.source);
			std::cout.flush();
			return std::cout ? 0 : Report({}, {0, "could not write merged graph source"});
		}
		for (const auto& conflict : merged.conflicts)
		{
			const auto& where = conflict.location;
			std::cerr << "conflict\t" << GraphChangeName(conflict.record) << '\t' << where.function.asset << '\t'
				<< where.function.graph << '\t' << where.node << '\t' << where.pin << '\t' << conflict.member << '\t'
				<< conflict.edge.source << '\t' << conflict.edge.destination << '\t';
			WriteTabField(std::cerr, conflict.field);
			for (const auto* value : {&conflict.base, &conflict.ours, &conflict.theirs})
			{
				std::cerr << '\t';
				WriteOptionalTabField(std::cerr, *value);
			}
			std::cerr << '\t';
			WriteTabField(std::cerr, conflict.reason);
			std::cerr << '\n';
		}
		return 3;
	}

	int SearchCommand(const std::filesystem::path& path, std::string_view query, GraphSymbol symbol)
	{
		const auto search = [&](const std::filesystem::path& file, const Source& source)
		{
			for (const auto& hit : query.empty() ? FindGraphReferences(source, symbol) : FindGraphText(source, query))
			{
				const auto& where = hit.location;
				std::cout << GraphHitKindName(hit.kind) << '\t' << where.function.asset << '\t'
					<< where.function.graph << '\t' << where.node << '\t' << where.pin << '\t' << hit.member << '\t';
				WriteTabField(std::cout, hit.label);
				std::cout << '\t';
				WriteTabField(std::cout, file.generic_string());
				std::cout << '\n';
			}
		};
		Diagnostic diagnostic;
		if (path.extension() == ".bfproj")
		{
			Project project;
			std::map<Id, SourceAsset> assets;
			std::filesystem::path problem;
			if (!ReadProjectAssets(path, project, assets, problem, diagnostic))
				return Report(problem, std::move(diagnostic));
			for (const auto& [id, asset] : assets)
				search(asset.file, asset.source);
		}
		else if (path.extension() == ".bf")
		{
			std::ifstream input(path, std::ios::binary);
			if (!input)
				return Report(path, {0, "could not open file"});
			Source source;
			if (!ReadSource(input, source, diagnostic))
				return Report(path, std::move(diagnostic));
			search(path, source);
		}
		else
			return Report(path, {0, "search requires a .bf source or .bfproj project"});
		return std::cout ? 0 : Report(path, {0, "could not write output"});
	}

	const char* FaultName(Fault fault)
	{
		switch (fault)
		{
		case Fault::None: return "none";
		case Fault::InvalidEntry: return "invalid entry";
		case Fault::InvalidArguments: return "invalid arguments";
		case Fault::InstructionLimit: return "instruction limit";
		case Fault::StackLimit: return "stack limit";
		case Fault::Arithmetic: return "arithmetic";
		case Fault::Native: return "native binding";
		case Fault::Runtime: return "runtime";
		case Fault::Cancelled: return "cancelled";
		}
		return "unknown";
	}

	int TestCommand(const std::filesystem::path& path, FunctionId entry,
		std::string_view expected_text, std::span<const std::string_view> argument_text)
	{
		Project project;
		std::map<Id, SourceAsset> assets;
		std::filesystem::path problem;
		Diagnostic diagnostic;
		if (!ReadProjectAssets(path, project, assets, problem, diagnostic))
			return Report(problem, std::move(diagnostic));

		auto sources = SourcePointers(assets);
		const auto native_modules = RequiredProjectModules(project);
		wi::gameplay::TypeRegistry registry;
		BindingSignatures bindings;
		ProgramIR program;
		if (!CompileSources(path, sources, native_modules, registry, bindings, program, diagnostic))
			return Report(path, std::move(diagnostic));
		const auto function = program.functions.find(entry);
		if (function == program.functions.end() || function->second.kind != GraphKind::Function)
			return Report(path, {0, "test target is not a compiled function graph"});

		const auto& signature = function->second.signature;
		wi::scene::Scene scene;
		scene.Entity_CreateTransform("Non-actor CLI query target");
		wi::gameplay::ObjectRuntime objects(scene, registry);
		auto actor_type = wi::gameplay::ACTOR_COMPONENT_TYPE;
		if (const auto class_type = program.class_native_types.find(entry.asset);
			class_type != program.class_native_types.end() && class_type->second != 0)
			actor_type = class_type->second;
		const auto actor_reference = objects.CreateManagedActor(actor_type, "BitForge CLI test actor");
		const auto actor = actor_reference.Handle();
		if (!actor_reference.IsValid() || !actor)
			return Report(path, {0, "could not create a native test actor"});
		StrongObjectStorage strong_objects(objects);
		const auto strong_access = strong_objects.Access();
		StructStorage structs;
		StringStorage strings;
		const auto access = strings.Access();
		const auto parse = [&](auto&& self, ValueType type, std::string_view text, Scalar& value,
			bool quoted_string = false) -> bool {
			const auto trim = [](std::string_view input) {
				while (!input.empty() && std::isspace(static_cast<unsigned char>(input.front()))) input.remove_prefix(1);
				while (!input.empty() && std::isspace(static_cast<unsigned char>(input.back()))) input.remove_suffix(1);
				return input;
			};
			if (type != ValueType::String || quoted_string)
				text = trim(text);
			if (IsStructType(type))
			{
				if (!text.starts_with("struct:"))
					return false;
				const auto brace = text.find('{');
				Id type_id = 0;
				if (brace == std::string_view::npos || text.back() != '}' ||
					!ParseId(text.substr(7, brace - 7), type_id) || std::to_string(type_id) != text.substr(7, brace - 7) ||
					type_id != StructTypeId(type))
					return false;
				const auto layout = FindStructLayout(function->second.struct_layouts, type);
				if (layout.empty() || layout.size() > MaxStructFields)
					return false;
				std::map<Id, std::string_view> supplied;
				auto body = text.substr(brace + 1, text.size() - brace - 2);
				std::size_t cursor = 0;
				while (cursor < body.size())
				{
					while (cursor < body.size() && std::isspace(static_cast<unsigned char>(body[cursor]))) ++cursor;
					const auto id_start = cursor;
					while (cursor < body.size() && body[cursor] != '=') ++cursor;
					if (cursor == body.size()) return false;
					const auto id_text = trim(body.substr(id_start, cursor - id_start));
					Id field_id = 0;
					if (!ParseId(id_text, field_id) || std::to_string(field_id) != id_text || ++cursor == body.size())
						return false;
					while (cursor < body.size() && std::isspace(static_cast<unsigned char>(body[cursor]))) ++cursor;
					const auto value_start = cursor;
					std::size_t depth = 0;
					bool quoted = false;
					bool escaped = false;
					for (; cursor < body.size(); ++cursor)
					{
						const char character = body[cursor];
						if (quoted)
						{
							if (escaped) escaped = false;
							else if (character == '\\') escaped = true;
							else if (character == '"') quoted = false;
							continue;
						}
						if (character == '"') quoted = true;
						else if (character == '{') ++depth;
						else if (character == '}')
						{
							if (depth == 0) return false;
							--depth;
						}
						else if (character == ',' && depth == 0) break;
					}
					if (quoted || depth != 0) return false;
					const auto literal = trim(body.substr(value_start, cursor - value_start));
					if (literal.empty() || !supplied.emplace(field_id, literal).second) return false;
					if (cursor < body.size())
					{
						++cursor;
						if (cursor == body.size()) return false;
					}
				}
				if (supplied.size() != layout.size()) return false;
				std::array<StructField, MaxStructFields> fields{};
				for (std::size_t index = 0; index < layout.size(); ++index)
				{
					const auto& declaration = layout[index];
					const auto literal = supplied.find(declaration.id);
					if (literal == supplied.end() || !self(self, declaration.type, literal->second, fields[index].value,
						declaration.type == ValueType::String))
						return false;
					fields[index].id = declaration.id;
					fields[index].type = declaration.type;
				}
				return structs.Access(strong_access).Create(type, {fields.data(), layout.size()}, value);
			}
			if (type == ValueType::String && quoted_string)
			{
				std::istringstream input{std::string(text)};
				std::string decoded;
				input >> std::quoted(decoded);
				input >> std::ws;
				return input.eof() && access.Intern(decoded, value);
			}
			if (type == ValueType::Object)
			{
				if (text == "null")
				{
					value = 0;
					return true;
				}
				if (text == "self")
				{
					const auto token = objects.ObjectValue(actor);
					if (token == 0)
						return false;
					value = EncodeU64(token);
					return true;
				}
				return false;
			}
			if (type == ValueType::StrongObject)
			{
				if (text == "null")
				{
					value = 0;
					return true;
				}
				if (text == "self")
				{
					const auto token = objects.ObjectValue(actor);
					return token != 0 && strong_access.Create(EncodeU64(token), value);
				}
				return false;
			}
			if (type == ValueType::String)
				return access.Intern(text, value);
			if (IsEnumType(type))
			{
				Id id;
				if (!ParseId(text, id) || !std::ranges::binary_search(function->second.enum_cases.at(type), id))
					return false;
				value = EncodeU64(id);
				return true;
			}
			if (type == ValueType::F32 || type == ValueType::F64)
			{
				const bool nan = text == "nan" || text == "+nan" || text == "-nan";
				if (type == ValueType::F32)
				{
					if (nan) { value = EncodeF32(std::numeric_limits<float>::quiet_NaN()); return true; }
					if (text == "inf" || text == "+inf") { value = EncodeF32(std::numeric_limits<float>::infinity()); return true; }
					if (text == "-inf") { value = EncodeF32(-std::numeric_limits<float>::infinity()); return true; }
				}
				else
				{
					if (nan) { value = EncodeF64(std::numeric_limits<double>::quiet_NaN()); return true; }
					if (text == "inf" || text == "+inf") { value = EncodeF64(std::numeric_limits<double>::infinity()); return true; }
					if (text == "-inf") { value = EncodeF64(-std::numeric_limits<double>::infinity()); return true; }
				}
			}
			if (type == ValueType::Bool || IsNumeric(type))
				return ParseScalarLiteral(type, text, value);
			return false;
		};
		if (argument_text.size() != signature.parameters.size())
			return Report(path, {0, "test arguments must match the function's parameter count"});
		std::vector<Scalar> arguments(argument_text.size());
		const auto type_label = [](ValueType type) {
			return type == ValueType::I32 || type == ValueType::U32 ?
				std::string("32-bit integer") : std::string(TypeName(type));
		};
		for (std::size_t i = 0; i < arguments.size(); ++i)
			if (!parse(parse, signature.parameters[i], argument_text[i], arguments[i]))
				return Report(path, {0, "invalid " + type_label(signature.parameters[i]) +
					" argument at slot " + std::to_string(i)});
		Scalar expected = 0;
		bool expected_object_valid = false;
		if (signature.result == ValueType::Object || signature.result == ValueType::StrongObject)
		{
			if (expected_text == "valid")
				expected_object_valid = true;
			else if (expected_text != "null")
				return Report(path, {0, "expected object result must be 'valid' or 'null'"});
		}
		else if (signature.result != ValueType::String && !parse(parse, signature.result, expected_text, expected))
			return Report(path, {0, "invalid expected " + type_label(signature.result) + " result"});
		const auto equal = [&](auto&& self, ValueType type, Scalar left, Scalar right) -> bool {
			if (IsStructType(type))
			{
				std::span<const StructField> left_fields;
				std::span<const StructField> right_fields;
				if (!structs.Access().Read(type, left, left_fields) || !structs.Access().Read(type, right, right_fields) ||
					left_fields.size() != right_fields.size())
					return false;
				for (std::size_t index = 0; index < left_fields.size(); ++index)
					if (left_fields[index].id != right_fields[index].id || left_fields[index].type != right_fields[index].type ||
						!self(self, left_fields[index].type, left_fields[index].value, right_fields[index].value))
						return false;
				return true;
			}
			if (type == ValueType::String)
			{
				std::string_view left_text;
				std::string_view right_text;
				return access.Read(left, left_text) && access.Read(right, right_text) && left_text == right_text;
			}
			return left == right;
		};
		const auto format = [&](Scalar value) {
			if (IsStructType(signature.result))
				return std::string(TypeName(signature.result));
			if (signature.result == ValueType::Object || signature.result == ValueType::StrongObject)
				return DecodeU64(value) == 0 ? std::string("null") : std::string("valid");
			if (signature.result == ValueType::F32)
			{
				if (std::isnan(DecodeF32(value)))
					return std::string("nan");
				char buffer[64];
				const auto formatted = std::to_chars(buffer, buffer + sizeof(buffer), DecodeF32(value),
					std::chars_format::general, std::numeric_limits<float>::max_digits10);
				return std::string(buffer, formatted.ptr);
			}
			if (signature.result == ValueType::F64)
			{
				if (std::isnan(DecodeF64(value)))
					return std::string("nan");
				char buffer[64];
				const auto formatted = std::to_chars(buffer, buffer + sizeof(buffer), DecodeF64(value),
					std::chars_format::general);
				return std::string(buffer, formatted.ptr);
			}
			if (signature.result == ValueType::U64 || IsEnumType(signature.result))
				return std::to_string(DecodeU64(value));
			return signature.result == ValueType::U32 ? std::to_string(DecodeU32(value)) : std::to_string(value);
		};

		CompileError verification_error;
		auto verified = VerifiedBytecode::Verify(Encode(program), bindings, verification_error);
		if (!verified)
			return Report(path, LocatedDiagnostic("bytecode verification failed: " + CompileMessage(verification_error),
				verification_error.location));
		ActorBinding native_host{objects, actor, registry};
		native_host.objects = MakeObjectAccess(objects);
		native_host.strings = access;
		native_host.structs = structs.Access(strong_access);
		native_host.strong_objects = strong_access;
		auto host = native_host.Host();
		host.strings = access;
		host.structs = structs.Access(strong_access);
		host.strong_objects = strong_access;
		const auto result = Execute(*verified, entry, arguments, host);
		if (result.fault != Fault::None)
			return Report(path, LocatedDiagnostic("test execution failed with " + std::string(FaultName(result.fault)) +
				" fault at node " + std::to_string(result.location.node), result.location));
		if (signature.result == ValueType::String)
		{
			std::string_view actual;
			if (!access.Read(result.value, actual))
				return Report(path, {0, "invalid string result handle"});
			if (actual != expected_text)
				return Report(path, {0, "expected " + std::string(expected_text) + ", received " + std::string(actual)});
			std::cout << "PASS " << entry.asset << '/' << entry.graph << " returned " << std::quoted(actual) << '\n';
			return 0;
		}
		if (signature.result == ValueType::Object || signature.result == ValueType::StrongObject)
		{
			bool actual_valid = false;
			if (signature.result == ValueType::Object)
				actual_valid = objects.IsObjectValueValid(DecodeU64(result.value));
			else
			{
				Scalar object = 0;
				actual_valid = strong_access.ToObject(result.value, object) &&
					objects.IsObjectValueValid(DecodeU64(object));
			}
			if (actual_valid != expected_object_valid)
				return Report(path, {0, "expected " + std::string(expected_object_valid ? "valid" : "null") +
					" object result, received " + format(result.value)});
			std::cout << "PASS " << entry.asset << '/' << entry.graph << " returned " << format(result.value) << '\n';
			return 0;
		}
		if (IsStructType(signature.result))
		{
			if (!equal(equal, signature.result, result.value, expected))
				return Report(path, {0, "returned struct does not match the expected literal"});
			std::cout << "PASS " << entry.asset << '/' << entry.graph << " returned " << format(result.value) << '\n';
			return 0;
		}
		bool matches = result.value == expected;
		if (signature.result == ValueType::F32)
		{
			const auto actual = DecodeF32(result.value);
			const auto wanted = DecodeF32(expected);
			matches = actual == wanted || (std::isnan(actual) && std::isnan(wanted));
		}
		else if (signature.result == ValueType::F64)
		{
			const auto actual = DecodeF64(result.value);
			const auto wanted = DecodeF64(expected);
			matches = actual == wanted || (std::isnan(actual) && std::isnan(wanted));
		}
		if (!matches)
			return Report(path, {0, "expected " + format(expected) + ", received " + format(result.value)});
		std::cout << "PASS " << entry.asset << '/' << entry.graph << " returned " << format(result.value) << '\n';
		return 0;
	}

	int CreateCommand(const std::filesystem::path& directory, std::string name)
	{
		if (name.empty())
			name = directory.filename().string();
		if (name.empty() || std::any_of(name.begin(), name.end(), [](unsigned char value) { return value < 0x20; }))
			return Report(directory, {0, "project name must be non-empty and contain no control characters"});

		std::error_code error;
		if (!std::filesystem::create_directories(directory, error) || error)
			return Report(directory, {0, "project directory must not already exist"});

		try
		{
			std::random_device entropy;
			std::seed_seq seed{entropy(), entropy(), entropy(), entropy(),
				static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count())};
			std::mt19937_64 random(seed);
			const Id asset_id = random() % (std::numeric_limits<Id>::max() - 8) + 1;
			Source source;
			source.id = asset_id;
			source.kind = AssetKind::Library;
			source.name = name;
			Graph graph;
			graph.kind = GraphKind::Function;
			graph.name = "Answer";
			Node entry;
			entry.operation = "entry";
			entry.pins.emplace(asset_id + 2, Pin{PinKind::ExecOut, "then", "", "", {}});
			Node result;
			result.operation = "return";
			result.pins.emplace(asset_id + 3, Pin{PinKind::ExecIn, "in", "", "", {}});
			result.pins.emplace(asset_id + 4, Pin{PinKind::DataIn, "value", "i32", "42", {}});
			graph.nodes.emplace(asset_id + 1, std::move(entry));
			graph.nodes.emplace(asset_id + 5, std::move(result));
			graph.edges.push_back({asset_id + 2, asset_id + 3});
			source.graphs.emplace(asset_id + 6, std::move(graph));
			Layout layout;
			layout.source = asset_id;
			layout.nodes[asset_id + 6][asset_id + 1] = {-180 * 1024, 0};
			layout.nodes[asset_id + 6][asset_id + 5] = {180 * 1024, 0};
			Project project;
			project.name = std::move(name);
			project.source_roots.emplace_back("Source");

			std::filesystem::create_directories(directory / "Source");
			const auto write = [](const std::filesystem::path& file, auto writer)
			{
				std::ofstream output(file, std::ios::binary | std::ios::trunc);
				if (!output)
					return false;
				writer(output);
				output.close();
				return static_cast<bool>(output);
			};
			if (!write(directory / "Project.bfproj", [&](auto& output) { WriteProject(output, project); }) ||
				!write(directory / "Source" / "Main.bf", [&](auto& output) { WriteSource(output, source); }) ||
				!write(directory / "Source" / "Main.bflayout", [&](auto& output) { WriteLayout(output, layout); }))
			{
				std::filesystem::remove_all(directory, error);
				return Report(directory, {0, "could not write starter project files"});
			}
		}
		catch (const std::exception& exception)
		{
			std::filesystem::remove_all(directory, error);
			return Report(directory, {0, exception.what()});
		}
		std::cout << "Created " << (directory / "Project.bfproj").string() << '\n';
		return 0;
	}

	void Usage()
	{
		if (json_diagnostics)
		{
			std::cout << "{\"severity\":\"error\",\"message\":\"invalid command arguments\",\"exit_code\":2}\n";
			return;
		}
		std::cerr << "Usage: bitforge [--json] <command> [arguments...]\n"
			"       bitforge create <new-directory> [name]\n"
			"       bitforge move-asset <project.bfproj> <asset-id> <new-project-relative-path>\n"
			"       bitforge validate <asset.bf> [layout.bflayout]\n"
			"       bitforge validate <project.bfproj>\n"
			"       bitforge compile <asset.bf|project.bfproj> <output-directory>\n"
			"       bitforge test <project.bfproj> <asset-id> <graph-id> <expected-value> [argument-value ...]\n"
			"       bitforge canonicalize <asset.bf|layout.bflayout|project.bfproj>\n"
			"       bitforge ir <asset.bf|project.bfproj>\n"
			"       bitforge emit-cpp <asset.bf|project.bfproj> <output.cpp>\n"
			"       bitforge emit-header <asset.bf|project.bfproj> <output.h>\n"
			"       bitforge fingerprint <asset.bf>\n"
			"       bitforge diff <base.bf> <edited.bf>\n"
			"       bitforge merge <base.bf> <ours.bf> <theirs.bf> [--favor ours|theirs]\n"
			"       bitforge search <asset.bf|project.bfproj> <text>\n"
			"       bitforge references <asset.bf|project.bfproj> <asset-id> <graph|member> <id>\n"
			"       bitforge --json <command> [arguments...]  (emit structured error diagnostics)\n";
	}
}

int main(int argc, char** argv)
{
	try
	{
		if (argc > 1 && std::string_view(argv[1]) == "--json")
		{
			json_diagnostics = true;
			++argv;
			--argc;
		}
		const std::string_view command = argc > 1 ? argv[1] : "";
		if (command == "create")
		{
			if (argc != 3 && argc != 4)
			{
				Usage();
				return 2;
			}
			return CreateCommand(argv[2], argc == 4 ? argv[3] : "");
		}
		if (command == "move-asset")
		{
			if (argc != 5)
			{
				Usage();
				return 2;
			}
			Id asset_id = 0;
			if (!ParseId(argv[3], asset_id) || asset_id == 0)
				return Report(argv[2], {0, "asset ID must be a nonzero integer"});
			std::filesystem::path problem;
			Diagnostic diagnostic;
			if (!MoveProjectAsset(argv[2], asset_id, PathFromUtf8(argv[4]), problem, diagnostic))
				return Report(problem, std::move(diagnostic));
			std::cout << "Moved project asset " << asset_id << " to " << argv[4] << '\n';
			return 0;
		}
		if (command == "test")
		{
			if (argc < 6)
			{
				Usage();
				return 2;
			}
			FunctionId entry;
			if (!ParseId(argv[3], entry.asset) || !ParseId(argv[4], entry.graph))
				return Report(argv[2], {0, "asset ID and graph ID must be valid integers"});
			std::vector<std::string_view> arguments;
			for (int i = 6; i < argc; ++i)
				arguments.emplace_back(argv[i]);
			return TestCommand(argv[2], entry, argv[5], arguments);
		}

		if (command == "search" || command == "references")
		{
			const bool find_text = command == "search";
			if (argc != (find_text ? 4 : 6))
			{
				Usage();
				return 2;
			}
			if (find_text)
			{
				const std::string_view query = argv[3];
				if (query.empty())
					return Report(argv[2], {0, "search text must not be empty"});
				return SearchCommand(argv[2], query, {});
			}
			GraphSymbol symbol{};
			const std::string_view kind = argv[4];
			if ((kind != "graph" && kind != "member") || !ParseId(argv[3], symbol.asset) || !ParseId(argv[5], symbol.id))
				return Report(argv[2], {0, "references requires a graph or member kind and two nonzero IDs"});
			symbol.kind = kind == "graph" ? GraphSymbolKind::Graph : GraphSymbolKind::Member;
			return SearchCommand(argv[2], {}, symbol);
		}

		if (command == "diff")
		{
			if (argc != 4)
			{
				Usage();
				return 2;
			}
			return DiffCommand(argv[2], argv[3]);
		}
		if (command == "merge")
		{
			if (argc == 5)
				return MergeCommand(argv[2], argv[3], argv[4], GraphMergePreference::None);
			if (argc == 7 && std::string_view(argv[5]) == "--favor")
			{
				const std::string_view side = argv[6];
				if (side == "ours" || side == "theirs")
					return MergeCommand(argv[2], argv[3], argv[4],
						side == "ours" ? GraphMergePreference::Ours : GraphMergePreference::Theirs);
			}
			Usage();
			return 2;
		}

		const bool emit_cpp = command == "emit-cpp" || command == "emit-header";
		const bool emit_all = command == "compile";
		const bool compile = emit_all || command == "ir" || emit_cpp;
		const bool valid_arguments =
			(command == "validate" && (argc == 3 || argc == 4)) ||
			((command == "canonicalize" || command == "fingerprint" || command == "ir") && argc == 3) ||
			((emit_all || emit_cpp) && argc == 4);
		if (!valid_arguments ||
			(command == "validate" && argc == 4 && std::filesystem::path(argv[2]).extension() != ".bf"))
		{
			Usage();
			return 2;
		}

		const auto path = std::filesystem::path(argv[2]);
		const auto extension = path.extension();
		Diagnostic diagnostic;
		if (command == "fingerprint" && extension != ".bf")
			return Report(path, {0, "fingerprint requires a .bf source file"});
		const auto destination = (emit_cpp || command == "compile") ? std::filesystem::path(argv[3]) : std::filesystem::path();

		if (extension == ".bfproj")
		{
			if (command == "canonicalize")
			{
				std::ifstream input(path, std::ios::binary);
				Project project;
				if (!input || !ReadProject(input, project, diagnostic))
					return Report(path, diagnostic.message.empty() ? Diagnostic{0, "could not open file"} : std::move(diagnostic));
				WriteProject(std::cout, project);
				return std::cout ? 0 : Report(path, {0, "could not write output"});
			}
			Project project;
			std::map<Id, SourceAsset> assets;
			std::filesystem::path problem;
			if (!ReadProjectAssets(path, project, assets, problem, diagnostic))
				return Report(problem, std::move(diagnostic));
			if (command == "compile" || command == "validate" || command == "ir" || emit_cpp)
			{
				auto sources = SourcePointers(assets);
				const auto native_modules = RequiredProjectModules(project);
				return CompileCommand(path, sources, native_modules, command, destination);
			}
			return Report(path, {0, "unsupported command for project"});
		}

		std::ifstream input(path, std::ios::binary);
		if (!input)
			return Report(path, {0, "could not open file"});
		if (extension == ".bflayout" && command == "canonicalize")
		{
			Layout layout;
			if (!ReadLayout(input, layout, diagnostic))
				return Report(path, std::move(diagnostic));
			WriteLayout(std::cout, layout);
		}
		else if (extension == ".bf")
		{
			Source source;
			if (!ReadSource(input, source, diagnostic))
				return Report(path, std::move(diagnostic));
			if (command == "fingerprint")
			{
				std::cout << std::hex << std::setfill('0') << std::setw(16) << SemanticFingerprint(source) << '\n';
				return 0;
			}
			if (command == "canonicalize")
				WriteSource(std::cout, source);
			else if (compile || command == "validate")
			{
				if (command == "validate" && argc == 4)
				{
					const auto layout_path = std::filesystem::path(argv[3]);
					std::ifstream layout_input(layout_path, std::ios::binary);
					Layout layout;
					if (!layout_input || !ReadLayout(layout_input, layout, diagnostic) || !CheckLayout(source, layout, diagnostic))
						return Report(layout_path, diagnostic.message.empty() ? Diagnostic{0, "could not open layout"} : std::move(diagnostic));
				}
				const Source* sources[]{&source};
				return CompileCommand(path, sources, {}, command, destination);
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
