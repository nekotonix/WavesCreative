#ifndef DRAWING_H
#define DRAWING_H

#include <string>

#include "../netkot/entity.h"
#include "pch.h"
#include "../core/xocore.h"
#include "localGameReplay.h"
#include "../netkot/memoryController.h"
#include "../netkot/unlimitEditor.h"
//#include "UI.h"

class Drawing
{
private:
	LPCSTR lpWindowName = "D3D11 Overlay ImGui";
	ImVec2 vWindowSize = { 350, 75 };
	ImGuiWindowFlags WindowFlags = 0;
	
	bool bDraw = true;

	bool bDrawCubeEaster = false;
	bool bDrawDebug = false;

	HWND target;
public:
	Drawing(HWND targetWindow);
	~Drawing();

	bool isActive();
	void Draw();



};

#endif