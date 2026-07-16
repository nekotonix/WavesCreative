#include "networksysController.h"
#include "../util/wavesdiag.h"

//Э¾ ЫУЫ ²‗¯ ­УЯ¯‗УХ‗ хУµХ   ЭХ юЭУ■


namespace networkCtrl {
	void SetMyConnString(const char* luastr, ServerMode mode) {
		if (!luastr) return;
		char* new_conn = _strdup(luastr);
		if (!new_conn) {
			return;
		}
		char* old = tempConnectionString;
		tempConnectionString = new_conn;
		free(old);

		shouldServer = mode;
	}

	bool FakeIsRunningWithMake(__int64 pThis) {
		WAVES_HOOK("FakeIsRunningWithMake");
		TryRunServer* triedOpen;
		TryCloseServer* triedClose;
		TryConnectServer* tryconn;
		IsSeatsOpened* checkSeats;
		OpenSeats* oSeats;
		SendBroadsend* sendBroadsend;

		auto funcTable = reinterpret_cast<long long*>(xocore::vNetworkFuncTable);
		GotPThis = true;
		pThisV = pThis;

		switch(shouldServer){
			case ServerMode::SERVER:
				shouldServer = ServerMode::NOTHING;
				if (origChechOnline(pThis)) {
					//need stop server
					unsigned int workingMode = 8;

					checkSeats = (IsSeatsOpened*)funcTable[NetworkTableFuncPosition::IsSeatsOpened];
					checkSeats(pThis);
					if (checkSeats)
						workingMode = 7;

					triedClose = (TryCloseServer*)funcTable[NetworkTableFuncPosition::TryCloseConnection];
					triedClose(pThis, workingMode);
				}
				triedOpen = (TryRunServer*)funcTable[NetworkTableFuncPosition::TryStartServer];
				triedOpen(pThis, 0, 0LL);

				BaseCommands::ExecuteLua(tempConnectionString);
				break;
			case ServerMode::SERVERWITHSEATS:
				shouldServer = ServerMode::NOTHING;
				if (origChechOnline(pThis)) {
					//need stop server
					unsigned int workingMode = 8;

					checkSeats = (IsSeatsOpened*)funcTable[NetworkTableFuncPosition::IsSeatsOpened];
					checkSeats(pThis);
					if (checkSeats)
						workingMode = 7;

					triedClose = (TryCloseServer*)funcTable[NetworkTableFuncPosition::TryCloseConnection];
					triedClose(pThis, workingMode);
				}
				oSeats = (OpenSeats*)funcTable[NetworkTableFuncPosition::SetSeats];
				oSeats(pThis, 1);

				triedOpen = (TryRunServer*)funcTable[NetworkTableFuncPosition::TryStartServer];
				triedOpen(pThis, 0, 0LL);

				oSeats = (OpenSeats*)funcTable[NetworkTableFuncPosition::SetSeats];
				oSeats(pThis, 0);

				sendBroadsend = (SendBroadsend*)funcTable[NetworkTableFuncPosition::SendBroadSendLevelLoad];
				sendBroadsend(pThis, tempConnectionString);
				break;
			case ServerMode::CLIENT:
				if (origChechOnline(pThis)) { //[ 6 ] ¶ЮЫ± Ф№ЩХ‗У
					//need stop server
					unsigned int workingMode = 8;

					checkSeats = (IsSeatsOpened*)funcTable[NetworkTableFuncPosition::IsSeatsOpened];
					checkSeats(pThis);
					if (checkSeats)
						workingMode = 7;

					triedClose = (TryCloseServer*)funcTable[NetworkTableFuncPosition::TryCloseConnection];
					triedClose(pThis, workingMode);
				}
				shouldServer = ServerMode::NOTHING;
				tryconn = (TryConnectServer*)funcTable[NetworkTableFuncPosition::Connect];
				tryconn(pThis, const_cast<const char*>(tempConnectionString));
				break;
		}
		//Ф№ю№ФУХэ ¯­ЮТ
		return origChechOnline(pThis);
	}
}