#include "pack.hpp"
#include <iostream>
#include <string>

uint32_t slow(std::string_view data) {
    uint32_t crc = 0xffffffff;
    for (const unsigned char c : data) {
        crc ^= c;
        for (int bit = 0; bit < 8; ++bit)
            crc = crc >> 1 ^ (crc & 1 ? 0xedb88320u : 0);
    }
    return ~crc;
}
int main() {
    std::string data(4096, 0);
    uint32_t random = 1;
    for (auto& c : data)
        c = char((random = random * 1664525u + 1013904223u) >> 24);
    for (size_t from = 0; from < 17; ++from)
        for (size_t size : {0, 1, 15, 16, 17, 31, 32, 33, 100, 1000, 4000})
            if (const auto part = std::string_view(data).substr(from, size); castrel::crc32(part) != slow(part)) {
                std::cerr << "wrong checksum of " << size << " bytes from " << from << std::endl;
                return 1;
            }
}
