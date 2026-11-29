#include "generate.h"
#include "cast.h"
#include "command.h"
#include "format.h"
#include "iterable.h"
#include "libparser.h"
#include "profile.h"
#include "symbol_database.h"
#include "system.h"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <future>
#include <iostream>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <utility>

struct Locate_Libraries : Iterable {
	Locate_Libraries()
		: output{get_output_from_command("locate", {"-m0bser", "--regextype", "awk", "^lib.*\\.(so|a)$"})}
		, pos{0} {
		output.pop_back();
	}
	void assign_next(std::optional<std::filesystem::path> &next) {
		if (pos >= output.size()) {
			next = std::nullopt;
			return;
		}
		std::string_view line = output.data() + pos;
		assert(not line.empty());
#ifdef __linux__
		assert(line.front() == '/');
#endif
		next = line;
		pos += line.size() + 1;
	}
	std::string output;
	std::size_t pos;
};

void update(unsigned int jobs) {
	std::vector<std::filesystem::path> file_paths = Locate_Libraries{};
	update(file_paths, jobs);
}

void update(std::vector<std::filesystem::path> file_paths, unsigned int jobs) {
	std::atomic<std::size_t> handled_libs{0};
	std::atomic<std::size_t> skipped_libs{0};
	std::cout << "Collecting symbols from " << number(file_paths.size()) << " library candidates...\n" << std::endl;
	PROF << "to collect list of libraries";

	const auto &lib_paths = gcc_lib_paths();
	static auto print_status_update = [library_candidates = file_paths.size()](std::size_t lib_index) {
		if (lib_index == 0) {
			return;
		}
		static std::atomic<decltype(std::chrono::high_resolution_clock::now())> last_update = std::chrono::high_resolution_clock::now();
		constexpr auto update_rate = std::chrono::seconds{1};
		auto now = std::chrono::high_resolution_clock::now();
		if (now < last_update.load() + update_rate) {
			return;
		}
		static std::mutex m;
		std::size_t last_updated_lib_index;
		std::size_t updates;
		std::size_t libs_left;
		{
			std::lock_guard lg{m};
			if (now < last_update.load() + update_rate) {
				return;
			}
			last_update = last_update.load() + std::chrono::seconds{1};
			static std::array<std::size_t, 11> old_lib_indexes = {};
			libs_left = library_candidates - lib_index;
			std::shift_left(std::begin(old_lib_indexes), std::end(old_lib_indexes), 1);
			old_lib_indexes[std::size(old_lib_indexes) - 1] = lib_index;
			updates = std::size(old_lib_indexes) - 1;
			for (std::size_t i = 1; i < std::size(old_lib_indexes) - 1; i++) {
				if (old_lib_indexes[i]) {
					break;
				}
				updates--;
			}
			last_updated_lib_index = old_lib_indexes[std::size(old_lib_indexes) - 1 - updates];
		}
		const double percentage = Cast{lib_index} * 100. / library_candidates;
		std::print("\033[F\033[2K\033[G{:.2f}% ", percentage);
		double estimate = 1. / (Cast{lib_index} - last_updated_lib_index) * updates * 1. * libs_left;
		std::pair<int, char> conversions[] = {
			{0, 's'},
			{60, 'm'},
			{60, 'h'},
			{24, 'd'},
		};
		std::size_t conversion_index = 0;
		while (conversion_index + 1 < std::size(conversions)) {
			auto &next_conversion = conversions[conversion_index + 1];
			if (estimate > next_conversion.first) {
				estimate /= next_conversion.first;
				conversion_index++;
			} else {
				break;
			}
		}
		if (conversion_index == 0) {
			std::print("{:.0f}s", estimate);
		} else {
			std::print("{}{} {:.0f}{}", static_cast<int>(estimate), conversions[conversion_index].second,
					   std::fmod(estimate, 1) * conversions[conversion_index].first, conversions[conversion_index - 1].second);
		}
		std::cout << std::endl;
	};

	auto thread_handler = [&cfile_paths = std::as_const(file_paths), &handled_libs, library_candidates_count = file_paths.size(), &skipped_libs, &lib_paths] {
		Symbol_database::Writer symbol_map;
		for (std::size_t lib_index = handled_libs++; lib_index < std::size(cfile_paths); lib_index = handled_libs++) {
			print_status_update(lib_index);
			auto &lib_path = cfile_paths[lib_index];
			auto symbols = parse_lib(lib_path, false, lib_paths);
			if (symbols.empty()) {
				++skipped_libs;
				if (not lib_path.string().starts_with("/snap/") and not lib_path.string().starts_with("/home/") and
					std::filesystem::file_size(lib_path) > 100) {
					std::clog << "Empty lib: " << lib_path << '\n';
				}
				continue;
			}
			for (auto &symbol : symbols) {
				symbol_map.add(std::move(symbol.mangled_name), lib_index);
			}
		}
		return symbol_map;
	};

	std::vector<std::future<Symbol_database::Writer>> threads;
	std::generate_n(std::back_inserter(threads), jobs - 1, [&thread_handler] { return std::async(std::launch::async, thread_handler); });
	auto symbol_map = thread_handler();

	PROF << "to parse libraries";
	std::cerr << '\n';

	for (auto &thread : threads) {
		symbol_map.merge(thread.get());
	}

	//write results to disk
	std::cout << "\033[F\033[2K\033[GFound " << number(symbol_map.symbol_count()) << " symbols in " << number(handled_libs - skipped_libs)
			  << " libraries, writing database..." << std::endl;
	const auto stats = symbol_map.write(std::move(file_paths));

	std::cout << "Writing result to " << data_base_filepath << "..." << std::endl;
	std::cout << "Wrote " << number(stats.unique_symbols) << " unique symbols into " << bytes(stats.symbols_db_size) << " of database with an index of "
			  << bytes(stats.symbols_index_size) << "\n";
	std::cout << "Wrote " << number(handled_libs) << " libraries into " << bytes(stats.libs_db_size) << " of database with an index of "
			  << bytes(stats.libs_index_size) << "\n";
}

void update_dpkg() {
	const auto current_install_status = get_install_status();
	const std::string &current_dpkg_install_status = current_install_status.of(Source::dpkg);
	if (current_dpkg_install_status.empty()) {
		//return update(Dpkg_Packages{} | libraries_of_package);
		//return update(Libraries_Of_Packages{.dpkg_packages = Dpkg_Packages{}});
		return;
	}
	Symbol_database::Reader reader;
	const auto &old_dpkg_install_status = reader.get_sources_state().of(Source::dpkg);
	if (current_dpkg_install_status == old_dpkg_install_status) {
		return;
	}

	std::set<std::string> libs;
	for (auto &&[package, timestamp] : Recently_Changed_Dpkg_Packages{}) {
		if (timestamp < old_dpkg_install_status) {
			break;
		}
		libs.insert(std::string{package});
	}

	//Symbol_database::Writer writer;

	//for (auto &[symbol, lib] : reader.symbol_libs("")) {
	//}
}
