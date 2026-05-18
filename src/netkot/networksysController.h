#pragma once
#include <Windows.h>
#include <cstdint>
#include <cstring>
#include <thread>
#include "../mods/BaseCmd.h"
#include "../../include/lua5.1/lua.hpp"

namespace NetworkTableFuncPosition {
	constexpr std::ptrdiff_t IsServerRunning = 1; //(GlobalNetworkSystem);
	constexpr std::ptrdiff_t TryStartServer = 5; //(GlobalNetworkSystem, int isDedicated, __int64 Params);
	constexpr std::ptrdiff_t ExecuteLuaRpc = 11; //(GlobalNetworkSystem, LuaState(clientIdx:int, lua:string) );

	constexpr std::ptrdiff_t Connect = 20; //(GlobalNetworkSystem, connectAddr);
	constexpr std::ptrdiff_t SetSeats = 6; //(GlobalNetworkSystem,int mode); //mode: 1 => 0
	constexpr std::ptrdiff_t SendBroadSendLevelLoad = 12; //(GlobalNetworkSystem,const char* levelFullPath); //levelFullPath: levels/maps/bridge
	constexpr std::ptrdiff_t IsSeatsOpened = 34; //(GlobalNetworkSystem);
	constexpr std::ptrdiff_t IsAnotherOneSeatAvailable = 15; //(GlobalNetworkSystem, maxSeatsWithoutHost);


	constexpr std::ptrdiff_t TryCloseConnection = 32; //(GlobalNetworkSystem, workingMode); //workingMode: 7 - Close*, 8 - Close without seats
	//pls make luarpc...
}

namespace networkCtrl {
	typedef bool(__fastcall* IsServerRunning_t)(__int64 pThis);
	typedef char(__fastcall TryRunServer)(__int64 globalNetworkSystem, int isDedicated, __int64);
	typedef char(__fastcall TryConnectServer)(__int64 globalNetworkSystem, const char* host);
	typedef char(__fastcall TryCloseServer)(__int64 globalNetworkSystem, unsigned int workMode);
	typedef char(__fastcall IsSeatsOpened)(__int64 globalNetworkSystem);
	typedef char(__fastcall OpenSeats)(__int64 globalNetworkSystem, int mode);
	typedef char(__fastcall SendBroadsend)(__int64 globalNetworkSystem, const char* levelName);
	typedef char(__fastcall LuaRpc)(__int64 globalNetworkSystem, __int64* a2);
	
	inline bool GotPThis = false;
	inline __int64 pThisV = NULL;
	inline IsServerRunning_t origChechOnline = nullptr;
	inline IsServerRunning_t checkServerHook = nullptr;

	enum ServerMode {
		NOTHING = 0,
		SERVER = 1,
		SERVERWITHSEATS = 2,
		CLIENT = 3
	};

	inline ServerMode shouldServer = ServerMode::NOTHING;
	inline char* tempConnectionString = _strdup("127.0.0.1");


	bool FakeIsRunningWithMake(__int64 pThis);
	void SetMyConnString(const char* connstr, ServerMode mode);

}