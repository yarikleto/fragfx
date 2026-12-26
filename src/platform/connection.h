#pragma once
#include <cstddef>
#include <string>

namespace platform {
constexpr int kNone = -1;
int Listen(const std::string &address, std::string &error);
int Accept(int listener);
long Receive(int connection, char *data, size_t size);     // 0: nothing now, -1: closed
long Send(int connection, const char *data, size_t size);
void Close(int connection);
void StopListening(int listener, const std::string &address);
} // namespace platform
