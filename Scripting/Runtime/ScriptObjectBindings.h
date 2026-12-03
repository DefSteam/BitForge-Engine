#pragma once

#include "wiGameplay.h"

namespace bitforge::scripting
{
	inline constexpr wi::gameplay::TypeId SCRIPT_OBJECT_REFERENCE_BINDING_TYPE =
		wi::gameplay::StableId("bitforge.scripting.ObjectReference");
	inline constexpr wi::gameplay::MemberId RETAIN_MANAGED_OBJECT_BINDING =
		wi::gameplay::StableId("bitforge.scripting.ObjectReference.retain");
	inline constexpr wi::gameplay::MemberId WEAKEN_MANAGED_OBJECT_BINDING =
		wi::gameplay::StableId("bitforge.scripting.ObjectReference.weaken");
}
