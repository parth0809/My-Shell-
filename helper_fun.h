#ifndef HELPER_FUN_H
#define HELPER_FUN_H
#include <string>
#include <regex>
#include <vector>
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#include <algorithm>
#include <dirent.h>
#include <chrono>

// Replace all ANSI Character with ''
std::string stripANSI(const std::string &input)
{
    return std::regex_replace(input, std::regex("\x1B\\[[0-?]*[ -/]*[@-~]"), "");
}

// from str split segment by | and push into a string vector that is returned
std::vector<std::string> splitByPipe(const std::string& str) {
        std::vector<std::string> result;
        std::stringstream ss(str);
        std::string segment;
        while(std::getline(ss, segment, '|')) {
           segment = std::regex_replace(segment, std::regex("^\\s+|\\s+$"), "");
           if (!segment.empty()) {
               result.push_back(segment);
           }
        }
        return result;
    }

// find longest common substring between two
std::string longestCommonSubstring(const std::string &s1, const std::string &s2) {
    int m = s1.length();
    int n = s2.length();
    std::vector<std::vector<int>> dp(m + 1, std::vector<int>(n + 1, 0));
    int maxLength = 0; 
    int endIndexS1 = 0;  

    for (int i = 1; i <= m; ++i) {
        for (int j = 1; j <= n; ++j) {
            if (s1[i - 1] == s2[j - 1]) {
                dp[i][j] = dp[i - 1][j - 1] + 1;
                if (dp[i][j] > maxLength) {
                    maxLength = dp[i][j];
                    endIndexS1 = i;
                }
            } else {
                dp[i][j] = 0;
            }
        }
    }

    if (maxLength == 0) {
        return ""; 
    }
    return s1.substr(endIndexS1 - maxLength, maxLength);
}


// go to next unicode characcter
size_t next_char_offset(const std::string &s, size_t current_offset)
{
    if (current_offset >= s.length())
        return s.length();
    size_t pos = current_offset + 1;
    while (pos < s.length() && (s[pos] & 0xC0) == 0x80)
    {
        pos++;
    }
    return pos > s.length() ? s.length() : pos;
}

// go to previous unicode character
size_t prev_char_offset(const std::string &s, size_t current_offset)
{
    if (current_offset == 0)
        return 0;
    size_t pos = current_offset - 1;
    while (pos > 0 && (s[pos] & 0xC0) == 0x80)
    {
        pos--;
    }
    return pos;
}

// find all commands name that start with a prefix
std::string longestUniqueCompletion(const std::vector<std::string>& filenames, const std::string& prefix) {
    std::vector<std::string> matches;
    for (const auto& f : filenames) {
        if (f.rfind(prefix, 0) == 0) { 
            matches.push_back(f);
        }
    }
    if (matches.empty()) return prefix;
    if (matches.size() == 1) return matches[0];
    std::string completion = prefix;
    size_t pos = prefix.size();
    while (true) {
        char c = 0;
        for (const auto& m : matches) {
            if (pos >= m.size()) return completion; 
            if (c == 0) c = m[pos];
            else if (m[pos] != c) return completion; 
        }
        completion += c;
        ++pos;
    }
    return completion;
}

// remove leading whitespace
int strip(std::string inpFile)
{
    std::string result="";
    int pos=inpFile.size()-1;
    while(pos>=0  and inpFile[pos]!=' ')
    {
        result=inpFile[pos]+result;
        pos--;
    }
    return pos;
}

// auto complete filename implementation
std::string find_file(const std::string &inpFile)
{
    int pos= strip(inpFile);
    std::string pre= inpFile.substr(pos+1);
    std::vector<std::string> filenames;
    const char* path = "."; 
    DIR* dir = opendir(path);
    if (dir != nullptr)
    {
        struct dirent* entry;
        while ((entry = readdir(dir)) != nullptr)
        {
            if (std::string(entry->d_name) != "." && std::string(entry->d_name) != "..")
            {
                filenames.push_back(entry->d_name);
            }
        }
        closedir(dir);
    }
    return inpFile.substr(0,pos+1)+longestUniqueCompletion(filenames,pre);

}

// Handle escape sequence
std::string processEscapeSequences(const std::string &input) {
    std::string result;
    result.reserve(input.length());
    
    for (size_t i = 0; i < input.length(); ++i) {
        if (input[i] == '\\' && i + 1 < input.length()) {
            char next = input[i + 1];
            switch (next) {
                case 'n': result += '\n'; i++; break;
                case 't': result += '\t'; i++; break;
                case 'r': result += '\r'; i++; break;
                case '\\': result += '\\'; i++; break;
                case '"': result += '"'; i++; break;
                case '\'': result += '\''; i++; break;
                default: 
                    // Not a recognized escape, keep as-is
                    result += input[i];
                    break;
            }
        } else {
            result += input[i];
        }
    }
    
    return result;
}
//flatten display buffer to produce op 
std::vector<std::string> flattenDisplayBuffer(const std::vector<std::string>& buffer) {
    std::vector<std::string> flattened;
    for (const auto& line : buffer) {
        size_t start = 0;
        size_t pos = 0;
        
        while ((pos = line.find('\n', start)) != std::string::npos) {
            flattened.push_back(line.substr(start, pos - start));
            start = pos + 2; 
        }
        flattened.push_back(line.substr(start));
    }
    return flattened;
}

// Get current timestamp
std::string timestamp() {
    using namespace std::chrono;
    auto t = system_clock::now();
    std::time_t tt = system_clock::to_time_t(t);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&tt));
    return std::string(buf);
}
#endif 