#pragma once

#include "Core/Math/Vector3.h"

#include <memory>
#include <vector>

class GameObject;
class Material;
class Model;
class StaticMesh;
class World;

/**
 * Green, translucent, softly blinking arrow on the floor along the path a
 * held wind-up lure will walk once it is put down. Play-only objects in the
 * Play World; the quad is the sound ring surface with path shaders.
 */
class LurePathPreview
{
public:
	/** False if the quad or materials are missing (the game runs without the preview). */
	bool Initialize(World& world, const std::shared_ptr<const Model>& quad);
	/** path: floor points from the drop spot (first) to where the lure stops. facing: the walk direction. time: seconds for blinking. */
	void Show(const std::vector<Vector3>& path, const Vector3& facing, float time);
	void Hide();

	// Last prediction, so the path is only recomputed when the drop changes.
	struct Prediction
	{
		Vector3 start, direction;
		float distance = -1.0f, stopAngle = -1.0f;
		std::vector<Vector3> path;
	} prediction;

private:
	GameObject* Part(std::size_t index);
	void Place(GameObject& part, const Vector3& from, const Vector3& to, float halfWidth, float lift) const;
	World* world = nullptr;
	std::shared_ptr<const StaticMesh> mesh;
	std::vector<std::shared_ptr<const Material>> bodyLevels, headLevels;
	std::vector<GameObject*> segments;
	GameObject* head = nullptr;
	int shownLevel = -1;
	std::size_t shownCount = 0;
	bool visible = false;
};
