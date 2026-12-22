#include "IntelligentCache.h"

#include "AtomicFile.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {

const std::size_t kMaxCacheEntriesOnLoad = 4096;
const std::size_t kMaxCacheKeyBytes = 4096;
const std::size_t kMaxCacheValueBytes = 4 * 1024 * 1024;

}

IntelligentCache::IntelligentCache(std::size_t maxEntries, const std::string& filePath)
    : maxEntries_(maxEntries),
      filePath_(filePath),
      hitStream_(&std::cout) {
    if (maxEntries_ == 0) {
        throw std::invalid_argument("IntelligentCache maxEntries must be at least 1");
    }
    if (filePath_.empty()) {
        throw std::invalid_argument("IntelligentCache file path must not be empty");
    }
}

IntelligentCache::LookupResult IntelligentCache::lookup(const std::string& input) {
    LookupResult result;
    result.hit = false;
    result.key = normalize(input);
    if (result.key.empty()) {
        return result;
    }

    std::map<std::string, std::pair<std::string, std::list<std::string>::iterator> >::iterator it =
        store_.find(result.key);
    if (it == store_.end()) {
        return result;
    }

    result.hit = true;
    result.value = it->second.first;
    touch(result.key);
    if (hitStream_ != nullptr) {
        (*hitStream_) << "[缓存命中]\n";
    }
    return result;
}

void IntelligentCache::store(const std::string& input, const std::string& response) {
    const std::string key = normalize(input);
    if (key.empty() || response.empty()) {
        return;
    }

    std::map<std::string, std::pair<std::string, std::list<std::string>::iterator> >::iterator it =
        store_.find(key);
    if (it != store_.end()) {
        it->second.first = response;
        touch(key);
        return;
    }

    evictIfNeeded();
    lru_.push_front(key);
    store_[key] = std::make_pair(response, lru_.begin());
}

bool IntelligentCache::saveToFile() const {
    return saveToFile(filePath_);
}

bool IntelligentCache::saveToFile(const std::string& path) const {
    std::ostringstream out;
    out << "EDAI_CACHE_V1\n";
    out << store_.size() << "\n";
    for (std::list<std::string>::const_reverse_iterator it = lru_.rbegin();
         it != lru_.rend(); ++it) {
        std::map<std::string, std::pair<std::string, std::list<std::string>::iterator> >::const_iterator found =
            store_.find(*it);
        if (found == store_.end()) {
            continue;
        }
        if (!writeRecord(out, found->first, found->second.first)) {
            return false;
        }
    }
    return edai::atomicWriteFile(path, out.str());
}

bool IntelligentCache::loadFromFile() {
    return loadFromFile(filePath_);
}

bool IntelligentCache::loadFromFile(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    std::string magic;
    if (!std::getline(in, magic) || magic != "EDAI_CACHE_V1") {
        return false;
    }

    std::size_t count = 0;
    in >> count;
    if (!in || count > kMaxCacheEntriesOnLoad) {
        return false;
    }
    if (in.get() != '\n' && !in) {
        return false;
    }

    clear();
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t keyLen = 0;
        std::size_t valueLen = 0;
        in >> keyLen;
        if (!in || keyLen == 0 || keyLen > kMaxCacheKeyBytes) {
            return false;
        }
        if (in.get() != '\n') {
            return false;
        }
        std::string key;
        if (!readExact(in, key, keyLen)) {
            return false;
        }
        if (in.get() != '\n') {
            return false;
        }
        in >> valueLen;
        if (!in || valueLen == 0 || valueLen > kMaxCacheValueBytes) {
            return false;
        }
        if (in.get() != '\n') {
            return false;
        }
        std::string value;
        if (!readExact(in, value, valueLen)) {
            return false;
        }
        if (in.get() != '\n' && !in.eof()) {
            return false;
        }
        store(key, value);
    }
    return true;
}

void IntelligentCache::clear() {
    store_.clear();
    lru_.clear();
}

std::size_t IntelligentCache::size() const {
    return store_.size();
}

std::size_t IntelligentCache::maxEntries() const {
    return maxEntries_;
}

const std::string& IntelligentCache::filePath() const {
    return filePath_;
}

void IntelligentCache::setHitStream(std::ostream* stream) {
    hitStream_ = stream;
}

std::string IntelligentCache::normalize(const std::string& input) {
    return toLowerAscii(trim(input));
}

void IntelligentCache::touch(const std::string& key) {
    std::map<std::string, std::pair<std::string, std::list<std::string>::iterator> >::iterator it =
        store_.find(key);
    if (it == store_.end()) {
        return;
    }
    lru_.erase(it->second.second);
    lru_.push_front(key);
    it->second.second = lru_.begin();
}

void IntelligentCache::evictIfNeeded() {
    while (store_.size() >= maxEntries_ && !lru_.empty()) {
        const std::string oldest = lru_.back();
        lru_.pop_back();
        store_.erase(oldest);
    }
}

std::string IntelligentCache::trim(const std::string& text) {
    const std::string space = " \t\r\n";
    const std::size_t start = text.find_first_not_of(space);
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = text.find_last_not_of(space);
    return text.substr(start, end - start + 1);
}

std::string IntelligentCache::toLowerAscii(const std::string& text) {
    std::string out = text;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(out[i]);
        if (ch >= 'A' && ch <= 'Z') {
            out[i] = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return out;
}

bool IntelligentCache::writeRecord(std::ostream& out, const std::string& key,
                                   const std::string& value) {
    out << key.size() << "\n";
    out.write(key.data(), static_cast<std::streamsize>(key.size()));
    out << "\n" << value.size() << "\n";
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
    out << "\n";
    return static_cast<bool>(out);
}

bool IntelligentCache::readExact(std::istream& in, std::string& out, std::size_t n) {
    if (n > kMaxCacheValueBytes) {
        return false;
    }
    out.assign(n, '\0');
    if (n == 0) {
        return true;
    }
    in.read(&out[0], static_cast<std::streamsize>(n));
    return static_cast<bool>(in) && static_cast<std::size_t>(in.gcount()) == n;
}
