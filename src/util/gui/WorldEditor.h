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

struct MapObject; // определён в WorldEditor.cpp

class WorldEditor {
private:
	EntityStruct* raycastedEntity = nullptr;
	Vec3 raycastHitPos{};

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

	//выделение: иерархия <-> мир
	void SyncSelectionFromHierarchy();
	void SyncHierarchyFromSelection();
	void DeleteSelectedObjects(int contextIndex);
	void DuplicateSelectedObjects(int contextIndex);

	//применение флагов к живой entity
	void SetObjectVisible(MapObject& obj, bool visible);   // hide = despawn, show = respawn
	void ApplyObjectPhysics(MapObject& obj);               // SetProperty("collision", ...)

	//save/load (.mxml, формат оригинальной игры)
	bool SaveSceneFile(const std::string& path);
	bool SavePropsFile(const std::string& path);
	bool LoadMxmlFile(const std::string& path);
	void DoSave();
	void DoSaveAs();
	void DoSaveMap();
	void DoLoad();

	//windows
	void DrawGizmo();
	void DrawEditor();
	void DrawHierarchy();
	void DrawToolbar();
	void DrawCreateModal();
	void DrawSettingsPopup();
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