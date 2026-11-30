#include "DemoGraphs.h"
#include "EngineBinding.h"
#include "wiScene.h"

#include <iostream>

int main()
{
	using namespace bitforge::scripting;
	using namespace wi::gameplay;
	TypeRegistry registry;
	if (!RegisterExampleActorType(registry) || !registry.Freeze())
		return 1;
	wi::scene::Scene scene;
	ObjectRuntime runtime(scene, registry);
	const auto actor = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Native sample actor");
	if (!actor)
		return 1;
	ActorBinding binding{runtime, actor};
	const auto answer = generated::graph_100_101({});
	const auto sum = generated::graph_200_201({}, 10);
	const auto factorial = generated::graph_200_240({}, 10);
	const auto boost = generated::graph_300_301(binding.Host());
	float speed = 0;
	if (answer.fault != Fault::None || answer.value != 42 ||
		sum.fault != Fault::None || sum.value != 45 ||
		factorial.fault != Fault::None || factorial.value != 3628800 ||
		boost.fault != Fault::None ||
		!runtime.ReadFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, speed) || speed != 2.0f)
		return 1;
	std::cout << "Answer " << answer.value << ", sum " << sum.value <<
		", factorial " << factorial.value << ", actor speed " << speed << '\n';
}
