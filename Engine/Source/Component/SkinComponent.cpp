#include "SkinComponent.h"

#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Core/Math/Transform.h"
#include "Mesh/Skin.h"

#include <optional>
#include <utility>

void SkinComponent::SetSkin(std::shared_ptr<const Model> newModel, std::size_t newNodeIndex, const AnimationComponent* newAnimation)
{
	model = std::move(newModel);
	nodeIndex = newNodeIndex;
	animation = newAnimation;
}

void SkinComponent::SetModel(std::shared_ptr<const Model> newModel)
{
	model = std::move(newModel);
}

void SkinComponent::SetNodeIndex(std::size_t newNodeIndex)
{
	nodeIndex = newNodeIndex;
}

void SkinComponent::SetAnimation(const AnimationComponent* newAnimation)
{
	animation = newAnimation;
}

bool SkinComponent::CalculateMeshModelInverse(Matrix4x4& outInverse) const
{
	if (FindUsableSkin() == nullptr) { return false; }

	Matrix4x4 inverse;
	if (!CalculateModelMatrix(nodeIndex).GetAffineInverse(inverse)) { return false; }

	outInverse = inverse;
	return true;
}

bool SkinComponent::CalculateBoneMatrices(const Matrix4x4& meshModelInverse, std::vector<Matrix4x4>& outBoneMatrices) const
{
	const Skin* skin = FindUsableSkin();
	if (skin == nullptr) { return false; }

	std::vector<Matrix4x4> boneMatrices;
	boneMatrices.reserve(skin->joints.size());
	for (std::size_t i = 0; i < skin->joints.size(); ++i)
	{
		// 행 벡터 규칙이라 먼저 적용하는 것이 왼쪽이다. 역바인드, 뼈의 모델 기준 행렬, 메시 모델 기준 행렬의 역 순이다.
		boneMatrices.push_back(skin->inverseBindMatrices[i] * CalculateModelMatrix(skin->joints[i]) * meshModelInverse);
	}

	outBoneMatrices = std::move(boneMatrices);
	return true;
}

const Skin* SkinComponent::FindUsableSkin() const
{
	if (!IsAssetUsable(model) || nodeIndex >= model->sceneNodes.size()) { return nullptr; }

	const std::optional<std::size_t>& skinIndex = model->sceneNodes[nodeIndex].skin;
	if (!skinIndex.has_value()) { return nullptr; }

	// 포즈는 재생 컴포넌트 모델의 노드 번호 순서라, 같은 모델이어야 이 스킨의 노드 번호와 맞는다.
	const AnimationComponent* poseSource = animation.Get();
	if (poseSource != nullptr && poseSource->GetModel() != model) { return nullptr; }

	// 스킨 번호와 joints 번호의 범위는 로더가 확인했다.
	return model->skins[*skinIndex].get();
}

const Transform& SkinComponent::GetNodeTransform(std::size_t node) const
{
	if (const AnimationComponent* poseSource = animation.Get()) { return poseSource->GetPose()[node]; }
	return model->sceneNodes[node].localTransform;
}

Matrix4x4 SkinComponent::CalculateModelMatrix(std::size_t node) const
{
	// 자기 행렬에 부모, 조부모의 행렬을 차례로 오른쪽에 곱한다. 로더가 부모 사슬에 순환이 없음을 확인했다.
	Matrix4x4 matrix = GetNodeTransform(node).ToMatrix();
	std::optional<std::size_t> parent = model->sceneNodes[node].parent;
	while (parent.has_value())
	{
		matrix = matrix * GetNodeTransform(*parent).ToMatrix();
		parent = model->sceneNodes[*parent].parent;
	}
	return matrix;
}
