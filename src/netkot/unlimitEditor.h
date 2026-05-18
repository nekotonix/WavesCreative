#pragma once
#include <string>
#include "../core/xocore.h"
#include "gameloopwork.h"
#include "entity.h"

namespace Editor {

	inline xocore::tTurnBackPart* TurnBackOrig;
	inline xocore::tShowError* ShowErrorOrig;


	char FakeShowError(int64_t state);
	char* FakeTurnBackPart(char* a1, unsigned int a2, unsigned int a3);

	inline bool forceDisableErrors = false;

	void MirrorSelectedCarEditor();
}

