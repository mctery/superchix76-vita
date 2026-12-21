#pragma once
#include <string>

namespace port
{
// Installs the game from the InstallShield cabinets on the user's CD image (drive D: must hold it) into folder, the way the
// CD's own setup would: only the files the port uses, each compared with its SHA-256. Files that are there already with their
// size are kept, and so are the saves. HotChix2.exe comes last. False: the CD is another edition or the image is damaged.
bool installFromDisc(const std::string& folder);
}
