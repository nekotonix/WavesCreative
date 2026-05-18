#pragma once
#include "pch.h"
#include "../core/xocore.h"

namespace LocalGameReplay {
	extern xocore::tStartReplayRecord* StartReplayOrig;
	__int64 CustomStartReplay(__int64 a1);
	
	extern xocore::tIsHangar* IsHangarOrig;
	__int64 CustomIsHangar(__int64);
	

	extern bool ReplayLockedChecker;
	extern bool ReplayLockedExtendedEditor;
	extern bool IsHangar;
}