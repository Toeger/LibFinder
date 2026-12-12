#pragma once

#include <chrono>
#include <iostream>

namespace profile {
	inline auto now = std::chrono::high_resolution_clock::now();
	inline std::ostream *profile_target = nullptr;
	inline std::ostream *verbose_target = nullptr;
} // namespace profile

struct Endler {
	const Endler &operator<<(const auto &thing) const {
		if (profile::profile_target) {
			(*profile::profile_target) << ' ' << thing;
		}
		return *this;
	}
	~Endler() {
		if (profile::profile_target) {
			(*profile::profile_target) << std::endl;
		}
	}
};

#define PROF                                                                                                                                                   \
	(                                                                                                                                                          \
		[] {                                                                                                                                                   \
			if (profile::profile_target == nullptr) {                                                                                                          \
				return;                                                                                                                                        \
			}                                                                                                                                                  \
			auto n = std::chrono::high_resolution_clock::now();                                                                                                \
			(*profile::profile_target) << __FILE__ << ':' << __LINE__ << ": "                                                                                  \
									   << static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(n - profile::now).count()) / 1000. << "s"; \
			profile::now = n;                                                                                                                                  \
		}(),                                                                                                                                                   \
		Endler{})

#define VERBOSE                                                                                                                                                \
	(                                                                                                                                                          \
		[] {                                                                                                                                                   \
			if (profile::verbose_target == nullptr) {                                                                                                          \
				return;                                                                                                                                        \
			}                                                                                                                                                  \
			auto n = std::chrono::high_resolution_clock::now();                                                                                                \
			(*profile::verbose_target) << __FILE__ << ':' << __LINE__ << ": "                                                                                  \
									   << static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(n - profile::now).count()) / 1000. << "s"; \
			profile::now = n;                                                                                                                                  \
		}(),                                                                                                                                                   \
		Endler{})
