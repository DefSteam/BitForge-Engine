#include "StructStorage.h"

#include <atomic>

namespace bitforge::scripting
{
	namespace
	{
		constexpr unsigned SlotBits = 12;
		constexpr std::size_t MaxRecords = 1u << SlotBits;
		constexpr std::size_t MaxFields = 65536;
		std::atomic<std::uint64_t> next_domain{1};
	}

	StructAccess StructStorage::Access(StrongObjectAccess strong_objects) noexcept
	{
		this->strong_objects = strong_objects;
		return {this,
			[](void* self, ValueType type, const StructField* data, std::size_t count, Scalar& value) noexcept {
				return static_cast<StructStorage*>(self)->Create(type, {data, count}, value);
			},
			[](void* self, ValueType type, Scalar value, const StructField*& data, std::size_t& count) noexcept {
				return static_cast<StructStorage*>(self)->Read(type, value, data, count);
			}};
	}

	void StructStorage::Reset() noexcept
	{
		records.clear();
		field_count = 0;
		domain = 0;
	}

	bool StructStorage::Create(ValueType type, std::span<const StructField> fields, Scalar& value) noexcept
	{
		if (!IsStructType(type) || StructTypeId(type) == 0 || fields.empty() || fields.size() > MaxStructFields ||
			records.size() == MaxRecords || fields.size() > MaxFields - field_count)
			return false;
		Id previous = 0;
		for (const auto& field : fields)
		{
			const StructField* child = nullptr;
			std::size_t child_count = 0;
			const bool valid = IsStructType(field.type) ? Read(field.type, field.value, child, child_count) :
				field.type == ValueType::String || field.type == ValueType::Object || IsEnumType(field.type) ||
				(field.type == ValueType::StrongObject && strong_objects.Valid(field.value)) ||
				ValidScalar(field.type, field.value);
			if (field.id <= previous || !valid)
				return false;
			previous = field.id;
		}
		if (domain == 0)
		{
			const auto identity = next_domain.fetch_add(1, std::memory_order_relaxed);
			if (identity > (UINT64_MAX >> SlotBits))
				return false;
			domain = identity;
		}
		const auto index = records.size();
		try
		{
			records.push_back({type, {fields.begin(), fields.end()}});
		}
		catch (...)
		{
			return false;
		}
		field_count += fields.size();
		value = EncodeU64((domain << SlotBits) | index);
		return true;
	}

	bool StructStorage::Read(ValueType type, Scalar value, const StructField*& fields, std::size_t& count) const noexcept
	{
		const auto bits = DecodeU64(value);
		const auto index = bits & (MaxRecords - 1);
		if (domain == 0 || bits >> SlotBits != domain || index >= records.size() || records[index].type != type)
			return false;
		fields = records[index].fields.data();
		count = records[index].fields.size();
		return true;
	}
}
