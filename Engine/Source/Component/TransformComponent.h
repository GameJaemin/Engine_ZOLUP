#pragma once

#include "Component.h"
#include "Core/Math/EulerAngles.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"

class TransformComponent : public Component
{
public:
	/** 부모 기준(부모가 없으면 월드) 위치, 회전, 크기 묶음의 복사본을 반환한다. 행렬이 필요하면 ToMatrix()를 호출한다. */
	Transform GetTransform() const;

	/** 위치, 회전, 크기를 한 번에 부모 기준으로 설정한다. 회전은 유한한 단위 쿼터니언이어야 하며 그대로 저장한다. */
	void SetTransform(const Transform& newTransform);

	/**
	 * 부모들의 변환을 모두 합친 월드 행렬을 반환한다. 행 벡터 규칙을 따른다.
	 * 값을 바꾸거나 부모가 바뀔 때 미리 계산해 둔 값이라 부를 때 계산하지 않는다. 부모가 없으면 GetTransform().ToMatrix()와 같다.
	 */
	Matrix4x4 GetWorldMatrix() const;

	/**
	 * 부모들의 변환을 모두 합친 월드 위치, 회전, 크기를 반환한다. GetWorldMatrix()를 분해한 값이다.
	 * 부모의 크기가 축마다 다르고 자식이 회전해 있으면 찌그러짐은 담을 수 없어 근삿값이 된다.
	 */
	Transform GetWorldTransform() const;

	/** 부모들의 변환을 적용한 월드 위치를 cm 단위로 반환한다. 월드 행렬의 이동 성분만 읽는다. */
	Vector3 GetWorldPosition() const;

	/** 부모 기준 위치의 복사본을 반환한다. */
	Vector3 GetPosition() const;

	void SetPosition(const Vector3& newPosition);

	/** 월드 위치가 newWorldPosition(cm)이 되도록 부모 기준 위치를 바꾼다. 부모 행렬의 역이 없으면(크기 0) 바꾸지 않고 false를 반환한다. */
	bool SetWorldPosition(const Vector3& newWorldPosition);

	/**
	 * 부모 기준 회전을 도 단위 오일러 각으로 바꿔 반환한다. 내부는 쿼터니언으로 저장하므로
	 * 설정한 값과 같은 회전을 나타내는 다른 각도일 수 있다. 범위는 Quaternion::ToEulerAngles를 따른다.
	 */
	EulerAngles GetRotation() const;

	/** 부모 기준 회전을 오일러 각으로 설정한다. 각 값은 유한해야 하며 내부에서 쿼터니언으로 바꿔 저장한다. */
	void SetRotation(const EulerAngles& newRotation);

	/** 부모 기준 회전 쿼터니언의 복사본을 반환한다. 오일러 각을 거치지 않아 저장한 값과 정확히 같다. */
	Quaternion GetRotationQuaternion() const;

	/** 부모 기준 회전을 쿼터니언으로 설정한다. 유한하고 길이가 1에 가까울 때만 받아 그대로 저장하며, 아니면 기존 값을 유지하고 false를 반환한다. */
	bool SetRotationQuaternion(const Quaternion& newRotation);

	/**
	 * 월드 회전이 newWorldRotation이 되도록 부모 기준 회전을 바꾼다. 유한한 단위 쿼터니언이어야 한다.
	 * 부모의 크기가 축마다 다르면 GetWorldTransform처럼 근삿값이다.
	 */
	void SetWorldRotation(const Quaternion& newWorldRotation);

	/**
	 * GetWorldTransform()이 월드 행렬에서 추출한 회전으로 로컬 +Z를 돌려 전방 방향을 구한다.
	 * 월드 행렬에 전단이 있으면 방향은 근삿값이다. 저장된 회전은 유한한 단위 쿼터니언이어야 한다.
	 */
	Vector3 GetForwardVector() const;

	/** GetForwardVector와 같은 방식으로 로컬 +Y를 돌려 위쪽 방향을 구한다. */
	Vector3 GetUpVector() const;

	/** 부모 기준 축별 배율의 복사본을 반환한다. */
	Vector3 GetScale() const;

	/**
	 * 부모 기준 축별 배율을 설정한다. 단위가 없고 1이 원래 크기다. 각 값은 유한해야 한다.
	 * 0은 해당 축으로 납작하게 만들고, 음수는 해당 축으로 뒤집는다.
	 */
	void SetScale(const Vector3& newScale);

	/** 소속 객체가 정해지면 부모를 반영해 월드 행렬을 다시 계산한다. */
	void OnRegister() override;

	/**
	 * 부모가 바뀐 뒤 부른다. 값 설정 함수는 스스로 부르므로 따로 부르지 않아도 된다. 값 설정 함수는 부모 기준 값이 그대로면 다시 계산하지 않는다.
	 * 자기와 자손의 월드 행렬을 다시 계산한다. 자손은 각 객체의 첫 TransformComponent만 갱신한다.
	 */
	void UpdateWorldMatrix();

private:
	// 부모 기준 값이다. 부모가 없으면 월드 값과 같다.
	Transform transform;
	// transform과 부모의 worldMatrix를 곱한 값이다. 설정 함수, OnRegister, UpdateWorldMatrix가 갱신한다.
	Matrix4x4 worldMatrix;
};
