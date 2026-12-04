#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace io {
enum class Format { Jpeg, Png, Unknown };
struct Image { std::vector<uint8_t> rgba; int w = 0, h = 0; };   // straight alpha
std::vector<uint8_t> readFile(const std::string& path);
bool writeFile(const std::string& path, const std::vector<uint8_t>& bytes);
Format sniff(const std::vector<uint8_t>& bytes);
int  exifOrientation(const std::vector<uint8_t>& jpeg);
bool jpegSize(const std::vector<uint8_t>& jpeg, int& w, int& h);
Image decodeFull(const std::vector<uint8_t>& bytes);
void  applyOrientation(Image& img, int orientation);
std::vector<uint8_t> encodeJpeg(const Image& img, int quality = 98);
std::vector<uint8_t> encodePng(const Image& img);
std::vector<uint8_t> extractExifApp1(const std::vector<uint8_t>& jpeg);
std::vector<uint8_t> insertExifApp1(std::vector<uint8_t> jpeg, std::vector<uint8_t> app1);
}  // namespace io
