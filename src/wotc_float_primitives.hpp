#pragma once
#include <cmath>
#include <cstdint>
#include <stdexcept>
namespace xcom_native {
inline int32_t witnessed_float_to_int(float x){
 if(!std::isfinite(x)||double(x)<double(INT32_MIN)||double(x)>=2147483648.0)
  throw std::runtime_error("unqualified float-to-int operand");
 return int32_t(x); // truncating conversion, qualified finite range only
}
inline float witnessed_int_to_float(int32_t x){
 if(x < -16777216||x > 16777216)throw std::runtime_error("unqualified int-to-float rounding");
 return float(x); // exactly representable in binary32
}
inline float witnessed_fmax(float a,float b){
 if(!std::isfinite(a)||!std::isfinite(b))throw std::runtime_error("unqualified FMax operand");
 return b<=a?a:b; // select first on ties, including opposite signed zero
}
}
