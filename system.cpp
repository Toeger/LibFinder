#include "system.h"
#include "command.h"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <regex>

constexpr bool is_number(char c) {
	return c >= '0' and c <= '9';
}

constexpr std::strong_ordering number_compare(std::string_view &lhs, std::string_view &rhs) {
	const std::string_view lhsnum{std::begin(lhs), std::find_if_not(std::begin(lhs), std::end(lhs), is_number)};
	const std::string_view rhsnum{std::begin(rhs), std::find_if_not(std::begin(rhs), std::end(rhs), is_number)};
	lhs.remove_prefix(lhsnum.size());
	rhs.remove_prefix(rhsnum.size());
	if (const auto size_comp = lhsnum.size() <=> rhsnum.size(); size_comp != std::strong_ordering::equal) {
		return size_comp;
	}
	return lhsnum <=> rhsnum;
}

constexpr std::strong_ordering number_string_compare(std::string_view lhs, std::string_view rhs) {
	for (;;) {
		if (lhs.empty()) {
			return rhs.empty() ? std::strong_ordering::equal : std::strong_ordering::less;
		}
		if (rhs.empty()) {
			return std::strong_ordering::greater;
		}
		const char clhs = lhs.front();
		const char crhs = rhs.front();
		if (clhs == crhs) {
			lhs.remove_prefix(1);
			rhs.remove_prefix(1);
			continue;
		}
		if (is_number(clhs)) {
			if (is_number(crhs)) {
				if (const auto result = number_compare(lhs, rhs); result == std::strong_ordering::less) {
					return result;
				} else if (result == std::strong_ordering::greater) {
					return result;
				} else {
					continue;
				}
			} else {
				return std::strong_ordering::greater;
			}
		} else {
			if (is_number(crhs)) {
				return std::strong_ordering::less;
			} else {
				return clhs <=> crhs;
			}
		}
	}
}

std::optional<std::string_view> Reverse_Lines::get_next() {
	const auto pos = lines.rfind(separator);
	if (pos == lines.npos) {
		if (not lines.empty()) {
			auto result = std::move(lines);
			lines = {};
			return result;
		}
		return std::nullopt;
	}
	std::string_view line = lines.substr(pos);
	lines.remove_suffix(line.size());
	line.remove_prefix(1);
	return line;
}

const std::regex dpkg_entry{R"((\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}) (?:(?:upgrade)|(?:remove)|(?:status installed)) ([^:]+):.*)"};

Recently_Changed_Dpkg_Packages::Recently_Changed_Dpkg_Packages() {
	for (const auto &dir : std::filesystem::directory_iterator{"/var/log/"}) {
		if (not std::string_view{dir.path().filename().c_str()}.starts_with("dpkg.")) {
			continue;
		}
		if (dir.is_directory()) {
			continue;
		}
		dpkg_logs.push_back(dir);
	}
	std::ranges::sort(dpkg_logs, [](const std::filesystem::path &lhs, const std::filesystem::path &rhs) {
		//throwing away the strong ordering makes me cry
		return number_string_compare(std::string_view{lhs.c_str()}, std::string_view{rhs.c_str()}) == std::strong_ordering::greater;
	});

	const auto &dpkg_log = dpkg_logs.back();
	packages = get_output_from_command(std::string_view{dpkg_log.c_str()}.ends_with(".gz") ? "zgrep" : "grep",
									   {"-E", " ((upgrade)|(remove)|(status installed)) ", dpkg_log});
	package_input_stream | packages;
}

void Recently_Changed_Dpkg_Packages::assign_next(std::optional<Recently_Changed_Dpkg_Package> &next) {
	if (auto log_entry = package_input_stream.get_next(); log_entry.has_value()) {
		auto &line = *log_entry;
		if (line.empty()) {
			return assign_next(next);
		}
		std::match_results<std::string_view::const_iterator> match;
		if (std::regex_match(std::begin(line), std::end(line), match, dpkg_entry)) {
			next = Recently_Changed_Dpkg_Package{
				.package_name = {match[2].first, match[2].second},
				.timestamp = {match[1].first, match[1].second},
			};
			return;
		} else {
			throw std::runtime_error{std::format("Failed parsing dpkg log in {} with line {}", dpkg_logs.back(), line)};
		}
	} else {
		dpkg_logs.pop_back();
		if (dpkg_logs.empty()) {
			next = std::nullopt;
			return;
		}
		packages = get_output_from_command(std::string_view{dpkg_logs.back().c_str()}.ends_with(".gz") ? "zgrep" : "grep",
										   {"-E", " ((upgrade)|(remove)|(status installed)) ", dpkg_logs.back()});
		package_input_stream | packages;
		return assign_next(next);
	}
}

Dpkg_Packages::Dpkg_Packages()
	: packages{get_output_from_command("dpkg", {"-l"})}
	, view{packages} {}

void Dpkg_Packages::assign_next(std::optional<std::string_view> &next) {
	std::string_view res = view.subview(0, view.find("\n"));
	if (res.empty()) {
		next = std::nullopt;
		return;
	}
	view.remove_prefix(res.size() + 1);
	if (not res.starts_with("ii ")) {
		return assign_next(next);
	}
	res.remove_prefix(4);
	next = res.substr(0, res.find(' '));
}

Sources_state get_install_status() {
	Sources_state retval;
	auto dpkg_version = get_output_from_command("dpkg --robot --version", {});
	if (not dpkg_version.empty() and dpkg_version.front() == '1') {
		auto packages = Recently_Changed_Dpkg_Packages{};
		if (auto latest_pack = packages.get_next()) {
			retval.sources[Source::dpkg] = latest_pack->timestamp;
		}
	}
	return retval;
}

const std::string &Sources_state::of(Source source) const {
	static std::string empty;
	if (const auto status = sources.find(source); status != std::end(sources)) {
		return status->second;
	}
	return empty;
}

static constexpr std::array source_strings = {"dpkg"};

static Source source_from_string(std::string_view str) {
	for (std::size_t i = 0; i < std::size(source_strings); i++) {
		if (source_strings[i] == str) {
			return static_cast<Source>(i);
		}
	}
	assert(false);
	throw std::runtime_error{"Invalid source string"};
}

std::string Sources_state::to_string() const {
	std::string retval;
	for (auto &[source, state] : sources) {
		assert(not state.contains('\n'));
		assert(not state.contains('\0'));
		retval += source_strings[static_cast<std::size_t>(source)];
		retval += ':';
		retval += state;
		retval += '\n';
	}
	return retval;
}

static std::string_view extract(std::string_view &str, char separator) {
	std::string_view result{str};
	const auto end_pos = result.find(separator);
	assert(end_pos != result.npos);
	result.remove_suffix(result.size() - end_pos);
	str.remove_prefix(end_pos + 1);
	return result;
}

Sources_state Sources_state::from_string(std::string_view str) {
	Sources_state retval;
	while (str.size()) {
		retval.sources.insert(std::pair{source_from_string(extract(str, ':')), extract(str, '\n')});
	}
	return retval;
}

Dpkg_Libraries::Dpkg_Libraries() {
	auto packages = get_output_from_command("dpkg", {"-l"});
	std::vector<std::string> command = {"-L"}; //TODO: Add xargs
	for (auto subrange : std::views::split(packages, std::string_view("\n"))) {
		std::string_view line{subrange};
		if (not line.starts_with("ii  ")) {
			continue;
		}
		line.remove_prefix(4);
		line.remove_suffix(line.size() - line.find(' '));
		command.emplace_back(line);
	}
	auto files = get_output_from_command("dpkg", std::move(command));
	for (auto subrange : std::views::split(files, std::string_view{"\n"})) {
		std::string_view lib{subrange};
		if (not(lib.ends_with(".so") or lib.ends_with(".a"))) {
			continue;
		}
		const auto slash_pos = lib.rfind('/');
		if (lib.subview(slash_pos + 1).starts_with("lib")) {
			libs += '\n';
			libs += lib;
		}
	}
}

void Dpkg_Libraries::assign_next(std::optional<std::filesystem::path> &next) {
	if (libs.empty()) {
		next = std::nullopt;
		return;
	}
	const auto nlpos = libs.rfind('\n');
	assert(nlpos != libs.npos);
	next = {libs.data() + nlpos + 1};
	libs.resize(nlpos);
}
