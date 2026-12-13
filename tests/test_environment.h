#pragma once

#include "tests/test_check.h"

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace noctalia::test {

  class EnvironmentVariable {
  public:
    EnvironmentVariable(std::string name, const std::string& value) : m_name(std::move(name)) {
      if (const char* previous = std::getenv(m_name.c_str())) {
        m_previous = previous;
      }
      TEST_CHECK(setenv(m_name.c_str(), value.c_str(), 1) == 0);
    }

    ~EnvironmentVariable() {
      if (m_previous) {
        TEST_CHECK(setenv(m_name.c_str(), m_previous->c_str(), 1) == 0);
      } else {
        TEST_CHECK(unsetenv(m_name.c_str()) == 0);
      }
    }

    EnvironmentVariable(const EnvironmentVariable&) = delete;
    EnvironmentVariable& operator=(const EnvironmentVariable&) = delete;

  private:
    std::string m_name;
    std::optional<std::string> m_previous;
  };

  class TempDir {
  public:
    TempDir() {
      auto pattern = (std::filesystem::temp_directory_path() / "noc-x-test-XXXXXX").string();
      TEST_CHECK(::mkdtemp(pattern.data()) != nullptr);
      m_path = pattern;
    }

    ~TempDir() {
      std::error_code ec;
      std::filesystem::remove_all(m_path, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const std::filesystem::path& path() const { return m_path; }

  private:
    std::filesystem::path m_path;
  };

} // namespace noctalia::test
