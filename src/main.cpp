#include <iostream>
#include <string>
#include <vector>

#include "valkey/database.h"

int main(int argc, char* argv[]) {
  std::size_t max_memory = 0;

  if (argc != 1 && argc != 3) {
    std::cerr << "Usage: " << argv[0] << " [--maxmemory <bytes>]" << '\n';
    return 1;
  }

  if (argc == 3) {
    if (std::string(argv[1]) != "--maxmemory") {
      std::cerr << "Usage: " << argv[0] << " [--maxmemory <bytes>]" << '\n';
      return 1;
    }

    auto parsed = valkey::ParseMemoryBytes(argv[2]);
    if (!parsed.has_value()) {
      std::cerr << "Invalid maxmemory value: " << argv[2] << '\n';
      return 1;
    }
    max_memory = *parsed;
  }

  valkey::Database db(max_memory);

  std::string line;
  while (std::getline(std::cin, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }

    auto tokens = valkey::Tokenize(line);
    if (tokens.empty()) {
      continue;
    }

    const std::string command = valkey::ToUpper(tokens[0]);
    if (command == "EXIT" || command == "QUIT") {
      break;
    }

    valkey::Reply reply = db.Execute(tokens);
    if (reply.IsError()) {
      std::cerr << reply.ToDisplayString() << '\n';
      continue;
    }
    std::cout << reply.ToDisplayString() << '\n';
  }

  return 0;
}
