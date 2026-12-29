#include <gtest/gtest.h>

#include <sstream>
#include <string>

#include "traffic/report.hpp"

namespace {

traffic::Passage red_car() { return {62, 2, {}, 11.6F, traffic::Color::kRed}; }

const std::string kHeader =
    "┌──────┬────────────┬──────────┬──────────┬──────────┐\n"
    "│    # │ Type       │ Color    │    Speed │     Time │\n"
    "├──────┼────────────┼──────────┼──────────┼──────────┤\n";
const std::string kCar = "│   62 │ car        │ red      │   26 mph │ 13:20:39 │\n";
const std::string kEnd = "└──────┴────────────┴──────────┴──────────┴──────────┘\n";

TEST(Report, PrintsATableInALog) {
    std::ostringstream output;
    {
        traffic::Report report(output, false);
        report.add(red_car(), "13:20:39");
        report.add({63, 7, {}, std::nullopt, std::nullopt}, "13:20:54");
        report.note("camera back", "13:21:57");
        report.status("34.3 ms per frame  63 vehicles  23 broken images");
    }
    EXPECT_EQ(output.str(), kHeader + kCar +
                                "│   63 │ truck      │ no color │ no speed │ 13:20:54 │\n"
                                "│ camera back                             │ 13:21:57 │\n"
                                "│ 34.3 ms per frame  63 vehicles  23 broken images   │\n" +
                                kEnd);
}

TEST(Report, KeepsTheStatusUnderTheTableInATerminal) {
    const std::string clear = "\r\033[A\033[J";
    std::ostringstream output;
    {
        traffic::Report report(output, true);
        report.status("first");
        report.add(red_car(), "13:20:39");
        report.status("second");
    }
    EXPECT_EQ(output.str(), kHeader + kEnd + "  first" + clear + kCar + kEnd + "  first" + clear +
                                kEnd + "  second\n");
}

TEST(Report, PrintsNothingWithoutVehicles) {
    std::ostringstream output;
    {
        traffic::Report report(output, true);
    }
    EXPECT_EQ(output.str(), "");
}

}
