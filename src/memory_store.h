#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

// Saved translations: one "source<TAB>translation" line each, UTF-8.

inline std::string OneLine(std::string s) {
    for (char& c : s) {
        if (c == '\t' || c == '\r' || c == '\n') c = ' ';
    }
    return s;
}

inline std::unordered_map<std::string, std::string> LoadMemory(const std::filesystem::path& file) {
    std::unordered_map<std::string, std::string> out;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    // A last line with no newline was cut off mid-write, so it is skipped.
    while (std::getline(in, line) && !in.eof()) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto tab = line.find('\t');
        if (tab == std::string::npos || tab == 0 || tab + 1 == line.size()) continue;
        out[line.substr(0, tab)] = line.substr(tab + 1);
    }
    return out;
}

inline void SaveMemory(const std::filesystem::path& file, const std::string& source, const std::string& translation) {
    if (source.empty() || translation.empty()) return;
    std::ofstream out(file, std::ios::binary | std::ios::app);
    out << OneLine(source) << '\t' << OneLine(translation) << '\n';
}
