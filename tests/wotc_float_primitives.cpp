#include "wotc_float_primitives.hpp"
#include <bit>
#include <cassert>
#include <iostream>
#include <string>
using namespace xcom_native;
int main(){
 std::string op;int64_t a,b;
 while(std::cin>>op>>a>>b){
  if(op=="itof")std::cout<<std::bit_cast<uint32_t>(witnessed_int_to_float(int32_t(a)))<<'\n';
  else if(op=="ftoi")std::cout<<witnessed_float_to_int(std::bit_cast<float>(uint32_t(a)))<<'\n';
  else if(op=="max")std::cout<<std::bit_cast<uint32_t>(witnessed_fmax(std::bit_cast<float>(uint32_t(a)),std::bit_cast<float>(uint32_t(b))))<<'\n';
  else return 2;
 }
 bool failed=false;try{witnessed_int_to_float(16777217);}catch(...){failed=true;}assert(failed);
 failed=false;try{witnessed_float_to_int(INFINITY);}catch(...){failed=true;}assert(failed);
 return std::cin.eof()?0:3;
}
