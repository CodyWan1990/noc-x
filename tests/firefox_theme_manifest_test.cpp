#include "tests/test_check.h"
#include "tests/test_environment.h"
#include "theme/firefox_theme/manifest.h"

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <unistd.h>

namespace {

  using noctalia::test::TempDir;

  void writeManifest(
      const std::filesystem::path& path, std::string_view description, const std::filesystem::path& hostPath
  ) {
    const nlohmann::json body = {
        {"name", "pywalfox"},
        {"description", description},
        {"path", hostPath.string()},
        {"type", "stdio"},
        {"allowed_extensions", nlohmann::json::array({"pywalfox@frewacom.org"})},
    };
    std::ofstream out(path);
    TEST_CHECK(out.good());
    out << body.dump(2) << '\n';
  }

} // namespace

int main() {
  namespace manifest = noctalia::theme::firefox_theme::manifest;

  TempDir temp;
  const auto manifestPath = temp.path() / "pywalfox.json";
  TEST_CHECK(manifest::inspect(manifestPath).ownership == manifest::Ownership::Missing);

  const std::filesystem::path staleNixHost = "/nix/store/old-noctalia-5.1.0/bin/.noctalia-wrapped";
  writeManifest(manifestPath, manifest::kDescription, staleNixHost);
  auto inspection = manifest::inspect(manifestPath);
  TEST_CHECK(inspection.ownership == manifest::Ownership::Noctalia);
  TEST_CHECK(inspection.hostPath == staleNixHost);

  const auto currentNixHost = temp.path() / ".noctalia-wrapped";
  {
    std::ofstream out(currentNixHost);
    TEST_CHECK(out.good());
  }
  std::string error;
  TEST_CHECK(manifest::install(manifestPath, currentNixHost, &error));
  inspection = manifest::inspect(manifestPath);
  TEST_CHECK(inspection.ownership == manifest::Ownership::Noctalia);
  TEST_CHECK(inspection.hostPath == std::filesystem::weakly_canonical(currentNixHost));

  writeManifest(manifestPath, "Noctalia Pywalfox native messaging host", "/usr/bin/noctalia-pywalfox");
  TEST_CHECK(manifest::inspect(manifestPath).ownership == manifest::Ownership::Noctalia);

  writeManifest(manifestPath, "Automatically theme Firefox with Pywal", "/usr/bin/pywalfox");
  inspection = manifest::inspect(manifestPath);
  TEST_CHECK(inspection.ownership == manifest::Ownership::Foreign);
  TEST_CHECK(inspection.hostPath == "/usr/bin/pywalfox");

  {
    std::ofstream out(manifestPath, std::ios::trunc);
    TEST_CHECK(out.good());
    out << "not json\n";
  }
  TEST_CHECK(manifest::inspect(manifestPath).ownership == manifest::Ownership::Foreign);
}
