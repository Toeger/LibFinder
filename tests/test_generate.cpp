#include "generate.h"
#include "system.h"

#include <catch2/catch_all.hpp>
#include <iostream>

TEST_CASE("Convert packages to files", "generate") {
	for (auto &&package : Limit{.limit = 10, .elements = Recently_Changed_Dpkg_Packages{}}) {
		std::cout << package.package_name << std::endl;
	}
}
