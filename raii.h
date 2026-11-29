#pragma once

#include <utility>

template <class Exit_function>
struct RAII {
	template <class Init_function>
	RAII(Init_function &&init_function, Exit_function &&p_exit_function)
		: RAII{std::forward<Exit_function>(p_exit_function)} {
		std::forward<Init_function>(init_function)();
	}
	RAII(Exit_function &&p_exit_function)
		: exit_function{std::forward<Exit_function>(p_exit_function)} {}
	~RAII() {
		if (not canceled) {
			exit_function();
		}
	}
	void cancel() {
		canceled = true;
	}
	void early_exit() {
		if (not canceled) {
			exit_function();
			cancel();
		}
	}

	private:
	std::decay_t<Exit_function> exit_function;
	bool canceled = false;
};
