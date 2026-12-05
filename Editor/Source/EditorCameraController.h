#pragma once

class EditorCamera;
class InputState;

/** 입력을 해석해 에디터 카메라의 회전, 위치와 투영 설정을 갱신한다. */
class EditorCameraController
{
public:
	/**
	 * allowDrag가 true이고 원근 투영에서 마우스 오른쪽 버튼을 누르는 동안 Raw 이동량으로 회전하고 키로 이동한다.
	 * 오른쪽 버튼 없이 휠 버튼만 누르는 동안, 또는 직교 투영에서 오른쪽이나 휠 버튼을 누르는 동안은
	 * Raw 이동량으로 카메라의 오른쪽과 위쪽 방향으로 평행 이동한다. 직교 투영에서는 회전과 키 이동을 하지 않고,
	 * 평행 이동 거리는 보이는 세로 범위에 비례한다.
	 * allowWheel이 true면 버튼과 관계없이 휠로 앞뒤 이동(원근 투영) 또는 확대와 축소(직교 투영)를 한다.
	 * deltaTime은 초 단위이며 키보드 이동 거리를 계산할 때 사용한다.
	 */
	void Update(EditorCamera& camera, const InputState& input, float deltaTime, bool allowDrag, bool allowWheel) const;

private:
	float moveSpeed = 500.0f;
	// Raw 이동량 한 단위당 회전 각도(도)다. 게임 시점과 같은 값으로 시작한다.
	float mouseSensitivity = 0.15f;
	// 평행 이동에서 Raw 이동량 한 단위당 이동하는 거리(cm)다. 직교 투영에서는 세로 범위 1000cm일 때의 값이다.
	float panDistancePerUnit = 1.0f;
	// 원근 투영에서 휠을 앞으로 한 칸 굴릴 때 전진하는 거리(cm)다.
	float dollyDistancePerNotch = 100.0f;
	// 직교 투영에서 휠을 앞으로 한 칸 굴릴 때 세로 범위에 곱하는 배율이다.
	float orthographicZoomFactorPerNotch = 0.9f;
};
