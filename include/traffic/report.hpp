#pragma once

#include <mutex>
#include <ostream>
#include <string>

#include "traffic/counter.hpp"

namespace traffic {

class Report {
public:
    Report(std::ostream& output, bool is_terminal);
    ~Report();
    Report(const Report&) = delete;
    Report& operator=(const Report&) = delete;

    void add(const Passage& passage, const std::string& time);
    void note(const std::string& text, const std::string& time);
    void status(const std::string& text);

private:
    void print_row(const std::string& line);
    void make_room();
    void print_footer();

    std::mutex mutex_;
    std::ostream& output_;
    bool is_terminal_;
    bool has_header_ = false;
    std::string status_;
};

}
