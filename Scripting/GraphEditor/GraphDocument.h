#pragma once

#include "GraphSource.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace bitforge::scripting
{
	// The graph canvas and the surrounding UI share this authoring model.
	// Revisions do not include transient selection, drag previews, or play state.
	struct GraphRevision
	{
		Source logic;
		Layout layout;
	};

	struct GraphPinAddress
	{
		Id graph, node, pin;
		auto operator<=>(const GraphPinAddress&) const = default;
	};

	class GraphDocument
	{
	public:
		static std::optional<GraphDocument> Open(const std::filesystem::path& path, Diagnostic& diagnostic);
		static std::optional<GraphDocument> Create(Source source, Diagnostic& diagnostic);

		const GraphRevision& Current() const { return *history[position]; }
		std::shared_ptr<const GraphRevision> Snapshot() const { return history[position]; }
		const GraphRevision* Saved() const { return saved.get(); }
		const std::filesystem::path& Path() const { return path; }
		bool IsDirty() const { return Snapshot() != saved; }
		Id NewId();

		bool AddVariable(Id id, std::string name, std::string type, std::string default_value,
			Diagnostic& diagnostic);
		bool SetBaseClass(Id base_class, Diagnostic& diagnostic);
		bool SetNativeBaseType(Id native_base_type, Diagnostic& diagnostic);
		bool UpdateVariable(Id id, std::string name, std::string type, std::string default_value,
			Diagnostic& diagnostic);
		bool AddGraph(Id id, GraphKind kind, std::string name, Diagnostic& diagnostic);
		bool RemoveGraph(Id id, std::span<const Source* const> project_assets, Diagnostic& diagnostic);
		bool RenameGraphs(const std::map<Id, std::string>& names, Diagnostic& diagnostic);
		std::optional<GraphPinAddress> AddParameter(Id graph, std::string name, std::string type,
			std::string default_value, Diagnostic& diagnostic);
		std::optional<GraphPinAddress> AddMacroPort(Id graph, Id boundary, std::string name, std::string type,
			std::string default_value, Diagnostic& diagnostic);
		std::optional<Id> AddCall(Id graph, const Source& asset, Id function,
			NodePosition position, NodePosition result_position, Diagnostic& diagnostic, bool recoverable = false);
		bool RefreshMacroCall(Id graph, Id node, const Source& asset, Diagnostic& diagnostic);
		bool SetMacroCallPinType(Id graph, Id node, Id pin, std::string type,
			const Source& asset, Diagnostic& diagnostic);
		bool AddNode(Id graph, Id id, Node node, NodePosition position, Diagnostic& diagnostic);
		bool RemoveNode(Id graph, Id node, Diagnostic& diagnostic);
		bool ExpandStructPin(GraphPinAddress address, Id type_id, const Member& declaration,
			const std::map<std::string, std::string>& defaults, Diagnostic& diagnostic);
		bool CollapseStructPin(GraphPinAddress address, Diagnostic& diagnostic);
		bool Connect(Id graph, Id source_pin, Id destination_pin, Diagnostic& diagnostic);
		bool Disconnect(Id graph, Edge edge, Diagnostic& diagnostic);
		bool SetDefault(Id graph, Id node, Id pin, std::string value, Diagnostic& diagnostic);
		bool SetDefaults(const std::map<GraphPinAddress, std::string>& values, Diagnostic& diagnostic);
		bool MoveNode(Id graph, Id node, NodePosition position, Diagnostic& diagnostic);
		bool ApplyMergedRevision(GraphRevision revision, Diagnostic& diagnostic);
		bool Undo();
		bool Redo();

		// Save replaces each file atomically beside its destination. An
		// interrupted save can leave stale layout records, which Open drops.
		// An existing document refuses saves over external modifications.
		bool Save(const std::filesystem::path& destination, Diagnostic& diagnostic);

	private:
		GraphDocument(GraphRevision revision, std::filesystem::path path);
		void Commit(GraphRevision revision);
		bool GraphEdit(GraphRevision revision, Diagnostic& diagnostic);
		Id next_id = 0;
		std::filesystem::path path;
		std::vector<std::shared_ptr<const GraphRevision>> history;
		std::size_t position = 0;
		std::shared_ptr<const GraphRevision> saved;
		std::optional<std::string> disk_source;
		std::optional<std::string> disk_layout;
	};
}
