#include "audio/Wav.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace mono {
namespace {
using Byte = unsigned char;
using U32 = std::uint32_t;
constexpr U32 maxFrames = 32 * 1024 * 1024;
void require(bool ok) {
    if (!ok) throw std::runtime_error("File WAV non valido, incompleto o formato non supportato.");
}
U32 le16(const Byte* b) { return b[0] | (U32(b[1]) << 8); }
U32 le32(const Byte* b) { return le16(b) | (le16(b + 2) << 16); }
bool id(const Byte* b, const char* tag) { return std::equal(b, b + 4, tag); }

struct Format {
    unsigned rate{}, channels{}, bytes{};
    bool floating{};
    void parse(const Byte* b, U32 size) {
        require(size >= 16);
        auto tag = le16(b);
        channels = le16(b + 2);
        rate = le32(b + 4);
        const auto bits = le16(b + 14);
        require((channels == 1 || channels == 2) && (rate == 44100 || rate == 48000));
        if (tag == 0xfffe) {
            require(size >= 40 && le16(b + 16) >= 22 && 18 + le16(b + 16) <= size);
            constexpr Byte tail[]{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
            require(std::equal(std::begin(tail), std::end(tail), b + 28));
            const auto mask = le32(b + 20);
            require((!mask || mask == (channels == 2 ? 3u : 4u)) && le16(b + 18) == bits);
            tag = le32(b + 24);
        }
        floating = tag == 3 && bits == 32;
        require(floating || (tag == 1 && (bits == 16 || bits == 24 || bits == 32)));
        bytes = bits / 8;
        require(le16(b + 12) == channels * bytes && le32(b + 8) == rate * channels * bytes);
    }
    float decode(const Byte* b) const {
        if (floating) {
            const float value = std::bit_cast<float>(le32(b));
            return std::isfinite(value) ? std::clamp(value, -1.f, 1.f) : 0.f;
        }
        U32 value = le16(b);
        if (bytes >= 3) value |= U32(b[2]) << 16;
        if (bytes == 4) value |= U32(b[3]) << 24;
        const auto aligned = std::bit_cast<std::int32_t>(value << (32 - bytes * 8));
        return static_cast<float>(aligned) / 2147483648.f;
    }
};
}

Clip readWav(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("Impossibile aprire il WAV di ingresso.");
    const auto length = input.tellg();
    input.seekg(0);
    auto read = [&](Byte* b, size_t n) {
        require(bool(input.read(reinterpret_cast<char*>(b), static_cast<std::streamsize>(n))));
    };
    std::array<Byte, 40> header{};
    auto* b = header.data();
    read(b, 12);
    require(id(b, "RIFF") && id(b + 8, "WAVE"));
    const std::int64_t end = 8LL + le32(b + 4);
    require(end >= 12 && end <= std::streamoff(length));
    Format format;
    std::int64_t offset = 0;
    U32 dataSize = 0;
    for (std::int64_t pos = 12; pos < end;) {
        require(end - pos >= 8);
        input.seekg(pos);
        read(b, 8);
        pos += 8;
        const auto size = le32(b + 4);
        require(pos + size + (size & 1) <= end);
        if (id(b, "fmt ")) {
            require(!format.rate);
            read(b, std::min<U32>(size, 40));
            format.parse(b, size);
        } else if (id(b, "data")) {
            require(!offset);
            offset = pos;
            dataSize = size;
        }
        pos += size;
        pos += size & 1;
    }
    const auto stride = format.bytes * format.channels;
    require(stride && offset && dataSize && dataSize % stride == 0);
    if (dataSize / stride > maxFrames) throw std::runtime_error("WAV troppo lungo per il prototipo in memoria.");
    Clip clip{format.rate, std::vector<Frame>(dataSize / stride)};
    input.seekg(offset);
    std::array<Byte, 4096 * 8> buffer;
    for (size_t pos = 0; pos < clip.frames.size();) {
        const auto count = std::min<size_t>(4096, clip.frames.size() - pos);
        read(buffer.data(), count * stride);
        for (size_t i = 0; i < count; ++i) {
            const auto* p = buffer.data() + i * stride;
            const auto l = format.decode(p);
            clip.frames[pos++] = {l, format.channels == 1 ? l : format.decode(p + format.bytes)};
        }
    }
    return clip;
}

void writeWav(const std::filesystem::path& path, const Clip& clip) {
    require(!clip.frames.empty() && clip.frames.size() <= maxFrames &&
            (clip.rate == 44100 || clip.rate == 48000));
#ifdef _WIN32
    FILE* file = nullptr;
    _wfopen_s(&file, path.c_str(), L"wbx");
#else
    FILE* file = std::fopen(path.c_str(), "wbx");
#endif
    if (!file) throw std::runtime_error("Impossibile creare il file. Scegli un nome nuovo e una cartella scrivibile.");
    std::unique_ptr<FILE, decltype(&std::fclose)> handle(file, &std::fclose);
    auto write = [&](const void* ptr, size_t size) {
        if (std::fwrite(ptr, 1, size, file) != size) throw std::runtime_error("Scrittura WAV incompleta.");
    };
    auto word = [&](U32 x, size_t n = 4) {
        const Byte bytes[]{Byte(x), Byte(x >> 8), Byte(x >> 16), Byte(x >> 24)};
        write(bytes, n);
    };
    const auto size = static_cast<U32>(clip.frames.size() * 4);
    write("RIFF", 4); word(36 + size); write("WAVEfmt ", 8); word(16);
    word(1, 2); word(2, 2); word(clip.rate); word(clip.rate * 4);
    word(4, 2); word(16, 2); write("data", 4); word(size);
    std::array<Byte, 4096 * 4> block;
    size_t used = 0;
    for (auto frame : clip.frames) {
        for (float sample : {frame.left, frame.right}) {
            if (!std::isfinite(sample)) sample = 0;
            const auto v = static_cast<U32>(std::lround(std::clamp(sample, -1.f, 1.f) * 32767));
            block[used++] = Byte(v);
            block[used++] = Byte(v >> 8);
        }
        if (used == block.size()) { write(block.data(), used); used = 0; }
    }
    if (used) write(block.data(), used);
    if (std::fclose(handle.release())) throw std::runtime_error("Errore di chiusura del WAV.");
}
}
