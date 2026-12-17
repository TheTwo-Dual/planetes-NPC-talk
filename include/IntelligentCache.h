#ifndef EDAI_INTELLIGENT_CACHE_H
#define EDAI_INTELLIGENT_CACHE_H

#include <cstddef>
#include <iosfwd>
#include <list>
#include <map>
#include <string>

class IntelligentCache {
public:
    struct LookupResult {
        bool hit;
        std::string value;
        std::string key;
    };

    explicit IntelligentCache(std::size_t maxEntries = 100,
                              const std::string& filePath = "cache.dat");

    LookupResult lookup(const std::string& input);
    void store(const std::string& input, const std::string& response);

    bool saveToFile() const;
    bool saveToFile(const std::string& path) const;
    bool loadFromFile();
    bool loadFromFile(const std::string& path);

    void clear();
    std::size_t size() const;
    std::size_t maxEntries() const;
    const std::string& filePath() const;

    void setHitStream(std::ostream* stream);
    static std::string normalize(const std::string& input);

private:
    std::size_t maxEntries_;
    std::string filePath_;
    std::list<std::string> lru_;
    std::map<std::string, std::pair<std::string, std::list<std::string>::iterator> > store_;
    std::ostream* hitStream_;

    void touch(const std::string& key);
    void evictIfNeeded();
    static std::string trim(const std::string& text);
    static std::string toLowerAscii(const std::string& text);
    static bool writeRecord(std::ostream& out, const std::string& key, const std::string& value);
    static bool readExact(std::istream& in, std::string& out, std::size_t n);
};

#endif
