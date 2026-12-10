#include "StaticMesh.h"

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
