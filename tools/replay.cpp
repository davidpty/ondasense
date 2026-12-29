// Replay recorded raw rows through the same portable shape metrics.
#include "Signal.h"
#include <iostream>
#include <sstream>
#include <string>

int main() {
  std::string line;
  Shape shape;
  unsigned rows = 0;
  while (std::getline(std::cin, line)) {
    if (line.compare(0, 2, "R,") != 0)
      continue;
    std::istringstream input(line);
    std::string cols[11];
    for (auto &field : cols)
      if (!std::getline(input, field, ','))
        return 2;
    if (cols[10].size() != 256 ||
        cols[10].find_first_not_of("0123456789abcdef") != std::string::npos)
      return 2;
    Frame frame{};
    frame.us = std::stoull(cols[1]);
    if (cols[9] == "1")
      shape.reset();
    for (unsigned i = 0; i < 128; ++i)
      frame.iq[i] = int8_t(std::stoi(cols[10].substr(i * 2, 2), nullptr, 16));
    if (!shape.push(frame))
      return 3;
    std::cout << frame.us << ',' << cols[3] << ',' << shape.change << ','
              << shape.distance << ',' << shape.trend << '\n';
    ++rows;
  }
  return rows ? 0 : 1;
}
