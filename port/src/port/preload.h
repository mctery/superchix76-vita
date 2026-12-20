#pragma once
// The game's data folder in memory. It holds 1,151 files, 21 MB in all, and opening and reading them from the memory card one
// by one takes about 2 of the seconds a player waits for a race. A thread reads them all while the game starts and while the
// player is in the menu; the game's files (win32::File, the WAV files of wave.cpp) are then served from memory. It also hands the
// JPEG files to the helpers of pictures.h. Without the memory for it everything is read from the card as before.
#include <cstdint>
#include <string>

namespace port { namespace preload
{

// Starts reading. folder: the one of the game, with a separator at the end.
void start(const std::string& folder);

// The whole file at this host path, if it belongs to the data folder; it is read now if that has not happened yet. False: the
// file has to be opened. The bytes stay where they are.
bool find(const std::string& path, const uint8_t** bytes, uint32_t* size);

// The file is about to be written or removed: it is never served from memory again.
void drop(const std::string& path);

// The game's main loop comes by: what the game will need next is read and decoded first, and nothing is read during a race.
void follow(uint32_t state);

}}
