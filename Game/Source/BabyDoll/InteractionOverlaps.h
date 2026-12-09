#pragma once
#include "ContentScene.h"
#include "ObjectID.h"
#include <memory>
#include <unordered_map>

class World;
// Owns only sensor components attached to authored objects, never runtime objects.
// Callbacks record membership; gameplay consumes it on the main tick.
class InteractionOverlaps
{
public:
	explicit InteractionOverlaps(World& world);
	~InteractionOverlaps();
	bool Initialize(const ContentDocument& document, const std::unordered_map<std::string, ObjectID>& placed, ObjectID probe);
	void Synchronize(const Vector3& player);
	bool Contains(const std::string& itemID) const;
private:
	struct Impl;
	std::unique_ptr<Impl> impl;
};

