#include "Drawing.h"
#include "../mods/BaseCmd.h"

static bool btnInsertWasDown = false;
static bool btnDeleteWasDown = false;
static bool bMakeReplayOnNextLevel = false;


Drawing::Drawing(HWND targetWindow) {
	target = targetWindow;
}
Drawing::~Drawing() {

}

bool Drawing::isActive()
{
	return bDraw == true;
}


//roflocube
Vec3 RotatePoint(Vec3 p, float angX, float angY, float angZ) {
	Vec3 result = p;
	float cosA, sinA;

	//x
	cosA = cosf(angX); sinA = sinf(angX);
	p = result;
	result.y = p.y * cosA - p.z * sinA;
	result.z = p.y * sinA + p.z * cosA;

	//y
	cosA = cosf(angY); sinA = sinf(angY);
	p = result;
	result.x = p.x * cosA + p.z * sinA;
	result.z = -p.x * sinA + p.z * cosA;

	//z
	cosA = cosf(angZ); sinA = sinf(angZ);
	p = result;
	result.x = p.x * cosA - p.y * sinA;
	result.y = p.x * sinA + p.y * cosA;

	return result;
}


void TestRead() {
	__int64 data[40];
	xocore::fReaderCtor(data);
	poebota pbt;
	static char buffer[255];
	strcpy_s(buffer, MAX_PATH_LEN, "ui/textures/logo.tfh");
	pbt.data = reinterpret_cast<__int64*>(buffer);
	pbt.size = strlen("ui/textures/logo.tfh");
	memoryCtrl::FakeReadFile(data, &pbt, 0, 74);
	char* read_content = reinterpret_cast<char*>(data[28]);
	unsigned int content_size = *reinterpret_cast<unsigned int*>(reinterpret_cast<char*>(data) + 232);

	if (read_content != nullptr) {
		printf("Read: %u\n", content_size);
		printf("Data: %s\n", read_content);
	}
	else {
		printf("Buffer is empty or file not found.\n");
	}
	xocore::fReaderDtor(data);
}
void TestRead2() {
	__int64 data[40];
	xocore::fReaderCtor(data);
	poebota pbt;
	static char buffer[255];
	strcpy_s(buffer, MAX_PATH_LEN, "ui/textures/logo.dds");
	pbt.data = reinterpret_cast<__int64*>(buffer);
	pbt.size = strlen("ui/textures/logo.dds");
	memoryCtrl::FakeReadFile(data, &pbt, 0, 74);
	char* read_content = reinterpret_cast<char*>(data[28]);
	unsigned int content_size = *reinterpret_cast<unsigned int*>(reinterpret_cast<char*>(data) + 232);

	if (read_content != nullptr) {
		printf("Read: %u\n", content_size);
		printf("Data: %s\n", read_content);
	}
	else {
		printf("Buffer is empty or file not found.\n");
	}
	xocore::fReaderDtor(data);
}


// Углы вращения (должны сохраняться между кадрами)
static float rotationX = 0.0f;
static float rotationY = 0.0f;
static float rotationZ = 0.0f;

void Drawing::Draw()
{
	if (!isActive())
		return;

	if (GetForegroundWindow() == target) {
		bool isInsertDown = (GetAsyncKeyState(VK_HOME) & 0x8000) != 0;
		if (isInsertDown && !btnInsertWasDown) bDrawCubeEaster = !bDrawCubeEaster;
		btnInsertWasDown = isInsertDown;

		bool isDeleteDown = (GetAsyncKeyState(VK_DELETE) & 0x8000) != 0;
		if (isDeleteDown && !btnDeleteWasDown) bDrawDebug = !bDrawDebug;
		btnDeleteWasDown = isDeleteDown;
	}

	// 3. Отрисовка 3D куба
	if (bDrawCubeEaster)
	{
		ImGui::SetNextWindowSize({ 200, 200 }, ImGuiCond_Once);
		ImGui::Begin("Editor", &bDrawCubeEaster);
		ImGui::Text("PRESS HOME TO CLOSE");

		ImDrawList* drawList = ImGui::GetWindowDrawList();

		ImVec2 windowPos = ImGui::GetWindowPos();
		ImVec2 contentRegionMax = ImGui::GetContentRegionMax();
		ImVec2 windowCenter = ImVec2(windowPos.x + contentRegionMax.x * 0.5f, windowPos.y + contentRegionMax.y * 0.5f);

		float cubeSize = 50.0f;
		float speed = 1.0f * ImGui::GetIO().DeltaTime;

		rotationX += speed * 0.5f;
		rotationY += speed * 0.3f;
		rotationZ += speed * 0.1f;

		Vec3 vertices[8] = {
			{-cubeSize, -cubeSize, -cubeSize}, { cubeSize, -cubeSize, -cubeSize},
			{ cubeSize,  cubeSize, -cubeSize}, {-cubeSize,  cubeSize, -cubeSize},
			{-cubeSize, -cubeSize,  cubeSize}, { cubeSize, -cubeSize,  cubeSize},
			{ cubeSize,  cubeSize,  cubeSize}, {-cubeSize,  cubeSize,  cubeSize}
		};

		ImVec2 projectedPoints[8];
		for (int i = 0; i < 8; ++i) {
			Vec3 rotated = RotatePoint(vertices[i], rotationX, rotationY, rotationZ);
			projectedPoints[i] = ImVec2(windowCenter.x + rotated.x, windowCenter.y + rotated.y);
		}

		ImU32 lineColor = IM_COL32(255, 255, 0, 255);
		float thickness = 2.0f;

		drawList->AddLine(projectedPoints[0], projectedPoints[1], lineColor, thickness);
		drawList->AddLine(projectedPoints[1], projectedPoints[2], lineColor, thickness);
		drawList->AddLine(projectedPoints[2], projectedPoints[3], lineColor, thickness);
		drawList->AddLine(projectedPoints[3], projectedPoints[0], lineColor, thickness);

		drawList->AddLine(projectedPoints[4], projectedPoints[5], lineColor, thickness);
		drawList->AddLine(projectedPoints[5], projectedPoints[6], lineColor, thickness);
		drawList->AddLine(projectedPoints[6], projectedPoints[7], lineColor, thickness);
		drawList->AddLine(projectedPoints[7], projectedPoints[4], lineColor, thickness);

		drawList->AddLine(projectedPoints[0], projectedPoints[4], lineColor, thickness);
		drawList->AddLine(projectedPoints[1], projectedPoints[5], lineColor, thickness);
		drawList->AddLine(projectedPoints[2], projectedPoints[6], lineColor, thickness);
		drawList->AddLine(projectedPoints[3], projectedPoints[7], lineColor, thickness);

		ImGui::End();
	}


	// 4. Дебаг-меню с камерой
	if (bDrawDebug)
	{
		GameCamera* cameraPtr = GetCamera();
		ImGui::Begin("DebugWindow", &bDrawDebug);
		ImGui::TextColored(ImVec4(1, 1, 0, 1), "PRESS DELETE TO CLOSE");
		ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
		ImGui::Separator();

		if (ImGui::Button("Test Scan Entities"))
		{
			ScanAllEntities();
		}
		ImGui::SameLine();
		if (ImGui::Button("Test Mirror 1"))
		{
			
		}

		ImGui::SameLine();

		if (ImGui::Button("Replay ui"))
		{
			BaseCommands::ExecuteDebugCommand("replay_ui");
		}


		if (ImGui::Checkbox("Enable Editor V2", &EditorV2Enabled))
		{
			MessageBoxA(MB_OK,"Reload Level To Get Changes\nWarn info:\n\tWork carefully! This mode is unstable\n\tReplay is unavailable in this mode!\nUse only Base or FreeForAll gamemodes!","Information",NULL);
		}
		ImGui::SameLine();
		if (ImGui::Checkbox("Replay on next level", &bMakeReplayOnNextLevel))
		{
			LocalGameReplay::ReplayLockedChecker = !bMakeReplayOnNextLevel;
			if (bMakeReplayOnNextLevel) {
				BaseCommands::ExecuteDebugCommand("set sv_forceReplayRecord 1");
			}
			else {
				BaseCommands::ExecuteDebugCommand("set sv_forceReplayRecord 0");
			}
		}
		if (LocalGameReplay::IsHangar) {
			ImGui::Text("Replay can't be recorded in editor!");
		}
		
		ImGui::Separator();
		ImGui::Text("Gizmo Testing V2:");

		//название дефа вроде 256
		static char entityModelBuffer[256] = "CarPart_BoxSolid2x2";

		// Текстовое поле для ввода имени модели
		ImGui::SetNextItemWidth(400.0f);
		ImGui::InputText("##def", entityModelBuffer, IM_ARRAYSIZE(entityModelBuffer));
		ImGui::SameLine();
		
		static float fov_value = 1.0f;
		if (ImGui::SliderFloat("Camera FOV", &fov_value, 0.001f, 2.000f, "%.3f"))
		{
			GameCamera* cameraPtr = GetCamera();
			if (cameraPtr) cameraPtr->fovRad = fov_value;
		}

		if (cameraPtr) {
			ImGui::Text("Ptr: %p", (void*)cameraPtr);
			ImGui::Separator();

			if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::DragFloat3("Position", &cameraPtr->position.x, 0.1f);
				ImGui::DragFloat3("Joint", &cameraPtr->joint.x, 0.1f);
				ImGui::DragFloat3("Up Direction", &cameraPtr->upDir.x, 0.01f);

				Vec3 Dir = GetCameraDir(cameraPtr);
				ImGui::Text("Dir %f %f %f", Dir.x, Dir.y, Dir.z);
			}

			if (ImGui::CollapsingHeader("Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
				float verticalFov = cameraPtr->fovRad;
				float horizontalFov = 2.0f * atanf(tanf(verticalFov / 2.0f) * 16.0f / 10.0f);
				float vDeg = verticalFov * (180.0f / 3.14159265f);
				float hDeg = horizontalFov * (180.0f / 3.14159265f);

				if (ImGui::SliderFloat("FOV (Horizontal, game)", &hDeg, 1.0f, 120.0f)) {
					if (xocore::vFovCvar) *xocore::vFovCvar = hDeg;
				}

				ImGui::Text("Aspect Ratio: 16:10 (1.6)");
				ImGui::Text("Vertical FOV: %.2f deg", vDeg);
				ImGui::Text("Horizontal FOV: %.2f deg", hDeg);
				ImGui::Text("FOV Address (dbg): %p", (void*)&cameraPtr->fovRad);

				if (ImGui::Button("Copy Address to Clipboard")) {
					char addrStr[32];
					sprintf(addrStr, "%p", (void*)&cameraPtr->fovRad);
					ImGui::SetClipboardText(addrStr);
				}
			}
		}
		else {
			ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "Camera pointer is NULL!");
		}
		ImGui::End();
	}
}


