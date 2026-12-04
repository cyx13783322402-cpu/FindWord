#pragma once
#include <string>
#include <optional>
#include <vector>
#include <istream>
#include <filesystem>
#include <functional>

namespace fw {
std::optional<std::string> Normalize(const std::wstring& text);
std::wstring Wide(const std::string& text);
std::string Utf8(const std::wstring& text);
struct Entry { std::string word, phonetic, pos, translation; };
struct ImportStats { size_t accepted=0, skipped=0, duplicates=0, entries=0; };
class CsvReader {
    std::istream& input;
public:
    explicit CsvReader(std::istream& in):input(in){}
    bool next(std::vector<std::string>& row);
};
class Dictionary {
public:
    static ImportStats Import(const std::filesystem::path& csv,const std::filesystem::path& database,const std::function<void(int)>& progress={});
    static std::optional<Entry> Lookup(const std::filesystem::path& database,const std::string& word);
    static size_t Count(const std::filesystem::path& database);
};
}
