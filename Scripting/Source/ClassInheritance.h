#pragma once

#include "GraphSource.h"

#include <charconv>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bitforge::scripting
{
	struct ClassVariableMember
	{
		Id declaring_asset = 0;
		Id id = 0;
		const Member* member = nullptr;
	};

	struct ClassInheritanceError
	{
		Id asset = 0;
		std::string message;
	};
	using ClassBaseAssets = std::map<Id, std::vector<Id>>;
	using ClassNativeTypes = std::map<Id, Id>;
	inline constexpr char NativeBaseClassMetadataKey[] = "native_base";

	// Returns class variables in base-to-derived order. Classes may not shadow
	// inherited variable names or stable IDs. When requested, returns each class's
	// base assets in nearest-base-first order for checked inherited function access.
	inline bool ResolveClassInheritance(std::span<const Source* const> assets,
		std::map<Id, std::vector<ClassVariableMember>>& output, ClassInheritanceError& error,
		ClassBaseAssets* base_assets = nullptr, ClassNativeTypes* native_types = nullptr)
	{
		output.clear();
		error = {};
		if (base_assets != nullptr)
			base_assets->clear();
		if (native_types != nullptr)
			native_types->clear();
		std::map<Id, const Source*> sources;
		for (const Source* asset : assets)
		{
			if (asset == nullptr || asset->id == 0 || !sources.emplace(asset->id, asset).second)
			{
				error = {asset ? asset->id : 0, "invalid or duplicate source asset"};
				return false;
			}
		}

		const auto base_id = [&](const Source& source, Id& base, bool& declared) {
			const auto entry = source.metadata.find(BaseClassMetadataKey);
			declared = entry != source.metadata.end();
			base = 0;
			if (!declared)
				return true;
			const std::string& text = entry->second;
			const auto parsed = std::from_chars(text.data(), text.data() + text.size(), base);
			return !text.empty() && parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() &&
				base != 0 && std::to_string(base) == text;
		};

		std::map<Id, uint8_t> state;
		ClassNativeTypes resolved_native_types;
		const auto visit = [&](auto&& self, Id id) -> bool {
			if (state[id] == 2)
				return true;
			if (state[id] == 1)
			{
				error = {id, "class inheritance cycle"};
				return false;
			}
			const auto found = sources.find(id);
			if (found == sources.end() || found->second->kind != AssetKind::Class)
			{
				error = {id, "base class must resolve to a class asset"};
				return false;
			}

			const Source& source = *found->second;
			state[id] = 1;
			std::vector<ClassVariableMember> members;
			std::vector<Id> ancestors;
			Id base = 0;
			bool declares_base = false;
			Id native_base = 0;
			bool declares_native_base = false;
			if (!base_id(source, base, declares_base))
			{
				error = {id, "invalid base_class metadata; expected a canonical nonzero asset ID"};
				return false;
			}
			const auto native_entry = source.metadata.find(NativeBaseClassMetadataKey);
			declares_native_base = native_entry != source.metadata.end();
			if (declares_native_base)
			{
				const std::string& text = native_entry->second;
				const auto parsed = std::from_chars(text.data(), text.data() + text.size(), native_base);
				if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
					native_base == 0 || std::to_string(native_base) != text)
				{
					error = {id, "invalid native_base metadata; expected a canonical nonzero type ID"};
					return false;
				}
			}
			if (declares_base)
			{
				if (base == id)
				{
					error = {id, "a class cannot inherit from itself"};
					return false;
				}
				const auto parent = sources.find(base);
				if (parent == sources.end() || parent->second->kind != AssetKind::Class)
				{
					error = {id, "base_class must reference a class asset in this project"};
					return false;
				}
				if (!self(self, base))
					return false;
				members = output.at(base);
				if (!declares_native_base)
					native_base = resolved_native_types.at(base);
				if (base_assets != nullptr)
				{
					ancestors.push_back(base);
					const auto& parent_ancestors = base_assets->at(base);
					ancestors.insert(ancestors.end(), parent_ancestors.begin(), parent_ancestors.end());
				}
			}

			std::set<Id> ids;
			std::set<std::string_view> names;
			for (const auto& member : members)
			{
				ids.insert(member.id);
				names.insert(member.member->name);
			}
			for (const auto& [member_id, member] : source.members)
			{
				if (member.kind != MemberKind::Variable)
					continue;
				if (member_id == 0 || member.name.empty())
				{
					error = {id, "class variables require nonzero IDs and names"};
					return false;
				}
				if (!ids.insert(member_id).second || !names.insert(member.name).second)
				{
					error = {id, "a class cannot shadow an inherited variable ID or name"};
					return false;
				}
				members.push_back({id, member_id, &member});
			}
			output.emplace(id, std::move(members));
			resolved_native_types.emplace(id, native_base);
			if (native_types != nullptr)
				native_types->emplace(id, native_base);
			if (base_assets != nullptr)
				base_assets->emplace(id, std::move(ancestors));
			state[id] = 2;
			return true;
		};

		for (const Source* asset : assets)
		{
			if (asset->kind != AssetKind::Class && (asset->metadata.contains(BaseClassMetadataKey) ||
				asset->metadata.contains(NativeBaseClassMetadataKey)))
			{
				error = {asset->id, "only class assets can declare a native or visual base"};
				return false;
			}
			if (asset->kind == AssetKind::Class && !visit(visit, asset->id))
				return false;
		}
		return true;
	}
}
