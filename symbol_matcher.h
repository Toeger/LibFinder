#pragma once

#include "libparser.h"
#include "symbol_database.h"

#include <map>
#include <stdexcept>

struct Symbol_matcher {
	Symbol_matcher(const std::filesystem::path &data_base);

	struct Type_and_origin_index {
		Symbol_type type;
		std::size_t origin_index;
	};

	void add(Symbol<> symbol, const std::filesystem::path &origin);

	struct Unresolved_result : std::runtime_error {
		struct Unresolved_result_aggregate {
			Symbol<> symbol;
			std::filesystem::path compiled_file;
			std::filesystem::path source_file;
			const std::filesystem::path &compile_commands_json_path;
		};
		Unresolved_result(Unresolved_result_aggregate &&unresolved);

		Symbol<> symbol;
		std::filesystem::path source_file;
		std::filesystem::path compiled_file;
	};

	struct Duplicate_symbol_error : std::runtime_error {
		struct Duplicate_symbol_error_aggregate {
			Symbol<> symbol;
			std::filesystem::path lib1, lib2;
			const std::filesystem::path &compile_commands_json_path;
		};

		Duplicate_symbol_error(Duplicate_symbol_error_aggregate dsea, std::map<std::filesystem::path, std::filesystem::path> &compiled_to_source_file);
		Symbol<> symbol;
		std::filesystem::path lib1, lib2;
	};

	void load_compile_commands_json(const std::filesystem::path &file_path);

	std::string resolve_to_command();

	void add_lib(const std::filesystem::path &lib, const std::vector<std::filesystem::path> &lib_paths);

	bool is_resolved() const;

	std::size_t origin_index(const std::filesystem::path &origin);

	std::map<std::string /*symbol*/, Type_and_origin_index> defined, undefined;
	std::vector<std::filesystem::path /*libs*/> origins;
	Symbol_database::Reader db;
	std::map<std::filesystem::path /*input file*/, std::vector<std::filesystem::path> /*priorities*/> path_priorities;
	std::filesystem::path compile_commands_json_path;
	std::map<std::filesystem::path /*compiled_file*/, std::filesystem::path /*source_file*/> compiled_to_source_file;
};
