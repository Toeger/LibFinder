#pragma once

#include <chrono>
#include <iostream>

namespace profile {
	inline auto now = std::chrono::high_resolution_clock::now();
	inline std::ostream *profile_target = nullptr;
	inline std::ostream *verbose_target = nullptr;
} // namespace profile

template <std::ostream *&target>
struct Endler {
	const Endler &operator<<(const auto &thing) const {
		if (target) {
			(*target) << ' ' << thing;
		}
		return *this;
	}
	~Endler() {
		if (target) {
			(*target) << std::endl;
		}
	}
};

#define PROF                                                                                                                                                   \
	(                                                                                                                                                          \
		[] {                                                                                                                                                   \
			if (profile::profile_target == nullptr) {                                                                                                          \
				return;                                                                                                                                        \
			}                                                                                                                                                  \
			auto PROFILE_n = std::chrono::high_resolution_clock::now();                                                                                        \
			std::string_view PROFILE_file = __FILE__;                                                                                                          \
			auto PROFILE_pos = PROFILE_file.rfind('/');                                                                                                        \
			if (PROFILE_pos != PROFILE_file.npos) {                                                                                                            \
				PROFILE_file.remove_prefix(PROFILE_pos + 1);                                                                                                   \
			}                                                                                                                                                  \
			(*profile::profile_target) << PROFILE_file << ':' << __LINE__ << ": "                                                                              \
									   << static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(PROFILE_n - profile::now).count()) / 1000. \
									   << "s";                                                                                                                 \
			profile::now = PROFILE_n;                                                                                                                          \
		}(),                                                                                                                                                   \
		Endler<profile::profile_target>{})

#define VERBOSE                                                                                                                                                \
	Endler<profile::verbose_target> {}
