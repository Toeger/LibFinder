#include "main.h"
#include "cast.h"
#include "color.h"
#include "format.h"
#include "generate.h"
#include "iterable.h"
#include "libparser.h"
#include "profile.h"
#include "symbol_database.h"
#include "symbol_matcher.h"
#include "system.h"

#include <boost/program_options.hpp>
#include <format>
#include <iostream>
#include <print>
#include <ranges>
#include <thread>

static void handle_linkcommand(std::span<std::filesystem::path> files) {
	for (auto &file : files) {
		file = std::filesystem::current_path() / file;
		if (not std::filesystem::exists(file)) {
			throw std::runtime_error{std::format("Error: file not found: {}", file.string())};
		}
	}

	Symbol_matcher symbol_matcher{data_base_filepath};
	symbol_matcher.load_compile_commands_json("/home/toeger/Projects/LibFinder/test/compile_commands.json");
	for (auto &file : files) {
		for (auto &symbol : parse_lib(file, true, {})) { //TODO: Pass proper library dirs
			if (symbol.mangled_name != "_GLOBAL_OFFSET_TABLE_") {
				symbol_matcher.add(symbol, file);
			}
		}
	}
	std::println("{} defined and {} undefined symbols found before linking", symbol_matcher.defined.size(), symbol_matcher.undefined.size());
	auto result = symbol_matcher.resolve_to_command();
	std::println("{}", result);
}

int main(int argc, char *argv[]) try {
	boost::program_options::options_description options(
		std::format("libfinder finds the libraries that define a given symbol.\nRun {} to make sure all libs are locatable, create an index with "
					"{} (once every time your libs change) and look up a symbol with {} to get a list of libraries that define [symbol].\nParameters",
					Color::command("sudo updatedb"), Color::command("libfinder -u"), Color::command("libfinder -s [symbol]")));
	int jobs = 0;
	const int hardware_concurrency = Cast{std::thread::hardware_concurrency()};
	const auto update_description =
		"update lookup table (must be done before first use) with given number of threads (default=" + std::to_string(hardware_concurrency) + ")";
	options.add_options()																										  //
		("help,h", "print this")																								  //
		("test,t", "test")																										  //
		("rmdb", "Deletes libfinder's database")																				  //
		("profile,p", "Print timing measurements")																				  //
		("update,u", boost::program_options::value<int>(&jobs)->implicit_value(hardware_concurrency), update_description.c_str()) //
		("symbol,s", boost::program_options::value<std::string>(), "the symbol to look up")										  //
		("linkcommand,c", boost::program_options::value<std::vector<std::string>>(), "the files to link")						  //
		("color", boost::program_options::value<std::string>(),
		 std::format("Allowed values are {}, {} or {} (default)", Color::command("yes"), Color::command("no"), Color::command("terminal")).c_str()) //
		;
	//("output-format,of", boost::program_options::value<std::string>()->default_value("symbol-list"), "Define the output format. Options are \tlist - pr");
	boost::program_options::variables_map program_args;
	try {
		boost::program_options::store(boost::program_options::parse_command_line(argc, argv, options), program_args);
	} catch (const boost::program_options::error &e) {
		std::cout << "error: " << e.what() << '\n' << "run '" << argv[0] << " --help' for details\n";
		return -1;
	}
	boost::program_options::notify(program_args);
	if (program_args.contains("color")) {
		const auto &color = program_args["color"].as<std::string>();
		if (color == "yes") {
			Color::suppress = false;
		} else if (color == "no") {
			Color::suppress = true;
		} else if (color == "terminal") {
			Color::suppress = isatty(STDOUT_FILENO);
		} else {
			std::cerr << "Invalid " << Color::command("color") << " argument " << Color::command(color) << ". Allowed values are " << Color::command("yes")
					  << ", " << Color::command("no") << " and " << Color::command("terminal") << " (default)\n";
			return -1;
		}
	}
	if (program_args.contains("test")) {
		update_dpkg();
		return 0;
	}
	if (program_args.contains("rmdb")) {
		if (not std::filesystem::remove(data_base_filepath)) {
			std::cerr << "Failed deleting " << data_base_filepath << '\n';
		}
	}
	if (program_args.contains("profile")) {
		profile::target = &std::cerr;
	}
	if (program_args.contains("help")) {
		std::cout << options;
	}
	if (program_args.contains("update")) {
		if (jobs < 1) {
			std::cerr << "jobs must be at least 1\n";
			return -1;
		}
		update(Cast{jobs});
	}
	if (program_args.contains("symbol")) {
		const auto &prefix = program_args["symbol"].as<std::string>();
		std::cout << "All symbols that have the prefix \"" << prefix << "\" and their libraries:\n";
		Symbol_database::Reader reader{data_base_filepath};
		std::map<std::string_view, std::vector<std::filesystem::path>> symbols_libs;
		for (auto &&[symbol, lib] : reader.symbol_libs(prefix)) {
			symbols_libs[symbol].push_back(lib);
		}
		for (auto &&[symbol, libs] : symbols_libs) {
			std::cout << symbol << '\n';
			std::sort(std::begin(libs), std::end(libs));
			libs.erase(std::unique(std::begin(libs), std::end(libs)), std::end(libs));
			for (std::size_t i = 0; i < std::size(libs); i++) {
				std::cout << '\t' << diff_highlight(libs[std::min(i, i - 1)].string(), libs[i].string(), libs[std::min(i + 1, std::size(libs) - 1)].string())
						  << '\n';
			}
		}
		return 0; //avoid double newline at end of output
	}
	if (program_args.contains("linkcommand")) {
		std::vector<std::filesystem::path> files;
		files.resize(Cast{argc} - 2);
		for (int i = 2; i < argc; i++) {
			files.at(Cast{i} - 2) = argv[i];
		}
		handle_linkcommand(files);
		return 0;
	}
	std::cout << '\n';
} catch (std::runtime_error &error) {
	std::println(stderr, "{}", error.what());
}
