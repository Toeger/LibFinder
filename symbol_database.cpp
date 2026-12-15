#include "symbol_database.h"
#include "cast.h"
#include "command.h"
#include "profile.h"
#include "system.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#ifdef __linux__
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#if __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#else
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-variable"
#endif

namespace {
	namespace { //exposition only, not part of the file

		constexpr auto variable = not 0;   //indicates variable value
		using Lib_Index_Type = unsigned;   //an index type with variable byte size sizeof_Lib_Index_Type
		using File_Offset = std::uint32_t; //4 byte file offset type, offset from start of database file
	} // namespace

	namespace For::documentation::of::file::format::only {
		char magic_number[12] = "LibFinderV1"; //if it doesn't match file content, this documentation does not apply, exactly 12 bytes, null-terminated

		char install_status[variable] = {variable}; //the "state" of the system when the database was created, used to determine update needs, null-terminated

		const std::uint32_t symbol_count = variable; //number of demangled symbols

		std::uint8_t sizeof_Lib_Index = variable; //number of bytes of Lib_Index_Type, not necessarily a power of 2

		File_Offset mangled_symbol_indexes[symbol_count + 1]; //offsets to sorted mangled symbols in mangled_symbol_db, extra entry for end of mangled_symbol_db

		File_Offset lib_indexes[variable] = {variable}; //offsets of lib indexes

		struct {
			char mangled_symbol[variable]; //null-terminated
			Lib_Index_Type libs[variable]; //index to lib_indexes that provide symbol. The end of libs is the offset of the next symbol
		} mangled_symbol_db[symbol_count]; //indexed by mangled_symbol_indexes

		char lib_db[variable]; //unsorted list of library paths, null-terminated
	} // namespace For::documentation::of::file::format::only
} // namespace

#if __GNUC__
#pragma GCC diagnostic pop
#else
#pragma clang diagnostic pop
#endif

const std::filesystem::path data_base_path = [] {
	auto username = get_output_from_command("whoami", {});
	username.pop_back(); //remove newline
	return "/home/" + username + "/.libfinder";
}();

//TODO: find a way to share the files between users
const std::filesystem::path data_base_filepath = data_base_path / "database";

struct Extractor {
	template <std::unsigned_integral T>
	operator T() {
		return static_cast<T>(extract_number(sizeof(T)));
	}

	[[nodiscard]] std::uint64_t extract_number(std::size_t size) {
		assume(sizeof(std::uint64_t) >= size);
		assume(data.size() >= size);
		std::uint64_t retval{};
		for (std::size_t i = 0; i < size; i++) {
			retval |= (static_cast<std::uint8_t>(data.front()) + 0u) << (8 * i);
			data.remove_prefix(1);
		}
		return retval;
	}

	operator std::string_view() {
		std::string_view result{reinterpret_cast<const char *>(&data.front()), data.size()};
		const auto end_pos = result.find('\0');
		assume(end_pos != result.npos);
		result.remove_suffix(result.size() - end_pos);
		data.remove_prefix(end_pos + 1);
		return result;
	}

	operator std::filesystem::path() {
		return std::string_view{*this};
	}

	[[nodiscard]] Extractor operator[](std::size_t start) {
		assume(start <= data.size());
		data.remove_prefix(start);
		return {data};
	}

	[[nodiscard]] Extractor operator[](std::size_t start, std::size_t end) {
		assume(start <= end and end <= data.size());
		const auto result = data.substr(start, end - start);
		data.remove_prefix(end);
		return {result};
	}

	static void assume(bool condition) {
		if (not condition) {
			throw std::out_of_range{"Extractor failed extracting data, invalid input"};
		}
	}

	std::basic_string_view<std::byte> data;
};

template <>
[[nodiscard]] Extractor::operator bool() {
	return not data.empty();
}

template <class T>
static void leak(T &t) {
	alignas(T) char buffer[sizeof t];
	new (buffer) T(std::move(t));
}

static constexpr auto &magic_number = "LibFinderV1";

struct Symbol_database::Reader::Symbol_Db_Iterator {
	using value_type = std::string_view;
	using difference_type = std::ptrdiff_t;

	std::string_view operator*() const {
		return Extractor{reader->data}[offset()];
	}
	Symbol_Db_Iterator &operator++() {
		++index;
		return *this;
	}
	Symbol_Db_Iterator &operator--() {
		--index;
		return *this;
	}
	Symbol_Db_Iterator operator++(int) {
		return {.index = index++, .reader = reader};
	}
	Symbol_Db_Iterator operator--(int) {
		return {.index = index--, .reader = reader};
	}
	Symbol_Db_Iterator operator+(std::size_t offset) const {
		return {.index = index + offset, .reader = reader};
	}
	Symbol_Db_Iterator operator-(std::size_t offset) const {
		return {.index = index - offset, .reader = reader};
	}
	difference_type operator-(const Symbol_Db_Iterator &other) const {
		return Cast<difference_type>(index) - Cast<difference_type>(other.index);
	}
	Symbol_Db_Iterator &operator+=(std::size_t offset) {
		index += offset;
		return *this;
	}
	Symbol_Db_Iterator &operator-=(std::size_t offset) {
		index -= offset;
		return *this;
	}
	auto operator<=>(const Symbol_Db_Iterator &) const = default;
	File_Offset offset() const {
		return Extractor{reader->mangled_symbol_indexes}[index * sizeof(File_Offset)];
	}

	std::size_t index;
	const Symbol_database::Reader *reader;
};

struct Symbol_database::Reader::Libraries_View_Of_Symbol : Iterable {
	Libraries_View_Of_Symbol(Symbol_database::Reader &reader, std::string_view symbol)
		: Libraries_View_Of_Symbol{reader, symbol, std::lower_bound(reader.begin(), reader.end(), symbol)} {}
	Libraries_View_Of_Symbol(Symbol_database::Reader &reader, std::string_view symbol, Symbol_database::Reader::Symbol_Db_Iterator it)
		: sizeof_Lib_Index{reader.sizeof_Lib_Index}
		, lib_indexes{reader.lib_indexes}
		, data{reader.data} {
		if (it == reader.end()) { //symbol not found
			return;
		}
		ext = Extractor{reader.data}[it.offset(), (++it).offset()];
		std::string_view symbol_name = ext;
		if (symbol != symbol_name) {
			ext = Extractor{};
		}
	}

	void assign_next(std::optional<std::string_view> &next) {
		if (ext) {
			std::uint64_t lib_index = ext.extract_number(sizeof_Lib_Index);
			File_Offset lib_offset = Extractor{lib_indexes}[lib_index * sizeof(File_Offset)];
			next = Extractor{data}[lib_offset];
			return;
		}
		next = std::nullopt;
	}

	std::uint8_t sizeof_Lib_Index;
	std::basic_string_view<std::byte> lib_indexes;
	std::basic_string_view<std::byte> data;
	Extractor ext;
};

struct Symbol_database::Reader::Libraries_Of_Symbol_Impl : Libraries_View_Of_Symbol {
	using Libraries_View_Of_Symbol::Libraries_View_Of_Symbol;
	void assign_next(std::optional<std::filesystem::path> &next) {
		if (auto result = get_next<Libraries_View_Of_Symbol &>()) {
			next = {*result};
		} else {
			next = std::nullopt;
		}
	}
};

struct Symbol_database::Reader::Libraries_View_Of_Prefix : Iterable {
	Libraries_View_Of_Prefix(Symbol_database::Reader &reader_ref, std::string_view prefix_)
		: reader{&reader_ref}
		, prefix{prefix_}
		, iterator{std::lower_bound(reader_ref.begin(), reader_ref.end(), prefix)}
		, lib_state{reader_ref, prefix, iterator}
		, symbol{*iterator} {}

	void assign_next(std::optional<std::pair<std::string_view /*symbol*/, std::string_view /*library*/>> &next) {
		{
			if (std::optional<std::string_view> opt_path = lib_state.get_next()) {
				next = {symbol, *opt_path};
				return;
			}
			++iterator;
			if (iterator == reader->end()) {
				next = std::nullopt;
				return;
			}
			symbol = *iterator;
			if (not symbol.starts_with(prefix)) {
				next = std::nullopt;
				return;
			}
			lib_state = {*reader, symbol, iterator};
		}
		return assign_next(next);
	}

	void next_symbol() {
		++iterator;
	}

	Symbol_database::Reader *reader;
	std::string_view prefix;
	Symbol_database::Reader::Symbol_Db_Iterator iterator;
	Symbol_database::Reader::Libraries_View_Of_Symbol lib_state;
	std::string_view symbol;
};

struct Symbol_database::Reader::Libraries_Of_Prefix_Impl : Libraries_View_Of_Prefix {
	using Libraries_View_Of_Prefix::Libraries_View_Of_Prefix;

	void assign_next(std::optional<std::pair<std::string_view /*symbol*/, std::filesystem::path>> &next) {
		if (auto result = get_next<Libraries_View_Of_Prefix &>()) {
			next = {result->first, result->second};
		} else {
			next = std::nullopt;
		}
	}
};

void Symbol_database::Writer::add(std::string_view mangled_symbol, std::size_t lib_id) {
	mangled_data.front().push_back({mangled_symbol, lib_id});
}

struct File_Writer {
	using Pos_Type = long; //should be std::ostream::pos_type, but that one causes conversion issues

	File_Writer &operator<<(std::string_view sv) {
		os.write(sv.data(), Cast{sv.size()});
		return *this;
	}

	File_Writer &operator<<(char c) {
		os << c;
		return *this;
	}

	File_Writer &operator<<(std::unsigned_integral auto n)
		requires(not std::is_same_v<decltype(n), bool>)
	{
		write_dynamic(n, sizeof(n));
		return *this;
	}

	template <class T>
	File_Writer &operator<<(std::vector<T> v) {
		os.write(reinterpret_cast<const char *>(v.data()), Cast{std::size(v)} * sizeof(v.front()));
		return *this;
	}

	File_Writer &operator<<(const std::filesystem::path &path) {
		return *this << std::string_view{path.native()};
	}

	File_Writer &operator<<(const std::string &s) {
		return *this << std::string_view{s};
	}

	template <std::size_t size>
	File_Writer &operator<<(const char (&s)[size]) {
		return *this << std::string_view{s, size};
	}

	void write_dynamic(std::size_t value, std::size_t size) {
		os.write(reinterpret_cast<const char *>(&value), Cast{size});
	}

	Cast<Pos_Type> pos() const {
		return +os.tellp();
	}

	void operator+=(Pos_Type pos) {
		os.seekp(pos, std::ios_base::cur);
	}

	void operator=(Pos_Type pos) {
		os.seekp(pos, std::ios_base::beg);
	}

	operator Pos_Type() const {
		return os.tellp();
	}

	std::ostream &os;
};

static std::uint8_t bytes_required_for(std::size_t n) {
	std::uint8_t retval{};
	for (; n; n /= 256) {
		retval++;
	}
	return retval;
}

Symbol_database::Write_stats Symbol_database::Writer::write(const std::vector<std::filesystem::path> &libraries, std::filesystem::path output_file) {
	Symbol_database::Write_stats stats;
	const std::uint8_t sizeof_Lib_Index = bytes_required_for(libraries.size());

	std::map<std::string_view /*mangled_symbol*/, std::string /*libs*/> mangled_symbol_db;

	for (const auto &list : mangled_data) {
		for (auto &[symbol, lib] : list) {
			mangled_symbol_db[symbol].append(std::string_view{reinterpret_cast<const char *>(&lib), sizeof_Lib_Index});
		}
	}

	PROF << "to sort through symbols";

	stats.unique_symbols = mangled_symbol_db.size();

	std::ofstream file{output_file, std::ios_base::out | std::ios_base::binary};
	File_Writer writer{file};

	writer << magic_number;

	writer << get_install_status().to_string() << '\0';

	std::uint32_t symbol_count = Cast{mangled_symbol_db.size()};
	writer << symbol_count;

	writer << sizeof_Lib_Index;

	//seek past mangled_symbol_indexes, fill out later
	const long mangled_symbol_indexes_start = writer.pos();
	writer += Cast{sizeof(File_Offset)} * (symbol_count + 1) //mangled_symbol_indexes
			  + sizeof(File_Offset) * libraries.size();		 //lib_indexes

	//mangled_symbol_db
	const std::size_t mangled_symbol_db_start_pos = writer.pos();
	std::vector<File_Offset> mangled_symbol_indexes;
	mangled_symbol_indexes.reserve(symbol_count + 1);
	for (const auto &[symbol, libindexes] : mangled_symbol_db) {
		mangled_symbol_indexes.push_back(writer.pos());
		writer << symbol << '\0' << libindexes;
	}
	mangled_symbol_indexes.push_back(writer.pos());
	assert(mangled_symbol_indexes.size() == symbol_count + 1);
	const std::size_t mangled_symbol_db_end_pos = writer.pos();
	stats.symbols_db_size = mangled_symbol_db_end_pos - mangled_symbol_db_start_pos;

	//lib_db
	const std::size_t libs_db_start_pos = writer.pos();
	std::vector<File_Offset> lib_indexes;
	lib_indexes.reserve(libraries.size());
	for (auto &lib : libraries) {
		lib_indexes.push_back(writer.pos());
		writer << lib << '\0';
	}
	const std::size_t libs_db_end_pos = writer.pos();
	stats.libs_db_size = libs_db_end_pos - libs_db_start_pos;

	//end of file, now rewind to fill indexes
	writer = mangled_symbol_indexes_start;

	//mangled_symbol_indexes
	writer << mangled_symbol_indexes;
	stats.symbols_index_size = writer.pos() - mangled_symbol_indexes_start;

	//lib_indexes
	const std::size_t lib_indexes_start_pos = writer.pos();
	writer << lib_indexes;
	stats.libs_index_size = writer.pos() - lib_indexes_start_pos;

	PROF << "to write results to disk";

	leak(mangled_symbol_indexes);
	leak(mangled_data);
	leak(mangled_symbol_db);

	return stats;
}

std::pair<Symbol_database::Writer, std::vector<std::filesystem::path>>
Symbol_database::Writer::from_reader(std::unordered_set<std::string_view> exclusions, [[maybe_unused]] int jobs, Symbol_database::Reader &reader) {
	//if (true or jobs == 1) {
	Writer writer;
	struct Numberer {
		std::size_t operator[](std::string_view str) {
			auto [it, inserted] = indexes.insert({str, values.size()});
			if (inserted) {
				values.emplace_back(str);
			}
			return it->second;
		}

		std::unordered_map<std::string_view, std::size_t> indexes;
		std::vector<std::filesystem::path> values;
	} numberer;
	std::unordered_set<const char *> non_existent_libs;
	std::unordered_set<const char *> existent_libs;
	for (auto &&[symbol, lib] : Symbol_database::Reader::Libraries_View_Of_Prefix{reader, ""}) {
		if (non_existent_libs.contains(lib.data()) or exclusions.contains(lib)) {
			continue;
		}
		if (not existent_libs.contains(lib.data())) {
			if (std::filesystem::exists(lib)) {
				existent_libs.insert(lib.data());
			} else {
				non_existent_libs.insert(lib.data());
				std::cout << "Removed lib: " << lib << '\n';
				continue;
			}
		}
		const auto lib_number = numberer[lib];
		if (auto &entries = writer.mangled_data.back(); not entries.empty()) {
			if (const auto &last_entry = entries.back(); last_entry.first == symbol and last_entry.second == lib_number) {
				std::cout << "Duplicate entry " << symbol << " of lib " << lib << " found\n";
				continue;
			}
		}
		writer.add(symbol, lib_number);
	}
	return {writer, std::move(numberer.values)};
	//}
#if 0

	Writer writer;
	auto [libraries, index_lookup] = reader.get_libs(exclusions);
	//PROF << "to get libs";

	for (auto &&[symbol, lib] : Symbol_database::Reader::Libraries_View_Of_Prefix{reader, ""}) {
		if (auto it = index_lookup.find(lib.data()); it != std::end(index_lookup)) {
			writer.add(symbol, it->second);
		}
	}
	//PROF << "to get symbols";
	return {writer, std::move(libraries)};
#endif
}

void Symbol_database::Writer::merge(Writer &&other) {
	for (auto &d : other.mangled_data) {
		mangled_data.push_back(std::move(d));
	}
	other.mangled_data.push_back({});
}

std::size_t Symbol_database::Writer::symbol_count() const {
	std::size_t size{};
	for (auto &d : mangled_data) {
		size += d.size();
	}
	return size;
}

Symbol_database::Reader::Reader(const std::filesystem::path &path) {
	constexpr bool linux =
#ifdef __linux__
		true
#else
		false
#endif
		;
	//TODO: Implement Windows memory mapped file
	if (linux) {
		const int file = open(path.c_str(), O_RDONLY);
		if (file == -1) {
			throw std::runtime_error{std::format("Errno {}: Failed opening file {}", errno, path)};
		}
		struct Close {
			~Close() {
				close(file);
			}
			int file;
		} const _{file};
		const auto seek_result = lseek(file, 0, SEEK_END);
		if (seek_result == -1) {
			throw std::runtime_error{std::format("Errno {}: Failed seeking file {}", errno, path)};
		}
		const std::size_t data_size = Cast{seek_result};
		data = {static_cast<const std::byte *>(mmap(nullptr, data_size, PROT_READ, MAP_PRIVATE, file, 0)), data_size};
		if (data.data() == MAP_FAILED) {
			throw std::runtime_error{std::format("Errno {}: Failed memory-mapping {}", errno, path)};
		}
	} else {
		constexpr std::size_t read_size = 4096;
		auto stream = std::ifstream(path);
		stream.exceptions(std::ios_base::badbit);

		if (not stream) {
			throw std::ios_base::failure(std::format("Failed opening file {}", path));
		}

		auto buf = std::basic_string<std::byte>{};
		buf.resize(read_size);
		std::basic_string<std::byte> backing_memory;
		while (stream.read(reinterpret_cast<char *>(buf.data()), read_size)) {
			backing_memory.append(buf, 0, Cast{stream.gcount()});
		}
		backing_memory.append(buf, 0, Cast{stream.gcount()});
		data = backing_memory;
		make_persistent();
	}

	Extractor ext{data};

	if (std::string_view{ext[0, sizeof magic_number]} != magic_number) {
		throw std::runtime_error{std::format("{} is not a valid symbol database, magic number mismatch", path.c_str())};
	}

	status = Sources_state::from_string(ext);

	symbol_count = ext;

	sizeof_Lib_Index = ext;

	mangled_symbol_indexes = ext[0, sizeof(File_Offset) * (symbol_count + 1)].data;

	lib_indexes = ext.data;
}

Symbol_database::Reader::Reader(Reader &&other) {
	swap(*this, other);
}

Symbol_database::Reader &Symbol_database::Reader::operator=(Reader &&other) {
	swap(*this, other);
	return *this;
}

Symbol_database::Reader::~Reader() {
#ifdef __linux__
	if (data.size() and not backing) {
		munmap(const_cast<std::byte *>(data.data()), data.size());
	}
#endif
}

void Symbol_database::Reader::make_persistent() {
	if (backing or data.empty()) {
		return;
	}
	backing.reset(new std::byte[data.size()]);
	std::copy(std::begin(data), std::end(data), backing.get());
#ifdef __linux__
	munmap(const_cast<std::byte *>(data.data()), data.size());
#endif
	data = {backing.get(), data.size()};
}

const Sources_state &Symbol_database::Reader::get_sources_state() {
	return status;
}

Symbol_database::Reader::Libraries_Of_Symbol_Iterable Symbol_database::Reader::libs(std::string_view symbol) {
	return {{*this, symbol}};
}

Symbol_database::Reader::Symbols_Libraries_Of_Prefix_Iterable Symbol_database::Reader::symbol_libs(std::string_view symbol_prefix) {
	return {{*this, symbol_prefix}};
}

Symbol_database::Reader::Symbol_Db_Iterator Symbol_database::Reader::begin() const {
	return {.index = 0, .reader = this};
}

Symbol_database::Reader::Symbol_Db_Iterator Symbol_database::Reader::end() const {
	return {.index = symbol_count, .reader = this};
}

void Symbol_database::swap(Symbol_database::Reader &lhs, Symbol_database::Reader &rhs) {
	swap(std::tie(lhs.data, lhs.symbol_count, lhs.sizeof_Lib_Index, lhs.mangled_symbol_indexes, lhs.lib_indexes, lhs.status, lhs.backing),
		 std::tie(rhs.data, rhs.symbol_count, rhs.sizeof_Lib_Index, rhs.mangled_symbol_indexes, rhs.lib_indexes, rhs.status, rhs.backing));
}

std::string_view Symbol_database::Reader::get_symbol(std::size_t index) const {
	File_Offset offset = Extractor{mangled_symbol_indexes}[index * sizeof(File_Offset)];
	return Extractor{data}[offset];
}

void Symbol_database::Reader::Libraries_Of_Symbol_Iterable::assign_next(std::optional<std::filesystem::path> &next) {
	(+*this).assign_next(next);
}

void Symbol_database::Reader::Symbols_Libraries_Of_Prefix_Iterable::assign_next(std::optional<std::pair<std::string_view, std::filesystem::path>> &next) {
	(+*this).assign_next(next);
}

#include "bimpl.impl"

template struct Bimpl<Symbol_database::Reader::Libraries_Of_Symbol_Impl, Symbol_database::Reader::libraries_of_symbol_pimpl_info, Symbol_database::Reader &,
					  std::string_view>;

template struct Bimpl<Symbol_database::Reader::Libraries_Of_Prefix_Impl, Symbol_database::Reader::libraries_of_prefix_pimpl_info, Symbol_database::Reader &,
					  std::string_view>;
