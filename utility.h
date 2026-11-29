#pragma once

#ifndef FWD
#define FWD(...) static_cast<decltype(__VA_ARGS__) &&>(__VA_ARGS__)
#endif
