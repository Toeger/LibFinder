#pragma once

#pragma once

#include "bimpl.h"
#include "color.h"

#include <filesystem>
#include <map>
#include <ostream>
#include <stdexcept>

struct Libtooling {
	struct Location {
		std::filesystem::path path{};
		unsigned int line{};

		auto operator<=>(Location const &) const = default;
		operator bool() const {
			return line;
		}

		friend std::ostream &operator<<(std::ostream &os, const Location &location) {
			if (location.line) {
				return os << Color::file(location.path.string()) << ':' << Color::line(location.line);
			}
			return os << Color::file("<unknown location>");
		}
	};

	struct Symbol_Location {
		Location declaration{};
		bool is_definition{};
		Location usage{};
		friend std::ostream &operator<<(std::ostream &os, const Symbol_Location &location) {
			os << (location.is_definition ? "Definition" : "Declaration") << " at " << location.declaration << '\n';
			os << "Usage at " << location.usage << '\n';
			return os;
		}
	};

	struct File_Outside_Project_Exception : std::runtime_error {
		using std::runtime_error::runtime_error;
	};

	struct Failed_Loading_Project_Exception : std::runtime_error {
		using std::runtime_error::runtime_error;
	};

	Libtooling(const std::filesystem::path &source_directory, const std::filesystem::path &compile_commands_json);
	std::map<std::string /*mangled_name*/, Symbol_Location> &get_locations();

	private:
	struct Data;
	friend Data;
	static constexpr Bimpl_Info data_pimpl_info{.size = 8, .nothrow_movable = true, .wasteless = true};
	Bimpl<Data, data_pimpl_info> bimpl;
};

extern template struct Bimpl<Libtooling::Data, Libtooling::data_pimpl_info>;

template <>
struct std::formatter<Libtooling::Location, char> {
	template <class ParseContext>
	constexpr ParseContext::iterator parse(ParseContext &ctx) {
		auto it = ctx.begin();
		if (it != ctx.end() and *it != '}') {
			throw std::format_error{"Invalid format specifier for Libtooling::Location"};
		}
		return it;
	}

	template <class FmtContext>
	FmtContext::iterator format(const Libtooling::Location &location, FmtContext &ctx) const {
		if (location.line) {
			return std::format_to(ctx.out(), "{}{}{}:{}{}{}", Color::file, location.path.string(), Color::reset, Color::file, location.line, Color::reset);
		}
		return std::format_to(ctx.out(), "<invalid location>");
	}
};
