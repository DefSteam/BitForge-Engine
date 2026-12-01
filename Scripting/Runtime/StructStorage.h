#pragma once

#include "ScriptStructs.h"

#include <vector>

namespace bitforge::scripting
{
	class StructStorage
	{
	public:
		StructStorage() = default;
		StructStorage(const StructStorage&) = delete;
		StructStorage& operator=(const StructStorage&) = delete;

		StructAccess Access() noexcept;
		void Reset() noexcept;

	private:
		bool Create(ValueType type, std::span<const StructField> fields, Scalar& value) noexcept;
		bool Read(ValueType type, Scalar value, const StructField*& fields, std::size_t& count) const noexcept;

		struct Record
		{
			ValueType type;
			std::vector<StructField> fields;
		};
		std::vector<Record> records;
		std::size_t field_count = 0;
		std::uint64_t domain = 0;
	};
}
