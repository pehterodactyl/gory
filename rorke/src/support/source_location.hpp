#pragma once
#include <cstdint>

namespace rorke {

  struct SourceLocation {

    std::uint32_t start_line = 0;
    std::uint32_t start_column = 0;
    std::uint32_t length = 0;

  };

}
