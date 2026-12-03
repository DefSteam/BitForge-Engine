#include "ScriptObjectStorage.h"

#include <atomic>
#include <utility>

namespace bitforge::scripting
{
	namespace
	{
		std::atomic<std::uint64_t> next_domain{1};
		constexpr unsigned slot_bits = 32;
		constexpr std::uint64_t max_values = std::uint64_t{1} << slot_bits;
	}

	StrongObjectAccess StrongObjectStorage::Access() noexcept
	{
		return {this,
			[](void* self, Scalar object, Scalar& strong) noexcept {
				return static_cast<StrongObjectStorage*>(self)->Retain(object, strong);
			},
			[](void* self, Scalar strong, Scalar& object) noexcept {
				return static_cast<StrongObjectStorage*>(self)->ToObject(strong, object);
			},
			[](void* self, Scalar strong) noexcept {
				return static_cast<StrongObjectStorage*>(self)->Valid(strong);
			}};
	}

	std::shared_ptr<const StrongObjectTaskRoots> StrongObjectStorage::CreateTaskRoots() const
	{
		if (!runtime.IsOwnerThread())
			return {};
		return std::shared_ptr<const StrongObjectTaskRoots>(
			new StrongObjectTaskRoots(values, domain));
	}

	StrongObjectAccess StrongObjectTaskRoots::Access() const noexcept
	{
		return {const_cast<StrongObjectTaskRoots*>(this), nullptr,
			[](void*, Scalar, Scalar&) noexcept { return false; },
			[](void* self, Scalar strong) noexcept {
				return static_cast<const StrongObjectTaskRoots*>(self)->Valid(strong);
			}};
	}

	bool StrongObjectTaskRoots::Valid(Scalar strong) const noexcept
	{
		const auto bits = DecodeU64(strong);
		const auto index = bits & (max_values - 1);
		return domain != 0 && bits >> slot_bits == domain && index < values.size() && values[index].IsValid();
	}

	bool StrongObjectTaskRoots::ToObject(wi::gameplay::ObjectRuntime& runtime, Scalar strong, Scalar& object) const noexcept
	{
		const auto bits = DecodeU64(strong);
		const auto index = bits & (max_values - 1);
		if (!Valid(strong) || !runtime.IsOwnerThread())
			return false;
		const auto token = runtime.ObjectValue(values[index].Handle());
		if (token == 0)
			return false;
		object = EncodeU64(token);
		return true;
	}

	void StrongObjectStorage::Reset() noexcept
	{
		values.clear();
		domain = 0;
	}

	bool StrongObjectStorage::Retain(Scalar object, Scalar& strong) noexcept
	{
		if (!runtime.IsOwnerThread())
			return false;
		const auto handle = runtime.ResolveObjectValue(DecodeU64(object));
		if (!handle)
			return false;
		auto reference = runtime.Retain(handle);
		if (!reference.IsValid())
			return false;
		for (std::size_t index = 0; index < values.size(); ++index)
			if (values[index].IsValid() && values[index].Handle() == handle)
			{
				strong = EncodeU64((domain << slot_bits) | index);
				return true;
			}
		if (values.size() >= max_values)
			return false;
		if (domain == 0)
		{
			const auto identity = next_domain.fetch_add(1, std::memory_order_relaxed);
			if (identity == 0 || identity > UINT32_MAX)
				return false;
			domain = identity;
		}
		const auto index = static_cast<std::uint64_t>(values.size());
		try
		{
			values.push_back(std::move(reference));
		}
		catch (...)
		{
			return false;
		}
		strong = EncodeU64((domain << slot_bits) | index);
		return true;
	}

	bool StrongObjectStorage::ToObject(Scalar strong, Scalar& object) const noexcept
	{
		const auto bits = DecodeU64(strong);
		const auto index = bits & (max_values - 1);
		if (domain == 0 || bits >> slot_bits != domain || index >= values.size() ||
			!runtime.IsOwnerThread() || !values[index].IsValid())
			return false;
		const auto token = runtime.ObjectValue(values[index].Handle());
		if (token == 0)
			return false;
		object = EncodeU64(token);
		return true;
	}

	bool StrongObjectStorage::Valid(Scalar strong) const noexcept
	{
		const auto bits = DecodeU64(strong);
		const auto index = bits & (max_values - 1);
		return domain != 0 && bits >> slot_bits == domain && index < values.size() &&
			runtime.IsOwnerThread() && values[index].IsValid() &&
			runtime.Resolve(values[index].Handle()) != wi::ecs::INVALID_ENTITY;
	}
}
