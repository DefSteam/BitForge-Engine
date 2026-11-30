#pragma once

#include "GraphDocument.h"
#include "wiGraphics.h"
#include "wiCanvas.h"

#include <map>
#include <span>

namespace wi::graphics { struct CommandList; }
namespace bitforge::editor
{
	class GraphCanvas
	{
	public:
		using Id = scripting::Id;
		struct Point { float x = 0, y = 0; };
		struct Bounds { float x = 0, y = 0, width = 0, height = 0; };
		struct Hit { Id node = 0, pin = 0; };
		struct ExecutionMark { Id node; bool bytecode, native; };
		struct BreakpointMark { Id node; bool conditional; };
		struct ChangeMark { Id node; bool added; };

		void Reset();
		void Invalidate();
		void SetGraph(const scripting::GraphRevision& revision, Id graph);
		void SetBounds(Bounds new_bounds);
		void Pan(Point delta);
		void Zoom(Point at, float amount);
		Point ToGraph(Point point) const;
		Point ToView(Point point) const;
		bool Contains(Point point) const;
		Hit Pick(Point point) const;
		void Select(Hit hit);
		void Center(Id node);
		void BeginDrag(Id node, Point pointer);
		void Drag(Point pointer);
		std::optional<scripting::NodePosition> EndDrag();
		void CancelDrag();
		void SetWire(Id pin, Point pointer);
		// Marks are sorted by stable node ID. They use a separate draw batch.
		void SetExecution(std::span<const ExecutionMark> marks);
		void SetBreakpoints(std::span<const BreakpointMark> marks);
		void SetChanges(std::span<const ChangeMark> marks);
		void Draw(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const;

	private:
		struct Port
		{
			Id node;
			Point point;
			scripting::PinKind kind;
			std::string label;
		};
		struct Box
		{
			Id id;
			Point point;
			float height;
			std::string name;
			std::vector<Id> ports;
		};
		struct Wire
		{
			Id from, to;
			Bounds bounds;
			std::vector<Point> path;
		};
		struct Vertex { XMFLOAT4 position, color; };
		struct Label { Point point; float size; std::string text; };

		Point PortPoint(Id id) const;
		void Prepare() const;
		void PrepareExecution() const;

		const scripting::GraphRevision* revision = nullptr;
		Id graph = 0;
		std::vector<Box> boxes;
		std::map<Id, Port> ports;
		std::vector<Wire> wires;
		Bounds bounds;
		Point pan{30, 40};
		float scale = 1;
		Hit selected;
		Id drag = 0;
		Point drag_start, drag_initial, drag_delta;
		Id wire_start = 0;
		Point wire_pointer;
		mutable bool dirty = true;
		mutable std::vector<Vertex> vertices;
		std::vector<ExecutionMark> execution_marks;
		std::vector<BreakpointMark> breakpoint_marks;
		std::vector<ChangeMark> change_marks;
		mutable std::vector<Vertex> execution_vertices;
		mutable std::vector<Label> labels;
		mutable wi::graphics::PipelineState pipeline;
		mutable uint32_t pipeline_device = 0;
	};
}
