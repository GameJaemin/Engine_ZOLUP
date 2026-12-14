#include "StaticMesh.h"

#include "Core/Math/AABB.h"

#include <algorithm>
#include <utility>

StaticMesh::StaticMesh(std::string newName, std::string newPath)
	: Asset(std::move(newName), std::move(newPath))
{
}

std::size_t StaticMesh::GetSectionCount() const
{
	return sections.empty() ? 1 : sections.size();
}

StaticMeshSection StaticMesh::GetSection(std::size_t sectionIndex) const
{
	if (!sections.empty()) { return sections[sectionIndex]; }

	StaticMeshSection whole;
	whole.indexCount = static_cast<std::uint32_t>(indices.size());
	return whole;
}

std::size_t StaticMesh::GetMaterialSlotCount() const
{
	return std::max<std::size_t>(materials.size(), 1);
}

AABB StaticMesh::CalculateLocalBounds() const
{
	if (vertices.empty()) { return AABB{}; }

	AABB bounds{ vertices.front().position, vertices.front().position };
	for (const MeshVertex& vertex : vertices)
	{
		const Vector3& position = vertex.position;
		bounds.minimum.x = (std::min)(bounds.minimum.x, position.x);
		bounds.minimum.y = (std::min)(bounds.minimum.y, position.y);
		bounds.minimum.z = (std::min)(bounds.minimum.z, position.z);
		bounds.maximum.x = (std::max)(bounds.maximum.x, position.x);
		bounds.maximum.y = (std::max)(bounds.maximum.y, position.y);
		bounds.maximum.z = (std::max)(bounds.maximum.z, position.z);
	}
	return bounds;
}
