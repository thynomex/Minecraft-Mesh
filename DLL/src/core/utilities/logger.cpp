#include "logger.h"
#pragma comment(lib, "Shell32.lib")

std::string Logger::s_logPath = "";
std::mutex Logger::s_mutex;
