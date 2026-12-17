#include "TransformComponent.h"

#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Quaternion.h"
#include "GameObject.h"

#include <cmath>

Transform TransformComponent::GetTransform() const
{
	return transform;
}

void TransformComponent::SetTransform(const Transform& newTransform)
{
	// 값이 그대로면 월드 행렬도 이미 최신이라 자손까지 다시 계산하지 않는다.
	if (transform.position == newTransform.position && transform.rotation == newTransform.rotation && transform.scale == newTransform.scale) { return; }
	transform = newTransform;
	UpdateWorldMatrix();
}

void TransformComponent::OnRegister()
{
	UpdateWorldMatrix();
}

void TransformComponent::UpdateWorldMatrix()
{
	// 자기 행렬에 부모의 월드 행렬을 오른쪽에 곱한다. 부모의 값은 이미 최신이다.
	worldMatrix = transform.ToMatrix();

	// 부착 전이라 소속 객체가 없으면 부모와 자식도 없다.
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	if (const GameObject* parent = owner->GetParent())
	{
		// 모든 GameObject는 생성자에서 TransformComponent를 붙인다.
		worldMatrix = worldMatrix * parent->GetComponent<TransformComponent>()->worldMatrix;
	}

	// 자식의 월드 행렬은 이 값에 기대므로 이어서 다시 계산한다.
	for (GameObject* child : owner->GetChildren())
	{
		child->GetComponent<TransformComponent>()->UpdateWorldMatrix();
	}
}

Matrix4x4 TransformComponent::GetWorldMatrix() const
{
	return worldMatrix;
}

Transform TransformComponent::GetWorldTransform() const
{
	return Transform::CreateFromMatrix(GetWorldMatrix());
}

Vector3 TransformComponent::GetWorldPosition() const
{
	const Matrix4x4 worldMatrix = GetWorldMatrix();
	return Vector3{ worldMatrix.m[3][0], worldMatrix.m[3][1], worldMatrix.m[3][2] };
}

Vector3 TransformComponent::GetPosition() const
{
	return transform.position;
}

void TransformComponent::SetPosition(const Vector3& newPosition)
{
	// 값이 그대로면 월드 행렬도 이미 최신이라 자손까지 다시 계산하지 않는다.
	if (transform.position == newPosition) { return; }
	transform.position = newPosition;
	UpdateWorldMatrix();
}

bool TransformComponent::SetWorldPosition(const Vector3& newWorldPosition)
{
	const GameObject* owner = GetGameObject();
	const GameObject* parent = owner != nullptr ? owner->GetParent() : nullptr;
	if (parent == nullptr)
	{
		if (transform.position == newWorldPosition) { return true; }
		transform.position = newWorldPosition;
		UpdateWorldMatrix();
		return true;
	}

	// 월드 위치 = 로컬 위치 * 부모 월드 행렬이므로, 부모 월드 행렬의 역을 곱하면 로컬 위치가 된다.
	Matrix4x4 parentInverse;
	if (!parent->GetComponent<TransformComponent>()->GetWorldMatrix().GetAffineInverse(parentInverse)) { return false; }
	const Vector3 newPosition = parentInverse.TransformPoint(newWorldPosition);
	// 값이 그대로면 월드 행렬도 이미 최신이라 자손까지 다시 계산하지 않는다.
	if (transform.position == newPosition) { return true; }
	transform.position = newPosition;
	UpdateWorldMatrix();
	return true;
}

EulerAngles TransformComponent::GetRotation() const
{
	return transform.rotation.ToEulerAngles();
}

void TransformComponent::SetRotation(const EulerAngles& newRotation)
{
	const Quaternion rotation = Quaternion::CreateFromEulerAngles(newRotation);
	// 값이 그대로면 월드 행렬도 이미 최신이라 자손까지 다시 계산하지 않는다.
	if (transform.rotation == rotation) { return; }
	transform.rotation = rotation;
	UpdateWorldMatrix();
}

Quaternion TransformComponent::GetRotationQuaternion() const
{
	return transform.rotation;
}

bool TransformComponent::SetRotationQuaternion(const Quaternion& newRotation)
{
	if (!std::isfinite(newRotation.x) || !std::isfinite(newRotation.y) || !std::isfinite(newRotation.z) || !std::isfinite(newRotation.w)) { return false; }

	// 길이가 1에서 이보다 더 벗어나면 단위 쿼터니언이 아니라고 보고 거부한다. glTF 로더가 받는 허용치(0.001)와 같게 해 불러온 회전을 거부하지 않는다.
	// 정규화하면 값이 바뀌어 저장한 회전을 그대로 되돌릴 수 없으므로 하지 않는다.
	constexpr float UnitLengthTolerance = 0.001f;
	const float lengthSquared = newRotation.x * newRotation.x + newRotation.y * newRotation.y + newRotation.z * newRotation.z + newRotation.w * newRotation.w;
	const float unitLengthError = std::fabs(std::sqrt(lengthSquared) - 1.0f);
	if (unitLengthError > UnitLengthTolerance) { return false; }

	// 값이 그대로면 월드 행렬도 이미 최신이라 자손까지 다시 계산하지 않는다.
	if (transform.rotation == newRotation) { return true; }
	transform.rotation = newRotation;
	UpdateWorldMatrix();
	return true;
}

void TransformComponent::SetWorldRotation(const Quaternion& newWorldRotation)
{
	const GameObject* owner = GetGameObject();
	const GameObject* parent = owner != nullptr ? owner->GetParent() : nullptr;
	if (parent == nullptr)
	{
		if (transform.rotation == newWorldRotation) { return; }
		transform.rotation = newWorldRotation;
		UpdateWorldMatrix();
		return;
	}

	// 월드 회전 = 로컬 회전 * 부모 월드 회전(행 벡터 규칙)이므로, 부모 월드 회전의 역을 오른쪽에 곱하면 로컬 회전이 된다.
	const Quaternion parentRotation = parent->GetComponent<TransformComponent>()->GetWorldTransform().rotation;
	const Matrix4x4 localRotation = Matrix4x4::CreateFromQuaternion(newWorldRotation) * Matrix4x4::CreateFromQuaternion(parentRotation.GetInverse());
	const Quaternion rotation = Quaternion::CreateFromRotationMatrix(localRotation);
	// 값이 그대로면 월드 행렬도 이미 최신이라 자손까지 다시 계산하지 않는다.
	if (transform.rotation == rotation) { return; }
	transform.rotation = rotation;
	UpdateWorldMatrix();
}

Vector3 TransformComponent::GetForwardVector() const
{
	const Matrix4x4 rotationMatrix = Matrix4x4::CreateFromQuaternion(GetWorldTransform().rotation);

	// 행 벡터 (0, 0, 1)과 회전 행렬을 곱한 결과는 세 번째 행이다.
	return { rotationMatrix.m[2][0], rotationMatrix.m[2][1], rotationMatrix.m[2][2] };
}

Vector3 TransformComponent::GetUpVector() const
{
	const Matrix4x4 rotationMatrix = Matrix4x4::CreateFromQuaternion(GetWorldTransform().rotation);

	// 행 벡터 (0, 1, 0)과 회전 행렬을 곱한 결과는 두 번째 행이다.
	return { rotationMatrix.m[1][0], rotationMatrix.m[1][1], rotationMatrix.m[1][2] };
}

Vector3 TransformComponent::GetScale() const
{
	return transform.scale;
}

void TransformComponent::SetScale(const Vector3& newScale)
{
	// 값이 그대로면 월드 행렬도 이미 최신이라 자손까지 다시 계산하지 않는다.
	if (transform.scale == newScale) { return; }
	transform.scale = newScale;
	UpdateWorldMatrix();
}
