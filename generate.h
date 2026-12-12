#pragma once

#include <filesystem>
#include <vector>

void update(int jobs);
void update(std::vector<std::filesystem::path> &&libraries, int jobs);
void update_dpkg(int jobs);
