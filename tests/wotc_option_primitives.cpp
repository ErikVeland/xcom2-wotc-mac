#include "wotc_option_primitives.hpp"
#include <iostream>
#include <cassert>
using namespace xcom_native;
int main(){
 std::string op,s,t,out;int32_t a,b;
 while(std::cin>>op>>s>>t>>a>>b){
  if(s=="~")s.clear();if(t=="~")t.clear();
  if(op=="left")out=witnessed_left(s,a);
  else if(op=="mid")out=witnessed_mid(s,a,b);
  else if(op=="find")out=std::to_string(witnessed_instr(s,t));
  else if(op=="eq"||op=="fold")out=witnessed_str_equal(s,t,op=="fold")?"1":"0";
  else if(op=="decimal")out=std::to_string(witnessed_decimal(s));
  else return 2;
  std::cout<<(out.empty()?"~":out)<<'\n';
 }
 bool failed=false;try{witnessed_left("é",2);}catch(...){failed=true;}assert(failed);
 failed=false;try{witnessed_decimal("0x10");}catch(...){failed=true;}assert(failed);
 return std::cin.eof()?0:3;
}
