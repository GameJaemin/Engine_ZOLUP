#include "CameraViewInfo.h"

#include <cmath>

namespace CameraProjection
{
	bool IsValidVerticalFovDegrees(float degrees)
	{
		return std::isfinite(degrees) && degrees > 0.0f && degrees < 180.0f;
	}

	bool IsValidOrthographicHeight(float height)
	{
		return std::isfinite(height) && height > 0.0f;
	}

	bool AreValidClipDistances(float nearDistance, float farDistance)
	{
		return std::isfinite(nearDistance) && std::isfinite(farDistance) && nearDistance > 0.0f && farDistance > nearDistance;
	}
}

Matrix4x4 CameraViewInfo::CalculateViewMatrix() const
{
	const Vector3 inversePosition = { -position.x, -position.y, -position.z };

	// 카메라 월드 행렬(회전 * 이동)의 역이다. 이동을 먼저 되돌린 뒤 반대 회전을 적용한다.
	return Matrix4x4::CreateTranslation(inversePosition) * Matrix4x4::CreateFromQuaternion(rotation.GetInverse());
}

bool CameraViewInfo::CalculateProjectionMatrix(float aspectRatio, Matrix4x4& outProjectionMatrix) const
{
	// 0이면 투영 공식에서 0으로 나누고, 음수면 화면 좌우가 뒤집힌다. 창이 최소화되면 높이가 0이 될 수 있다.
	if (!std::isfinite(aspectRatio) || aspectRatio <= 0.0f) { return false; }
	if (!CameraProjection::AreValidClipDistances(nearClipDistance, farClipDistance)) { return false; }

	if (projectionMode == CameraProjectionMode::Orthographic)
	{
		if (!CameraProjection::IsValidOrthographicHeight(orthographicHeight)) { return false; }

		outProjectionMatrix = Matrix4x4::CreateOrthographicViewSize(orthographicHeight * aspectRatio, orthographicHeight, nearClipDistance, farClipDistance);
		return true;
	}

	if (!CameraProjection::IsValidVerticalFovDegrees(verticalFovDegrees)) { return false; }

	outProjectionMatrix = Matrix4x4::CreatePerspectiveFieldOfView(verticalFovDegrees, aspectRatio, nearClipDistance, farClipDistance);
	return true;
}

bool CameraViewInfo::ProjectWorldToScreen(const Vector3& worldPosition, const Vector2& screenSize, Vector2& outScreenPosition) const
{
	// 양수 비교로 0 이하인 크기와 NaN을 거른다.
	if (!(screenSize.x > 0.0f) || !(screenSize.y > 0.0f)) { return false; }

	Matrix4x4 projectionMatrix;
	if (!CalculateProjectionMatrix(screenSize.x / screenSize.y, projectionMatrix)) { return false; }

	// 카메라 공간은 +Z가 앞이다. 카메라 위치를 지나는 면 뒤쪽 점은 화면에 대응하지 않는다.
	const Vector3 viewPosition = CalculateViewMatrix().TransformPoint(worldPosition);
	if (!(viewPosition.z > 0.0f)) { return false; }

	// TransformPoint는 w를 계산하지 않으므로 직접 곱한다. 원근은 w = z, 직교는 w = 1이다.
	const Matrix4x4& p = projectionMatrix;
	const float clipX = viewPosition.x * p.m[0][0] + viewPosition.y * p.m[1][0] + viewPosition.z * p.m[2][0] + p.m[3][0];
	const float clipY = viewPosition.x * p.m[0][1] + viewPosition.y * p.m[1][1] + viewPosition.z * p.m[2][1] + p.m[3][1];
	const float clipW = viewPosition.x * p.m[0][3] + viewPosition.y * p.m[1][3] + viewPosition.z * p.m[2][3] + p.m[3][3];

	// 원근 나눗셈 결과는 -1~1이며 위쪽이 +Y다. 왼쪽 위 기준 화면 좌표로 바꾸려고 세로를 뒤집는다.
	const float ndcX = clipX / clipW;
	const float ndcY = clipY / clipW;
	outScreenPosition = Vector2{ (ndcX + 1.0f) * 0.5f * screenSize.x, (1.0f - ndcY) * 0.5f * screenSize.y };
	return true;
}
