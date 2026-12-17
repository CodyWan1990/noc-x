#include "config/config_types.h"
#include "system/day_night_schedule.h"
#include "tests/test_check.h"

#include <chrono>
#include <cstdlib>
#include <ctime>

namespace {

  using namespace std::chrono;
  using day_night_schedule::evaluate;

  // Wall-clock instant on the given date, in UTC (main() pins TZ=UTC).
  system_clock::time_point at(year_month_day date, int hour, int minute, int second = 0) {
    return sys_days{date} + hours(hour) + minutes(minute) + seconds(second);
  }

  constexpr year_month_day kSummer = 2026y / June / 21;
  constexpr year_month_day kWinter = 2026y / December / 21;
  constexpr year_month_day kEquinox = 2026y / March / 20;

  LocationConfig manual(const char* sunset, const char* sunrise) {
    LocationConfig config;
    config.customSchedule = true;
    config.sunset = sunset;
    config.sunrise = sunrise;
    return config;
  }

  void testClockParsing() {
    TEST_CHECK(day_night_schedule::normalizedClock("00:00").has_value());
    TEST_CHECK(day_night_schedule::normalizedClock("23:59").has_value());
    TEST_CHECK(!day_night_schedule::normalizedClock("24:00").has_value());
    TEST_CHECK(!day_night_schedule::normalizedClock("12:60").has_value());
    TEST_CHECK(!day_night_schedule::normalizedClock("7:00").has_value());
    TEST_CHECK(!day_night_schedule::normalizedClock("07-00").has_value());
  }

  void testManualAcrossMidnight() {
    const auto config = manual("22:00", "06:00");

    const auto late = evaluate(config, std::nullopt, std::nullopt, at(kSummer, 23, 0));
    TEST_CHECK(late.night);
    TEST_CHECK(late.untilBoundary == hours(7));
    TEST_CHECK(late.sinceBoundary == hours(1));

    const auto noon = evaluate(config, std::nullopt, std::nullopt, at(kSummer, 12, 0));
    TEST_CHECK(!noon.night);
    TEST_CHECK(noon.untilBoundary == hours(10));

    // Seconds count toward the boundary, which is never closer than one second.
    const auto justBefore = evaluate(config, std::nullopt, std::nullopt, at(kSummer, 5, 59, 30));
    TEST_CHECK(justBefore.night);
    TEST_CHECK(justBefore.untilBoundary == seconds(30));

    const auto onBoundary = evaluate(config, std::nullopt, std::nullopt, at(kSummer, 6, 0));
    TEST_CHECK(!onBoundary.night);
    TEST_CHECK(onBoundary.untilBoundary == hours(16));
  }

  void testManualWithinOneDay() {
    const auto config = manual("01:00", "05:00");
    TEST_CHECK(evaluate(config, std::nullopt, std::nullopt, at(kSummer, 3, 0)).night);
    TEST_CHECK(!evaluate(config, std::nullopt, std::nullopt, at(kSummer, 0, 30)).night);
    TEST_CHECK(!evaluate(config, std::nullopt, std::nullopt, at(kSummer, 5, 0)).night);
  }

  void testCustomTimesNeedTheFlag() {
    auto config = manual("22:00", "06:00");
    config.customSchedule = false;
    const auto result = evaluate(config, std::nullopt, std::nullopt, at(kSummer, 23, 0));
    TEST_CHECK(!result.night);
    TEST_CHECK(result.untilBoundary == hours(1));
  }

  void testSolarAtEquator() {
    // Lat/lon 0 in UTC: the sun rises near 06:00 and sets near 18:00 all year.
    const LocationConfig config;
    const auto noon = evaluate(config, 0.0, 0.0, at(kEquinox, 12, 0));
    TEST_CHECK(!noon.night);
    TEST_CHECK(noon.untilBoundary > hours(5) + minutes(45) && noon.untilBoundary < hours(6) + minutes(15));
    TEST_CHECK(evaluate(config, 0.0, 0.0, at(kEquinox, 20, 0)).night);
    TEST_CHECK(evaluate(config, 0.0, 0.0, at(kEquinox, 3, 0)).night);
  }

  void testResolvedCoordinatesWinOverConfig() {
    LocationConfig config;
    config.latitude = 80.0;
    config.longitude = 0.0;
    // Config alone says polar day at midnight; resolved equator coordinates say night.
    TEST_CHECK(!evaluate(config, std::nullopt, std::nullopt, at(kSummer, 0, 0)).night);
    TEST_CHECK(evaluate(config, 0.0, 0.0, at(kSummer, 0, 0)).night);
  }

  void testPolarDayAndNight() {
    const LocationConfig config;
    const auto polarDay = evaluate(config, 80.0, 0.0, at(kSummer, 0, 0));
    TEST_CHECK(!polarDay.night);
    TEST_CHECK(polarDay.untilBoundary == hours(1));

    const auto polarNight = evaluate(config, 80.0, 0.0, at(kWinter, 12, 0));
    TEST_CHECK(polarNight.night);
    TEST_CHECK(polarNight.untilBoundary == hours(1));
  }

} // namespace

int main() {
  TEST_CHECK(::setenv("TZ", "UTC", 1) == 0);
  ::tzset();
  testClockParsing();
  testManualAcrossMidnight();
  testManualWithinOneDay();
  testCustomTimesNeedTheFlag();
  testSolarAtEquator();
  testResolvedCoordinatesWinOverConfig();
  testPolarDayAndNight();
  return 0;
}
