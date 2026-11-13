#include "Config.hh"
#include <iostream>
#include <map>

int main() {
  using Options = std::map<std::string,std::string>;
  auto parse = [](Options options) {
    return clouds::readSettings([&](const char *key){return options[key];});
  };
  auto s = parse({{"base_m","200"}, {"samples","26"},{"divisor","3"},{"sky","false"}});
  if (s.base != 200 || s.samples != 26 || s.divisor != 3 || s.sky) return 1;
  for (const auto &item : Options{{"base_m","nan"},{"thickness_m","0"},{"samples","1024"},
         {"wind_north","-151"},{"density","-1"},{"divisor","0"},{"sky","all"},
         {"range_m","3000x"},{"wind_east","inf"}}) {
    try {
      parse({item});
      std::cerr << "Unexpectedly accepted " << item.first << '\n';
      return 1;
    } catch (const std::invalid_argument &) {}
  }
}
