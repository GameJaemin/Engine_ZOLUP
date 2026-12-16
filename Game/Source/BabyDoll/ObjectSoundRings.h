#pragma once

#include "Core/Math/Vector3.h"

#include <memory>
#include <string>
#include <vector>

class GameObject;
class Material;
class Model;
class StaticMesh;
class World;

/**
 * Yellow floor rings that show how far an object's sound reaches (the
 * radius Stitch hears it from): glass stepped on, a duck or radio lure
 * playing. Same band shader as the player's footstep ring, drawn at the
 * real hearing radius. Three staggered ripple rings also spread from the source out to
 * that radius again and again, so a large range (a lure's 45 m) still shows
 * near the source. Play-only objects; a ring stays up while its source keeps
 * calling Show and disappears holdSeconds after the last call.
 */
class ObjectSoundRings
{
public:
	/** False if the ring quad is missing (the game runs without the rings). */
	bool Initialize(World& world, const std::shared_ptr<const Model>& quad, const std::shared_ptr<const Material>& material);
	/** key: one ring per source (a second call moves it). floor: ground point under the source.
	 *  repeating: three ripples keep spreading (a lure that keeps playing). Otherwise one ripple
	 *  spreads once per sound (glass step): pass newSound on the call that made the sound. */
	void Show(const std::string& key, const Vector3& floor, float radiusCm, float holdSeconds, bool repeating = true, bool newSound = false);
	/** Places the live rings and hides the expired ones. */
	void Present(float deltaTime);
	void Clear();

private:
	struct Ring
	{
		std::string key;
		Vector3 floor;
		float radius = 0.0f;
		float hold = 0.0f;
		float age = 0.0f;
		bool repeating = true;
		GameObject* object = nullptr;
		GameObject* ripples[3] = {};
	};
	GameObject* MakePart();
	World* world = nullptr;
	std::shared_ptr<const StaticMesh> mesh;
	std::shared_ptr<const Material> material;
	std::vector<Ring> rings;
};
