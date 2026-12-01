#include "StringStorage.h"

#include <atomic>
#include <utility>

namespace bitforge::scripting
{
	namespace
	{
		std::atomic<std::uint64_t> next_domain{1};
		constexpr unsigned slot_bits = 12;
		constexpr std::size_t max_strings = 1u << slot_bits;
	}

	StringAccess StringStorage::Access() noexcept
	{
		return {this,
			[](void* self, const char* text, std::size_t size, Scalar& value) noexcept {
				return static_cast<StringStorage*>(self)->Intern({text, size}, value);
			},
			[](void* self, Scalar value, const char*& text, std::size_t& size) noexcept {
				return static_cast<StringStorage*>(self)->Read(value, text, size);
			},
			[](void* self, Scalar left, Scalar right, Scalar& value) noexcept {
				return static_cast<StringStorage*>(self)->Join(left, right, value);
			}};
	}

	void StringStorage::Reset() noexcept
	{
		slots.clear();
		values.clear();
		bytes = 0;
		domain = 0;
	}

	bool StringStorage::Intern(std::string_view text, Scalar& value) noexcept
	{
		const auto found = values.find(text);
		if (found != values.end())
		{
			value = found->second;
			return true;
		}
		if (slots.size() == max_strings || text.size() > MaxScriptStringBytes - bytes)
			return false;
		try
		{
			return Insert(std::string(text), value);
		}
		catch (...)
		{
			return false;
		}
	}

	bool StringStorage::Join(Scalar left, Scalar right, Scalar& value) noexcept
	{
		const char* first;
		const char* second;
		std::size_t first_size;
		std::size_t second_size;
		if (!Read(left, first, first_size) || !Read(right, second, second_size) ||
			second_size > MaxScriptStringBytes - first_size)
			return false;
		try
		{
			std::string text;
			text.reserve(first_size + second_size);
			text.append(first, first_size);
			text.append(second, second_size);
			const auto found = values.find(text);
			if (found != values.end())
			{
				value = found->second;
				return true;
			}
			if (slots.size() == max_strings || text.size() > MaxScriptStringBytes - bytes)
				return false;
			return Insert(std::move(text), value);
		}
		catch (...)
		{
			return false;
		}
	}

	bool StringStorage::Insert(std::string text, Scalar& value)
	{
		if (domain == 0)
		{
			const auto identity = next_domain.fetch_add(1, std::memory_order_relaxed);
			if (identity > (UINT64_MAX >> slot_bits))
				return false;
			domain = identity;
		}
		const Scalar handle = EncodeU64((domain << slot_bits) | slots.size());
		const auto stored = values.emplace(std::move(text), handle).first;
		try
		{
			slots.push_back(&stored->first);
		}
		catch (...)
		{
			values.erase(stored);
			throw;
		}
		bytes += stored->first.size();
		value = handle;
		return true;
	}

	bool StringStorage::Read(Scalar value, const char*& text, std::size_t& length) const noexcept
	{
		const auto bits = DecodeU64(value);
		const auto index = bits & (max_strings - 1);
		if (domain == 0 || bits >> slot_bits != domain || index >= slots.size())
			return false;
		const auto& stored = *slots[index];
		text = stored.data();
		length = stored.size();
		return true;
	}
}
