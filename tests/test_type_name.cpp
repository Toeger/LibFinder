#include "type_name.h"

#include <catch2/catch_all.hpp>
#include <string>

namespace test {
	struct Test_Type_Name;
}

TEST_CASE("Check a bunch of known types", "type_name") {
	INFO("Prefix: " << detail::type_name::prefix << "\nSuffix: " << detail::type_name::suffix);
	{
		INFO(detail::type_name::type_description<int>());
		CHECK(type_name<int> == "int");
	}
	{
		INFO(detail::type_name::type_description<double>());
		CHECK(type_name<double> == "double");
	}
	{
		INFO(detail::type_name::type_description<std::string>());
		CHECK(type_name<test::Test_Type_Name> == "test::Test_Type_Name");
	}
}
