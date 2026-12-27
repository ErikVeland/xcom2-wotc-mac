#pragma once
#include "wotc_integer_primitives.hpp"
#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>
namespace xcom_native {
// Deliberately restricted to witnessed plain ASCII option strings. UTF-16
// surrogate, embedded NUL, locale-sensitive and native frame-side effects
// remain outside this model. This is not a generic UObject implementation.
inline void require_option_ascii(std::string_view s){
 if(s.size()>4096||std::any_of(s.begin(),s.end(),[](unsigned char c){return c<32||c>126;}))
  throw std::runtime_error("unqualified option string encoding/extent");
}
inline std::string witnessed_left(std::string_view s,int32_t n){
 require_option_ascii(s);return std::string(s.substr(0,size_t(std::clamp(n,0,int32_t(s.size())))));
}
inline std::string witnessed_mid(std::string_view s,int32_t i,int32_t j){
 require_option_ascii(s);uint32_t len=uint32_t(s.size()),start=uint32_t(i),end=start+uint32_t(j);
 start=std::min(start,len);end=std::min(end,len);
 // Actual unsigned end-before-start check uses original wrapped sum.
 if(uint32_t(i)+uint32_t(j)<start)end=start;
 return std::string(s.substr(start,end-start));
}
inline bool witnessed_str_equal(std::string_view a,std::string_view b,bool fold){
 require_option_ascii(a);require_option_ascii(b);
 if(a.size()!=b.size())return false;
 auto lower=[fold](char c){return fold&&c>='A'&&c<='Z'?char(c+32):c;};
 for(size_t i=0;i<a.size();++i)if(lower(a[i])!=lower(b[i]))return false;
 return true;
}
inline int32_t witnessed_instr(std::string_view a,std::string_view b){
 require_option_ascii(a);require_option_ascii(b);
 if(a.empty())return -1; // actual helper checks first source code unit before needle
 auto i=a.find(b);return i==a.npos?-1:int32_t(i);
}
inline int32_t witnessed_decimal(std::string_view s){
 require_option_ascii(s);
 // Domain restricted to explicit decimal values, avoiding CF locale/overflow
 // and nondecimal fallback. No assumption about other cast behavior.
 int32_t n{};auto [p,e]=std::from_chars(s.data(),s.data()+s.size(),n);
 if(s.empty()||e!=std::errc{}||p!=s.data()+s.size())throw std::runtime_error("unqualified string-to-int domain");
 return n;
}
}
