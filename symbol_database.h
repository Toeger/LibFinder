#pragma once

#include "bimpl.h"
#include "iterable.h"
#include "system.h"

#include <filesystem>
#include <string_view>
#include <unordered_set>
#include <vector>

extern const std::filesystem::path data_base_filepath;

namespace Symbol_database {
	struct Write_stats {
		std::size_t unique_symbols;
		std::size_t symbols_db_size;
		std::size_t libs_db_size;
		std::size_t symbols_index_size;
		std::size_t libs_index_size;
	};

	struct Reader;

	struct Writer {
		static std::pair<Writer, std::vector<std::filesystem::path>> from_reader(std::unordered_set<std::string_view> exclusions, int jobs, Reader &reader);
		void add(std::string_view mangled_symbol, std::size_t lib_id);
		Write_stats write(const std::vector<std::filesystem::path> &libraries, std::filesystem::path output_file = data_base_filepath);
		void merge(Writer &&other);
		std::size_t symbol_count() const;

		private:
		std::vector<std::vector<std::pair<std::string_view /*mangled_symbol*/, std::size_t /*libindex*/>>> mangled_data{{}};
	};

	void swap(Reader &lhs, Reader &rhs);
	struct Reader {
		private:
		struct Libraries_Of_Symbol_Iterable;
		struct Symbols_Libraries_Of_Prefix_Iterable;

		public:
		Reader(const std::filesystem::path &path = data_base_filepath);
		Reader(Reader &&);
		Reader &operator=(Reader &&);
		~Reader();

		void make_persistent();

		Libraries_Of_Symbol_Iterable libs(std::string_view symbol);
		Symbols_Libraries_Of_Prefix_Iterable symbol_libs(std::string_view symbol_prefix);

		const Sources_state &get_sources_state();

		private:
		struct Symbol_Db_Iterator;
		friend void swap(Reader &lhs, Reader &rhs);
		std::string_view get_symbol(std::size_t index) const;
		Symbol_Db_Iterator begin() const;
		Symbol_Db_Iterator end() const;

		std::basic_string_view<std::byte> data;
		std::uint32_t symbol_count{};
		std::uint8_t sizeof_Lib_Index{};
		std::basic_string_view<std::byte> mangled_symbol_indexes;
		std::basic_string_view<std::byte> lib_indexes;
		Sources_state status{};
		std::unique_ptr<std::byte[]> backing;

		struct Libraries_Of_Symbol_Impl;
		friend Libraries_Of_Symbol_Impl;
		static constexpr Bimpl_Info libraries_of_symbol_pimpl_info{.size = 56, .nothrow_copyable = true, .wasteless = true};
		struct Libraries_Of_Symbol_Iterable : Bimpl<Libraries_Of_Symbol_Impl, libraries_of_symbol_pimpl_info, Symbol_database::Reader &, std::string_view>,
											  Iterable {
			void assign_next(std::optional<std::filesystem::path> &next);
		};

		struct Libraries_Of_Prefix_Impl;
		friend Libraries_Of_Prefix_Impl;
		static constexpr Bimpl_Info libraries_of_prefix_pimpl_info{.size = 112, .nothrow_copyable = true, .wasteless = true};
		struct Symbols_Libraries_Of_Prefix_Iterable
			: Bimpl<Libraries_Of_Prefix_Impl, libraries_of_prefix_pimpl_info, Symbol_database::Reader &, std::string_view>,
			  Iterable {
			void assign_next(std::optional<std::pair<std::string_view /*symbol*/, std::filesystem::path>> &next);
		};
		struct Libraries_View_Of_Prefix;
		struct Libraries_View_Of_Symbol;
		friend Writer;
	};
}; // namespace Symbol_database

extern template struct Bimpl<Symbol_database::Reader::Libraries_Of_Symbol_Impl, Symbol_database::Reader::libraries_of_symbol_pimpl_info,
							 Symbol_database::Reader &, std::string_view>;

extern template struct Bimpl<Symbol_database::Reader::Libraries_Of_Prefix_Impl, Symbol_database::Reader::libraries_of_prefix_pimpl_info,
							 Symbol_database::Reader &, std::string_view>;
