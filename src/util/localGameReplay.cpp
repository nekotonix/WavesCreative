#include "localGameReplay.h"
bool LocalGameReplay::IsHangar = false;
bool LocalGameReplay::ReplayLockedChecker = true;
bool LocalGameReplay::ReplayLockedExtendedEditor = false;
xocore::tStartReplayRecord* LocalGameReplay::StartReplayOrig = nullptr;
xocore::tIsHangar* LocalGameReplay::IsHangarOrig = nullptr;

__int64 LocalGameReplay::CustomStartReplay(__int64 a1) {
	if (LocalGameReplay::IsHangar || LocalGameReplay::ReplayLockedChecker || LocalGameReplay::ReplayLockedExtendedEditor || LocalGameReplay::StartReplayOrig==nullptr) {
		return 0;
	}

	return LocalGameReplay::StartReplayOrig(a1);
}
//Если пытаемся записать реплей в ангаре нас крашит
__int64 LocalGameReplay::CustomIsHangar(__int64 a1) {
	__int64 isHangar = LocalGameReplay::IsHangarOrig(a1);
	LocalGameReplay::IsHangar = isHangar != 0;

    return isHangar;
}