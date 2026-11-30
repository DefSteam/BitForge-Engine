#include "BitForgeGraphs.h"
#include "ScriptWorld.h"
#include "wiScene.h"

#include <iostream>

int main()
{
	using namespace bitforge::scripting;
	using namespace wi::gameplay;
	TypeRegistry registry;
	if (!RegisterExampleActorType(registry) || !registry.Freeze())
		return 1;

	// The authored scene owns the attachment. Its archive contains stable
	// asset/graph IDs and the engine remaps its entity into a play scene.
	wi::scene::Scene source;
	ObjectRuntime setup(source, registry);
	const auto actor = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Native sample actor");
	if (!actor)
		return 1;
	constexpr FunctionId boost{300, 301};
	source.actor_scripts.Create(setup.Resolve(actor)) = {boost.asset, boost.graph, boost.graph, boost.graph};
	wi::Archive archive;
	archive.SetReadModeAndResetPos(false);
	source.Serialize(archive);
	archive.SetReadModeAndResetPos(true);

	wi::scene::Scene play;
	play.Serialize(archive);
	ScriptWorld world(play, registry);
	if (!world.Start(generated::ActorLifecycle()) || !world.Update(1.0f / 60.0f))
		return 1;
	world.Stop();

	const auto answer = generated::graph_100_101({});
	const auto sum = generated::graph_200_201({}, 10);
	const auto factorial = generated::graph_200_240({}, 10);
	if (answer.fault != Fault::None || answer.value != 42 ||
		sum.fault != Fault::None || sum.value != 45 ||
		factorial.fault != Fault::None || factorial.value != 3628800 ||
		world.FaultResult().fault != Fault::None || play.gameplay_actors.GetCount() != 1 ||
		play.gameplay_actors[0].move_speed != 4.0f || source.gameplay_actors[0].move_speed != 1.0f)
		return 1;
	std::cout << "Answer " << answer.value << ", sum " << sum.value <<
		", factorial " << factorial.value << ", actor speed " << play.gameplay_actors[0].move_speed << '\n';
}
