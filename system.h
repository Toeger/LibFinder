#pragma once

#include "iterable.h"

#include <filesystem>
#include <string>
#include <vector>

[[nodiscard]] const std::string &get_install_status();

struct Dpkg_Packages : Iterable {
	Dpkg_Packages();
	void assign_next(std::optional<std::string_view> &next);

	private:
	std::string packages;
	std::string_view view;
};

struct Reverse_Lines : Iterable {
	std::string_view lines;
	char separator = '\n';

	std::optional<std::string_view> get_next();
};

struct Recently_Installed_Dpkg_Package {
	std::string_view package_name;
	std::string_view timestamp;
};

struct Recently_Installed_Dpkg_Packages : Iterable {
	Recently_Installed_Dpkg_Packages();

	void assign_next(std::optional<Recently_Installed_Dpkg_Package> &next);

	std::vector<std::filesystem::path> dpkg_logs;
	std::string packages;
	Reverse_Lines package_input_stream;
};
