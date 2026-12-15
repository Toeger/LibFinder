#pragma once

#include "iterable.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

enum class Source { dpkg };

struct Sources_state {
	struct Source_state {
		Source source;
		std::string state; //must contain neither '\n' nor '\0'
	};
	std::map<Source, std::string /*state*/> sources;
	[[nodiscard]] const std::string &of(Source source) const;
	[[nodiscard]] std::string to_string() const;
	[[nodiscard]] static Sources_state from_string(std::string_view str);
};

[[nodiscard]] Sources_state get_install_status();

struct Dpkg_Packages : Iterable {
	Dpkg_Packages();
	void assign_next(std::optional<std::string_view> &next);
	Dpkg_Packages(Dpkg_Packages &&) = delete;

	private:
	std::string packages;
	std::string_view view;
};

struct Dpkg_Libraries : Iterable {
	Dpkg_Libraries();
	void assign_next(std::optional<std::filesystem::path> &next);

	private:
	std::string libs;
};

struct Reverse_Lines : Iterable {
	std::string_view lines;
	char separator = '\n';

	std::optional<std::string_view> get_next();

	bool finished() const {
		return lines.empty();
	}

	friend Reverse_Lines &&operator|(Reverse_Lines &&rl, std::string_view sv) {
		rl.lines = sv;
		return std::move(rl);
	}
	friend Reverse_Lines &operator|(Reverse_Lines &rl, std::string_view sv) {
		rl.lines = sv;
		return rl;
	}
	friend Reverse_Lines &&operator|(Reverse_Lines &&rl, char c) {
		rl.separator = c;
		return std::move(rl);
	}
	friend Reverse_Lines &operator|(Reverse_Lines &rl, char c) {
		rl.separator = c;
		return rl;
	}
};

struct Recently_Changed_Dpkg_Package {
	std::string_view package_name;
	std::string_view timestamp;
	//enum class Action { installed, updated, removed } action; //not actually needed
};

struct Recently_Changed_Dpkg_Packages : Iterable {
	Recently_Changed_Dpkg_Packages();

	void assign_next(std::optional<Recently_Changed_Dpkg_Package> &next);

	std::vector<std::filesystem::path> dpkg_logs;
	std::string packages;
	Reverse_Lines package_input_stream;
};
