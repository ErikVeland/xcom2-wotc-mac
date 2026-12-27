#include "wotc_integer_primitives.hpp"
#include <iostream>
#include <string>
int main(){
 int32_t a,b,c; std::string op;
 while(std::cin>>op>>a>>b>>c){
  if(op=="add")std::cout<<xcom_native::witnessed_int_add(a,b)<<'\n';
  else if(op=="ge")std::cout<<xcom_native::witnessed_int_ge(a,b)<<'\n';
  else if(op=="clamp")std::cout<<xcom_native::witnessed_int_clamp(a,b,c)<<'\n';
  else return 2;
 }
 return std::cin.eof()?0:3;
}
