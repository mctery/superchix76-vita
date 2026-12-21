#ifndef PLATFORM_LOG_H_
#define PLATFORM_LOG_H_

namespace pf
{

void logInit(const char* logFilePath);
void logShutdown();

void logSetConsole(bool enabled);

void logDebug(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void logInfo(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void logError(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

void logBlock(const char* text, unsigned length);

[[noreturn]] void fatal(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

}

#define LOG_ONCE(...) do { static bool s_logged = false; if (!s_logged) { s_logged = true; pf::logInfo(__VA_ARGS__); } } while (0)

#endif
