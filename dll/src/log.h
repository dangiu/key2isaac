// Append-only log file next to the DLL (key2x-isaac.log), for diagnosing a run after the fact.
#pragma once

void LogOpen(const wchar_t* path);
void Log(const char* fmt, ...);
