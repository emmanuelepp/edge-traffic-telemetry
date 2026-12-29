#include "traffic/report.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <numeric>
#include <sstream>

#include "traffic/color.hpp"
#include "traffic/postprocess.hpp"

namespace traffic {

namespace {

constexpr float kMilesPerHour = 2.23694F;
constexpr std::array<int, 5> kWidths{4, 10, 8, 8, 8};
constexpr int kTimeWidth = kWidths.back();
constexpr int kNoteWidth =
    std::accumulate(kWidths.begin(), kWidths.end() - 1, 3 * (static_cast<int>(kWidths.size()) - 2));
constexpr int kFullWidth = kNoteWidth + 3 + kTimeWidth;
constexpr const char* kClearFooter = "\r\033[A\033[J";

std::string border(const std::string& left, const std::string& middle, const std::string& right) {
    std::string line = left;
    for (std::size_t column = 0; column < kWidths.size(); ++column) {
        for (int step = 0; step < kWidths[column] + 2; ++step) {
            line += "─";
        }
        line += column + 1 < kWidths.size() ? middle : right;
    }
    return line;
}

std::string row(const std::string& number, const std::string& type, const std::string& color,
                const std::string& speed, const std::string& time) {
    std::ostringstream text;
    text << "│ " << std::right << std::setw(kWidths[0]) << number << " │ " << std::left
         << std::setw(kWidths[1]) << type << " │ " << std::setw(kWidths[2]) << color << " │ "
         << std::right << std::setw(kWidths[3]) << speed << " │ " << std::setw(kWidths[4]) << time
         << " │";
    return text.str();
}

std::string speed_text(const Passage& passage) {
    return passage.speed ? std::to_string(std::lround(*passage.speed * kMilesPerHour)) + " mph"
                         : "no speed";
}

}

Report::Report(std::ostream& output, bool is_terminal)
    : output_(output), is_terminal_(is_terminal) {}

Report::~Report() {
    if (has_header_) {
        output_ << (is_terminal_ ? "" : border("└", "┴", "┘")) << std::endl;
    }
}

void Report::add(const Passage& passage, const std::string& time) {
    print_row(row(std::to_string(passage.number), std::string(vehicle_type(passage.class_id)),
                  passage.color ? color_name(*passage.color) : "no color", speed_text(passage),
                  time));
}

void Report::note(const std::string& text, const std::string& time) {
    std::ostringstream line;
    line << "│ " << std::left << std::setw(kNoteWidth) << text << " │ " << std::setw(kTimeWidth)
         << time << " │";
    print_row(line.str());
}

void Report::status(const std::string& text) {
    if (!is_terminal_) {
        std::ostringstream line;
        line << "│ " << std::left << std::setw(kFullWidth) << text << " │";
        print_row(line.str());
        return;
    }
    const std::lock_guard lock(mutex_);
    status_ = text;
    make_room();
    print_footer();
}

void Report::print_row(const std::string& line) {
    const std::lock_guard lock(mutex_);
    make_room();
    output_ << line << '\n';
    print_footer();
}

void Report::make_room() {
    if (!has_header_) {
        output_ << border("┌", "┬", "┐") << '\n'
                << row("#", "Type", "Color", "Speed", "Time") << '\n'
                << border("├", "┼", "┤") << '\n';
        has_header_ = true;
    } else if (is_terminal_) {
        output_ << kClearFooter;
    }
}

void Report::print_footer() {
    if (is_terminal_) {
        output_ << border("└", "┴", "┘") << "\n  " << status_;
    }
    output_ << std::flush;
}

}
