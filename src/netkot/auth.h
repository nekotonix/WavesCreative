#pragma once
#ifdef FUCKING_AUTH
#include "curlik.h"
#include <iostream>
#include <string>
#include <fstream>
#include <chrono>
#include <thread>
#include <windows.h>
#include <shlobj.h>

extern std::pair<std::string, std::string> GetCredentials();
#endif