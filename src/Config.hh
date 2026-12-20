#pragma once
#include "Clouds.hh"
#include <sstream>
#include <stdexcept>

namespace clouds {
template<class Get>
Settings readSettings(Get get) {
  Settings s;
  auto read = [&](const char *key, auto &value) {
    std::string text = get(key);
    if (text.empty()) return;
    std::istringstream input(text);
    if (!(input >> value) || !(input >> std::ws).eof())
      throw std::invalid_argument(std::string("Invalid cloud option: ")+key);
  };
  read("base_m",s.base);
  read("thickness_m",s.thickness);
  read("density",s.density);
  read("range_m",s.range);
  read("wind_east",s.east);
  read("wind_north",s.north);
  read("samples",s.samples);
  read("divisor",s.divisor);
  std::string sky = get("sky");
  if (sky == "false" || sky == "0") s.sky = false;
  else if (!sky.empty() && sky != "true" && sky != "1")
    throw std::invalid_argument("Invalid sky option");
  s.validate();
  return s;
}
}
