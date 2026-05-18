#pragma once
#include "../pch.h"
#include "../../core/xocore.h"
#include "../localGameReplay.h"
#include "../../netkot/entity.h"
#include "icons.h"
#include "../../mods/BaseCmd.h"
#include <string>
#include <functional>
#include <atomic>
#include "../../netkot/gameloopwork.h"

#define XRAY_VIZUALIZE

enum class LayoutPreset {
	Custom,
	Lunacy,
	Blender
};

class WorldEditor {
private:
	EntityStruct* raycastedEntity;
	Vec3 raycastHitPos;

	ImGuizmo::OPERATION currentGizmoOperation = ImGuizmo::TRANSLATE;
	ImGuizmo::MODE currentGizmoMode = ImGuizmo::WORLD;
	std::vector<EntityStruct*> selectedEntities;

	bool EditorMinimized = false;

	void SpawnEntity(GameCamera* cameraPtr, const char* def, bool isProp, float distance, const char* mobName);
	
	ImVec2 GetMouseClientPos();
	bool DoRayCastFromCamera(TraceLineResult* result);
	void DrawRayCastInfo();
	void DrawGizmoModeSelector();
	void ApplyPreset(LayoutPreset preset);
	void InputProcessor();
	//input-connectedc
	void HandleEntitySelection();

	//windows
	void DrawGizmo();
	void DrawEditor();
	void DrawHierarchy();
	void DrawToolbar();
	void DrawCreateModal();
#ifdef BLENDER_PANEL
	void DrawLeftSidebar();
#endif
	bool editor_enabled = false;
	bool editor_alreadyPressed = false; //чтобы нельзя было зажать кнопку

	HWND target;
public:
	void DrawAndInput();
	WorldEditor(HWND targetWindow);
	~WorldEditor();
};