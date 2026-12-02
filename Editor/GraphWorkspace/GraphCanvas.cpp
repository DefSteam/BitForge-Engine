#include "GraphCanvas.h"

#include "wiFont.h"
#include "wiGraphicsDevice.h"
#include "wiRenderer.h"
#include "shaders/ShaderInterop_Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bitforge::editor
{
	namespace
	{
		using Point = GraphCanvas::Point;
		using Bounds = GraphCanvas::Bounds;
		constexpr float node_width = 206, header = 31, row = 20;

		bool Output(scripting::PinKind kind)
		{
			return kind == scripting::PinKind::DataOut || kind == scripting::PinKind::ExecOut;
		}

		XMFLOAT4 PortColor(scripting::PinKind kind)
		{
			using enum scripting::PinKind;
			return kind == ExecIn || kind == ExecOut ? XMFLOAT4(0.88f, 0.91f, 0.96f, 1) :
				XMFLOAT4(0.35f, 0.73f, 1, 1);
		}

		bool Intersects(Bounds a, Bounds b)
		{
			return a.x <= b.x + b.width && a.x + a.width >= b.x &&
				a.y <= b.y + b.height && a.y + a.height >= b.y;
		}

		std::vector<Point> Curve(Point a, Point b)
		{
			const float tangent = std::clamp(std::abs(b.x - a.x) * 0.5f, 35.0f, 180.0f);
			std::vector<Point> points;
			constexpr int segments = 20;
			points.reserve(segments + 1);
			for (int i = 0; i <= segments; ++i)
			{
				const float t = float(i) / segments, u = 1 - t;
				points.push_back({
					u*u*u*a.x + 3*u*u*t*(a.x+tangent) + 3*u*t*t*(b.x-tangent) + t*t*t*b.x,
					u*u*u*a.y + 3*u*u*t*a.y + 3*u*t*t*b.y + t*t*t*b.y
				});
			}
			return points;
		}
	}

	void GraphCanvas::Reset()
	{
		pan = {30, 40};
		scale = 1;
		selected = {};
		execution_marks.clear();
		drag = wire_start = 0;
		boxes.clear();
		ports.clear();
		wires.clear();
		Invalidate();
	}

	void GraphCanvas::Invalidate()
	{
		revision = nullptr;
		dirty = true;
	}

	void GraphCanvas::SetGraph(const scripting::GraphRevision& value, Id id)
	{
		if (revision == &value && graph == id)
			return;
		revision = &value;
		graph = id;
		boxes.clear();
		ports.clear();
		wires.clear();
		dirty = true;
		const auto item = value.logic.graphs.find(id);
		if (item == value.logic.graphs.end())
			return;
		const auto layout = value.layout.nodes.find(id);
		std::size_t n = 0;
		for (const auto& [node_id, node] : item->second.nodes)
		{
			Point position{float(n % 4) * 250, float(n / 4) * 180};
			++n;
			if (layout != value.layout.nodes.end())
			{
				const auto saved = layout->second.find(node_id);
				if (saved != layout->second.end())
					position = {float(saved->second.x / 1024.0), float(saved->second.y / 1024.0)};
			}
			Box box{node_id, position, header + 12, node.operation, {}};
			int input = 0, output = 0;
			std::map<Id, std::vector<Id>> fields;
			std::vector<Id> pending;
			for (const auto& [pin, spec] : node.pins)
			{
				const auto parent = scripting::StructPinReference(spec, scripting::StructParentKey);
				if (node.pins.contains(parent))
					fields[parent].push_back(pin);
				else
					pending.push_back(pin);
			}
			std::ranges::reverse(pending);
			const auto place = [&](Id pin, const scripting::Pin& spec) {
				const bool right = Output(spec.kind);
				const int line = right ? output++ : input++;
				std::string text = fields.contains(pin) ? "- " : scripting::IsStructFieldPin(spec) ? "  " : "";
				text += spec.name;
				if (!spec.type.empty())
					text += " · " + spec.type;
				box.ports.push_back(pin);
				ports.emplace(pin, Port{node_id, {position.x + (right ? node_width : 0),
					position.y + header + 12 + line * row}, spec.kind, std::move(text)});
			};
			while (!pending.empty())
			{
				const auto pin = pending.back();
				pending.pop_back();
				place(pin, node.pins.at(pin));
				if (const auto children = fields.find(pin); children != fields.end())
					pending.insert(pending.end(), children->second.rbegin(), children->second.rend());
			}
			// Keep invalid source editable and its wire endpoints available to the canvas.
			for (const auto& [pin, spec] : node.pins)
				if (!ports.contains(pin))
					place(pin, spec);
			box.height += std::max(input, output) * row;
			boxes.push_back(std::move(box));
		}
		std::stable_sort(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) { return a.point.x < b.point.x; });
		for (const auto edge : item->second.edges)
		{
			const auto a = ports.at(edge.source).point, b = ports.at(edge.destination).point;
			const Bounds region{std::min(a.x, b.x) - 180, std::min(a.y, b.y) - 5,
				std::abs(a.x - b.x) + 360, std::abs(a.y - b.y) + 10};
			wires.push_back({edge.source, edge.destination, region, Curve(a, b)});
		}
	}

	void GraphCanvas::SetBounds(Bounds new_bounds)
	{
		dirty |= bounds.x != new_bounds.x || bounds.y != new_bounds.y ||
			bounds.width != new_bounds.width || bounds.height != new_bounds.height;
		bounds = new_bounds;
	}

	void GraphCanvas::Pan(Point delta)
	{
		pan.x += delta.x;
		pan.y += delta.y;
		dirty = true;
	}

	void GraphCanvas::Zoom(Point at, float amount)
	{
		const auto anchor = ToGraph(at);
		scale = std::clamp(scale * std::pow(1.14f, amount), 0.23f, 2.5f);
		pan = {at.x - bounds.x - scale * anchor.x, at.y - bounds.y - scale * anchor.y};
		dirty = true;
	}

	Point GraphCanvas::ToGraph(Point p) const
	{
		return {(p.x - bounds.x - pan.x) / scale, (p.y - bounds.y - pan.y) / scale};
	}

	Point GraphCanvas::ToView(Point p) const
	{
		return {bounds.x + pan.x + p.x * scale, bounds.y + pan.y + p.y * scale};
	}

	bool GraphCanvas::Contains(Point p) const { return Intersects(bounds, {p.x,p.y,0,0}); }

	Point GraphCanvas::PortPoint(Id id) const
	{
		const auto& item = ports.at(id);
		return item.node == drag ? Point{item.point.x + drag_delta.x, item.point.y + drag_delta.y} : item.point;
	}

	GraphCanvas::Hit GraphCanvas::Pick(Point p) const
	{
		if (!Contains(p))
			return {};
		p = ToGraph(p);
		const float radius = 9 / scale;
		const auto begin = std::lower_bound(boxes.begin(), boxes.end(), p.x - node_width - radius,
			[](const Box& box, float x) { return box.point.x < x; });
		Hit hit;
		for (auto i = begin; i != boxes.end() && i->point.x <= p.x + radius; ++i)
		{
			for (const Id id : i->ports)
			{
				const auto point = i->id == drag ? PortPoint(id) : ports.at(id).point;
				if (std::hypot(point.x - p.x, point.y - p.y) <= radius)
					return {i->id, id};
			}
			if (Intersects({i->point.x, i->point.y, node_width, i->height}, {p.x,p.y,0,0}))
				hit = {i->id, 0};
		}
		return hit;
	}

	void GraphCanvas::Select(Hit hit) { selected = hit; dirty = true; }

	void GraphCanvas::Center(Id node)
	{
		const auto box = std::find_if(boxes.begin(), boxes.end(), [node](const Box& item) { return item.id == node; });
		if (box == boxes.end())
			return;
		const auto p = ToView({box->point.x+node_width/2,box->point.y+box->height/2});
		Pan({bounds.x+bounds.width/2-p.x,bounds.y+bounds.height/2-p.y});
	}

	void GraphCanvas::BeginDrag(Id id, Point pointer)
	{
		const auto box = std::find_if(boxes.begin(), boxes.end(), [id](const Box& item) { return item.id == id; });
		if (box == boxes.end())
			return;
		drag = id;
		drag_start = ToGraph(pointer);
		drag_initial = box->point;
		drag_delta = {};
	}

	void GraphCanvas::Drag(Point pointer)
	{
		if (drag)
		{
			const auto at = ToGraph(pointer);
			drag_delta = {at.x - drag_start.x, at.y - drag_start.y};
			dirty = true;
		}
	}

	std::optional<scripting::NodePosition> GraphCanvas::EndDrag()
	{
		const bool moved = drag && (drag_delta.x || drag_delta.y);
		CancelDrag();
		if (!moved)
			return {};
		return scripting::NodePosition{std::llround((drag_initial.x + drag_delta.x) * 1024.0),
			std::llround((drag_initial.y + drag_delta.y) * 1024.0)};
	}

	void GraphCanvas::CancelDrag() { drag = 0; dirty = true; }

	void GraphCanvas::SetWire(Id pin, Point pointer)
	{
		wire_start = pin;
		wire_pointer = pointer;
		dirty = true;
	}

	void GraphCanvas::Prepare() const
	{
		if (!dirty)
			return;
		dirty = false;
		vertices.clear();
		labels.clear();
		const auto triangle = [&](Point a, Point b, Point c, XMFLOAT4 color)
		{
			for (const auto p : {a, b, c})
				vertices.push_back({{p.x,p.y,0,1},color});
		};
		const auto rect = [&](Bounds b, XMFLOAT4 color)
		{
			Point a{b.x,b.y}, c{b.x+b.width,b.y+b.height};
			triangle(a, {c.x,a.y}, c, color);
			triangle(a, c, {a.x,c.y}, color);
		};
		const auto line = [&](Point a, Point b, float width, XMFLOAT4 color)
		{
			const float length = std::hypot(b.x-a.x,b.y-a.y);
			if (length < 0.01f)
				return;
			const Point d{(b.y-a.y)*width/length,(a.x-b.x)*width/length};
			const Point x{a.x+d.x,a.y+d.y}, y{b.x+d.x,b.y+d.y}, z{b.x-d.x,b.y-d.y}, w{a.x-d.x,a.y-d.y};
			triangle(x,y,z,color);
			triangle(x,z,w,color);
		};
		rect(bounds, {0.048f,0.058f,0.075f,1});
		const float spacing = scale * (scale < .5f ? 96 : 32);
		const XMFLOAT4 grid{0.085f,0.104f,0.131f,1};
		for (float x = bounds.x + std::fmod(pan.x, spacing); x < bounds.x + bounds.width; x += spacing)
			rect({x,bounds.y,1,bounds.height}, grid);
		for (float y = bounds.y + std::fmod(pan.y, spacing); y < bounds.y + bounds.height; y += spacing)
			rect({bounds.x,y,bounds.width,1}, grid);

		const auto top = ToGraph({bounds.x,bounds.y});
		const Bounds visible{top.x,top.y,bounds.width/scale,bounds.height/scale};
		const auto paint_wire = [&](const std::vector<Point>& points, XMFLOAT4 color)
		{
			for (std::size_t i = 1; i < points.size(); ++i)
				line(ToView(points[i-1]), ToView(points[i]), 1.15f, color);
		};
		for (const auto& wire : wires)
		{
			const auto& from = ports.at(wire.from);
			if (drag && (from.node == drag || ports.at(wire.to).node == drag))
				paint_wire(Curve(PortPoint(wire.from), PortPoint(wire.to)), PortColor(from.kind));
			else if (Intersects(visible, wire.bounds))
				paint_wire(wire.path, PortColor(from.kind));
		}
		const auto paint_box = [&](const Box& box, Point p)
		{
			if (!Intersects(visible, {p.x,p.y,node_width,box.height}))
				return;
			const auto screen = ToView(p);
			const bool active = selected.node == box.id;
			rect({screen.x-1,screen.y-1,node_width*scale+2,box.height*scale+2},
				active ? XMFLOAT4(0.37f,0.65f,1,1) : XMFLOAT4(0.17f,0.23f,0.32f,1));
			rect({screen.x,screen.y,node_width*scale,box.height*scale}, {0.11f,0.14f,0.19f,1});
			rect({screen.x,screen.y,node_width*scale,header*scale}, {0.17f,0.25f,0.36f,1});
			if (scale >= 0.37f)
				labels.push_back({{screen.x+10*scale,screen.y+5*scale},14*scale,box.name.substr(0, 27)});
			for (const Id id : box.ports)
			{
				const auto& port = ports.at(id);
				const auto port_point = ToView(PortPoint(id));
				const float size = selected.pin == id ? 5.0f : 3.5f;
				rect({port_point.x-size,port_point.y-size,size*2,size*2}, PortColor(port.kind));
				if (scale >= 0.70f)
				{
					auto label = port.label.substr(0, 12);
					const float x = Output(port.kind) ? (node_width - 15 - 6 * label.size()) * scale : 9 * scale;
					labels.push_back({{screen.x+x,port_point.y-8*scale},11*scale,std::move(label)});
				}
			}
		};
		const auto begin = std::lower_bound(boxes.begin(), boxes.end(), visible.x - node_width,
			[](const Box& box, float x) { return box.point.x < x; });
		for (auto item = begin; item != boxes.end() && item->point.x <= visible.x + visible.width; ++item)
			if (item->id != drag)
				paint_box(*item, item->point);
		if (drag)
		{
			const auto item = std::find_if(boxes.begin(), boxes.end(), [&](const Box& box) { return box.id == drag; });
			if (item != boxes.end())
				paint_box(*item, {item->point.x + drag_delta.x,item->point.y + drag_delta.y});
		}
		if (const auto origin = ports.find(wire_start); origin != ports.end())
			paint_wire(Curve(origin->second.point, ToGraph(wire_pointer)), PortColor(origin->second.kind));
	}

	void GraphCanvas::SetExecution(std::span<const ExecutionMark> marks)
	{
		execution_marks.assign(marks.begin(), marks.end());
	}

	void GraphCanvas::SetBreakpoints(std::span<const BreakpointMark> marks)
	{
		breakpoint_marks.assign(marks.begin(), marks.end());
	}

	void GraphCanvas::SetChanges(std::span<const ChangeMark> marks)
	{
		change_marks.assign(marks.begin(), marks.end());
	}

	void GraphCanvas::PrepareExecution() const
	{
		execution_vertices.clear();
		if (execution_marks.empty() && breakpoint_marks.empty() && change_marks.empty())
			return;
		const auto top = ToGraph({bounds.x,bounds.y});
		const Bounds visible{top.x,top.y,bounds.width/scale,bounds.height/scale};
		const auto paint = [&](const Box& box, Point p)
		{
			if (!Intersects(visible,{p.x,p.y,node_width,box.height}))
				return;
			const auto screen = ToView(p);
			const auto rect = [&](Point origin, float width, float height, XMFLOAT4 color)
			{
				const Point right{origin.x+width,origin.y};
				const Point bottom{origin.x,origin.y+height};
				const Point corner{right.x,bottom.y};
				for (const auto pos : {origin,right,corner,origin,corner,bottom})
					execution_vertices.push_back({{pos.x,pos.y,0,1},color});
			};
			const auto hit = std::ranges::lower_bound(execution_marks,box.id,{},&ExecutionMark::node);
			if (hit != execution_marks.end() && hit->node == box.id)
			{
				const XMFLOAT4 color = hit->bytecode && hit->native ? XMFLOAT4(0.78f,0.53f,1,1) :
					hit->native ? XMFLOAT4(0.2f,0.94f,0.59f,1) : XMFLOAT4(1,0.73f,0.27f,1);
				const float thickness = std::clamp(4 * scale,2.0f,4.0f);
				rect(screen,node_width * scale,thickness,color);
				rect(screen,thickness,box.height * scale,color);
			}
			const auto breakpoint = std::ranges::lower_bound(breakpoint_marks,box.id,{},&BreakpointMark::node);
			if (breakpoint != breakpoint_marks.end() && breakpoint->node == box.id)
			{
				const float size = std::clamp(12 * scale,4.0f,12.0f);
				const Point corner{screen.x+(node_width-22)*scale,screen.y+8*scale};
				rect(corner,size,size,{1,0.29f,0.40f,1});
				if (breakpoint->conditional)
					rect({corner.x+size*0.22f,corner.y+size*0.22f},size*0.56f,size*0.56f,{0.11f,0.14f,0.19f,1});
			}
			const auto change = std::ranges::lower_bound(change_marks,box.id,{},&ChangeMark::node);
			if (change != change_marks.end() && change->node == box.id)
			{
				const float thickness = std::clamp(4 * scale,2.0f,4.0f);
				const XMFLOAT4 color = change->added ? XMFLOAT4(0.31f,0.88f,0.76f,1) : XMFLOAT4(0.43f,0.70f,1,1);
				rect({screen.x,screen.y+box.height*scale-thickness},node_width*scale,thickness,color);
			}
		};
		const auto start = std::lower_bound(boxes.begin(),boxes.end(),visible.x - node_width,
			[](const Box& box, float x) { return box.point.x < x; });
		for (auto item = start; item != boxes.end() && item->point.x <= visible.x + visible.width; ++item)
			if (item->id != drag)
				paint(*item,item->point);
		if (drag)
		{
			const auto item = std::find_if(boxes.begin(),boxes.end(),[&](const Box& box) { return box.id == drag; });
			if (item != boxes.end())
				paint(*item,{item->point.x+drag_delta.x,item->point.y+drag_delta.y});
		}
	}

	void GraphCanvas::Draw(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const
	{
		using namespace wi::graphics;
		using namespace wi::enums;
		if (bounds.width <= 0 || bounds.height <= 0)
			return;
		auto* device = GetDevice();
		if (!pipeline.IsValid() || pipeline_device != device->GetDeviceId())
		{
			PipelineStateDesc desc;
			desc.vs = wi::renderer::GetShader(VSTYPE_VERTEXCOLOR);
			desc.ps = wi::renderer::GetShader(PSTYPE_VERTEXCOLOR);
			desc.il = wi::renderer::GetInputLayout(ILTYPE_VERTEXCOLOR);
			desc.rs = wi::renderer::GetRasterizerState(RSTYPE_DOUBLESIDED);
			desc.dss = wi::renderer::GetDepthStencilState(DSSTYPE_DEPTHDISABLED);
			desc.bs = wi::renderer::GetBlendState(BSTYPE_TRANSPARENT);
			if (!device->CreatePipelineState(&desc, &pipeline))
				return;
			pipeline_device = device->GetDeviceId();
		}
		Prepare();
		const Rect scissor{int(canvas.LogicalToPhysical(bounds.x)),int(canvas.LogicalToPhysical(bounds.y)),
			int(canvas.LogicalToPhysical(bounds.x+bounds.width)),int(canvas.LogicalToPhysical(bounds.y+bounds.height))};
		device->BindScissorRects(1, &scissor, cmd);
		device->EventBegin("BitForge Graph Canvas", cmd);
		device->BindPipelineState(&pipeline, cmd);
		MiscCB constants{};
		XMStoreFloat4x4(&constants.g_xTransform, canvas.GetProjection());
		constants.g_xColor = XMFLOAT4(1,1,1,1);
		device->BindDynamicConstantBuffer(constants, CB_GETBINDSLOT(MiscCB), cmd);
		const auto draw = [&](const std::vector<Vertex>& batch)
		{
			if (batch.empty())
				return;
			const auto size = batch.size() * sizeof(Vertex);
			const auto gpu = device->AllocateGPU(size, cmd);
			std::memcpy(gpu.data, batch.data(), size);
			const GPUBuffer* buffers[]{&gpu.buffer};
			const uint32_t stride = sizeof(Vertex);
			device->BindVertexBuffers(buffers, 0, 1, &stride, &gpu.offset, cmd);
			device->Draw(static_cast<uint32_t>(batch.size()), 0, cmd);
		};
		draw(vertices);
		PrepareExecution();
		draw(execution_vertices);
		wi::font::SetCanvas(canvas);
		for (const auto& label : labels)
		{
			wi::font::Params params;
			params.position = {label.point.x,label.point.y,0};
			params.size = int(label.size);
			params.color = wi::Color(223,234,249,255);
			wi::font::Draw(label.text, params, cmd);
		}
		device->EventEnd(cmd);
		const Rect full{0,0,int(canvas.GetPhysicalWidth()),int(canvas.GetPhysicalHeight())};
		device->BindScissorRects(1, &full, cmd);
	}
}
