#pragma once
#include <bit>
#include <cstdint>
namespace xcom_native {
// Only integer return semantics proved against the installed executable's
// arithmetic tails. Not a general native UObject dispatch implementation.
constexpr int32_t witnessed_int_add(int32_t a,int32_t b) {
 return std::bit_cast<int32_t>(uint32_t(a)+uint32_t(b));
}
constexpr bool witnessed_int_ge(int32_t a,int32_t b) { return a>=b; }
constexpr int32_t witnessed_int_clamp(int32_t value,int32_t low,int32_t high) {
 return value<low?low:(value>high?high:value);
}
}
