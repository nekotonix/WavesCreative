#pragma once
#include <string>
#include <fstream>
#include "../../include/curl/curl.h"
#include "../../include/json.hpp"

namespace curlik {
	static size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* data);
	std::string postRequest(const std::string& url, const std::string& postData);
	std::string getRequest(const std::string& url);
	std::string postJsonRequest(const std::string& url, const std::string& jsonData);
}