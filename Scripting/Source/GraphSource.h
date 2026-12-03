#pragma once

#include "SourceId.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bitforge::scripting
{
	inline constexpr std::size_t MaxSourceBytes = 32 * 1024 * 1024;
	inline constexpr char BaseClassMetadataKey[] = "base_class";
	inline constexpr char NativeBaseClassMetadataKey[] = "native_base";

	enum class AssetKind { Class, Library };
	enum class GraphKind { Event, Function, Macro, Construction, Collapsed };
	enum class PinKind { DataIn, DataOut, ExecIn, ExecOut };
	enum class MemberKind { Variable, Function, Graph, Enum, Struct };

	std::string_view SourceKindName(AssetKind kind);
	std::string_view SourceKindName(GraphKind kind);
	std::string_view SourceKindName(PinKind kind);
	std::string_view SourceKindName(MemberKind kind);
	constexpr bool IsOutputPin(PinKind kind) { return kind == PinKind::DataOut || kind == PinKind::ExecOut; }
	constexpr bool IsExecPin(PinKind kind) { return kind == PinKind::ExecIn || kind == PinKind::ExecOut; }

	struct Member
	{
		MemberKind kind = MemberKind::Variable;
		std::string name;
		std::string type;
		std::string default_value;
		std::map<std::string, std::string> metadata;
		bool operator==(const Member&) const = default;
	};

	struct Pin
	{
		PinKind kind = PinKind::DataIn;
		std::string name;
		std::string type;
		std::string default_value;
		std::map<std::string, std::string> metadata;
		bool operator==(const Pin&) const = default;
	};

	struct Node
	{
		std::string operation;
		std::map<Id, Pin> pins;
		std::map<std::string, std::string> metadata;
		bool operator==(const Node&) const = default;
	};

	inline constexpr char ParameterDefaultKey[] = "default";
	inline constexpr char StructParentKey[] = "struct_parent";
	inline constexpr char StructFieldKey[] = "struct_field";
	inline bool IsStructFieldPin(const Pin& pin)
	{
		return pin.metadata.contains(StructParentKey) || pin.metadata.contains(StructFieldKey);
	}
	Id ReadPinReference(const Pin& pin, const char* key);
	bool HasExpandedStructPin(const Node& node, Id parent);
	inline bool IsFunctionParameter(GraphKind graph, const Node& node, const Pin& pin)
	{
		return graph == GraphKind::Function && node.operation == "entry" &&
			pin.kind == PinKind::DataOut && !IsStructFieldPin(pin);
	}

	// A missing optional denotes a pin that cannot have an authored default.
	std::optional<std::string_view> EditablePinDefault(GraphKind graph, const Node& node, const Pin& pin);

	struct Edge
	{
		Id source = 0;
		Id destination = 0;
		auto operator<=>(const Edge&) const = default;
	};

	struct Graph
	{
		GraphKind kind = GraphKind::Function;
		std::string name;
		std::map<Id, Node> nodes;
		std::vector<Edge> edges;
		std::map<std::string, std::string> metadata;
		bool operator==(const Graph&) const = default;
	};

	struct Source
	{
		Id id = 0;
		AssetKind kind = AssetKind::Class;
		std::string name;
		std::map<Id, Member> members;
		std::map<Id, Graph> graphs;
		std::map<std::string, std::string> metadata;
	};

	struct NodePosition
	{
		// Signed canvas coordinates in units of 1/1024 of a logical pixel.
		std::int64_t x = 0;
		std::int64_t y = 0;
		bool operator==(const NodePosition&) const = default;
	};

	struct Layout
	{
		Id source = 0;
		std::map<Id, std::map<Id, NodePosition>> nodes;
	};

	struct Diagnostic
	{
		std::size_t line = 0;
		std::string message;
		Id asset = 0;
		Id graph = 0;
		Id node = 0;
		Id pin = 0;
	};

	// The caller supplies a writable diagnostic. On failure the output model
	// retains its previous value. No semantic compilation is done here.
	bool ReadSource(std::istream& input, Source& source, Diagnostic& diagnostic);
	bool ReadLayout(std::istream& input, Layout& layout, Diagnostic& diagnostic);

	// Writers expect models with valid record structure and printable fields.
	// Persisting an editor transaction should validate it before replacing files.
	void WriteSource(std::ostream& output, const Source& source);
	void WriteLayout(std::ostream& output, const Layout& layout);

	// Stable fingerprint of normalized logic. Cache lookups must also verify
	// source/dependency identity and toolchain configuration before reuse.
	std::uint64_t SemanticFingerprint(const Source& source);
	bool CheckLayout(const Source& source, const Layout& layout, Diagnostic& diagnostic);
}
