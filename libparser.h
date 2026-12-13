#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

enum class Symbol_type : char {
	undefined = 'U',
	defined = 'T',
	defined_weak = 'W',
};

std::string demangled_name(std::string_view mangled_name);
void narrow_to_base_name(std::string_view &name);

template <bool view = false>
struct Symbol {
	std::string demangled_name() const {
		return ::demangled_name(mangled_name);
	}
	std::string base_name() const;

	Symbol_type type;
	std::conditional_t<view, std::string_view, std::string> mangled_name;

	friend std::ostream &operator<<(std::ostream &os, const Symbol<true> &symbol);
	friend std::ostream &operator<<(std::ostream &os, const Symbol<false> &symbol);
};

std::vector<Symbol<>> parse_lib(const std::filesystem::path &path, bool include_undefined, const std::vector<std::filesystem::path> &search_dirs);
std::vector<Symbol<true>> parse_lib_owning_views(const std::filesystem::path &path, bool include_undefined,
												 const std::vector<std::filesystem::path> &search_dirs);

std::vector<std::filesystem::path> gcc_lib_paths(std::string_view compiler = "gcc");
