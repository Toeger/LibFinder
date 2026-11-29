#pragma once

#include <string_view>

namespace detail::type_name {
	template <typename T>
	consteval std::string_view type_description() {
		return
#ifdef _MSC_VER
			__FUNCSIG__
#else
			__PRETTY_FUNCTION__
#endif
			;
	}

	constexpr std::size_t prefix = type_description<int>().find("int");
	constexpr std::size_t suffix = type_description<int>().size() - prefix - 3;
} // namespace detail::type_name

template <typename T>
constexpr std::string_view type_name = detail::type_name::type_description<T>().subview(
	detail::type_name::prefix, detail::type_name::type_description<T>().size() - detail::type_name::prefix - detail::type_name::suffix);
