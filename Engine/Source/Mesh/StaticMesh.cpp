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

std::vector<StaticMeshJointBounds> StaticMesh::CalculateJointBounds() const
{
	// 뼈 번호로 바로 찾도록 번호 칸마다 상자를 두고, 정점이 하나라도 들어간 칸만 결과에 담는다.
	std::vector<AABB> boundsByJoint;
	std::vector<bool> isUsed;
	const std::size_t count = (std::min)(vertices.size(), skinWeights.size());
	for (std::size_t i = 0; i < count; ++i)
	{
		const Vector3& position = vertices[i].position;
		const SkinWeights& weights = skinWeights[i];
		for (std::size_t c = 0; c < weights.joints.size(); ++c)
		{
			if (weights.weights[c] <= 0.0f) { continue; }

			const std::size_t joint = weights.joints[c];
			if (joint >= boundsByJoint.size())
			{
				boundsByJoint.resize(joint + 1);
				isUsed.resize(joint + 1, false);
			}

			AABB& bounds = boundsByJoint[joint];
			if (!isUsed[joint])
			{
				bounds = AABB{ position, position };
				isUsed[joint] = true;
				continue;
			}
			bounds.minimum.x = (std::min)(bounds.minimum.x, position.x);
			bounds.minimum.y = (std::min)(bounds.minimum.y, position.y);
			bounds.minimum.z = (std::min)(bounds.minimum.z, position.z);
			bounds.maximum.x = (std::max)(bounds.maximum.x, position.x);
			bounds.maximum.y = (std::max)(bounds.maximum.y, position.y);
			bounds.maximum.z = (std::max)(bounds.maximum.z, position.z);
		}
	}

	std::vector<StaticMeshJointBounds> result;
	for (std::size_t joint = 0; joint < boundsByJoint.size(); ++joint)
	{
		if (isUsed[joint]) { result.push_back({ static_cast<std::uint16_t>(joint), boundsByJoint[joint] }); }
	}
	return result;
}
