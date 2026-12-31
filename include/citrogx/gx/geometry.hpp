// Native vertex records, primitive expansion and indexed attribute bounds.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace citrogx::gx::geometry {

enum class Primitive { Triangles, TriangleStrip, TriangleFan, Quads, Lines, LineStrip, Points };
enum class Index { U8, U16, BigEndianU16 };

// Number of output indices. Incomplete primitives and empty batches return zero.
constexpr std::uint32_t indexCount(Primitive primitive, std::uint32_t vertices) {
    if (!vertices || vertices > 65536) {
        return 0;
    }
    switch (primitive) {
    case Primitive::Triangles:
        return vertices % 3 == 0 ? vertices : 0;
    case Primitive::TriangleFan:
    case Primitive::TriangleStrip:
        return vertices > 2 ? 3 * (vertices - 2) : 0;
    case Primitive::Quads:
        return vertices % 4 == 0 ? 6 * (vertices / 4) : 0;
    case Primitive::Lines:
        return vertices % 2 == 0 ? vertices : 0;
    case Primitive::LineStrip:
        return 2 * (vertices - 1);
    case Primitive::Points:
        return vertices;
    }
    return 0;
}

namespace detail {
inline std::uint16_t read16(const std::uint8_t* bytes) {
    std::uint16_t value;
    std::memcpy(&value, bytes, sizeof value);
    return value;
}
inline void emitStrip(std::uint16_t*& out, std::uint32_t base, std::uint32_t vertices) {
    for (std::uint32_t i = 0; i + 2 < vertices; ++i) {
        *out++ = std::uint16_t(base + i + (i & 1));
        *out++ = std::uint16_t(base + i + 1 - (i & 1));
        *out++ = std::uint16_t(base + i + 2);
    }
}
} // namespace detail

// Capacity counts uint16_t elements. Failure leaves all output unchanged.
inline bool writeIndices(Primitive primitive, std::uint32_t vertices, std::uint32_t base,
                         std::uint16_t* out, std::size_t capacity) {
    const auto count = indexCount(primitive, vertices);
    if (!count || !out || count > capacity || base > 65536 - vertices) {
        return false;
    }
    switch (primitive) {
    case Primitive::TriangleStrip:
        detail::emitStrip(out, base, vertices);
        break;
    case Primitive::TriangleFan:
        for (std::uint32_t i = 1; i + 1 < vertices; ++i) {
            *out++ = std::uint16_t(base);
            *out++ = std::uint16_t(base + i);
            *out++ = std::uint16_t(base + i + 1);
        }
        break;
    case Primitive::Quads:
        for (std::uint32_t i = 0; i < vertices; i += 4) {
            const auto first = base + i;
            *out++ = std::uint16_t(first);
            *out++ = std::uint16_t(first + 1);
            *out++ = std::uint16_t(first + 2);
            *out++ = std::uint16_t(first);
            *out++ = std::uint16_t(first + 2);
            *out++ = std::uint16_t(first + 3);
        }
        break;
    case Primitive::LineStrip:
        for (std::uint32_t i = 1; i < vertices; ++i) {
            *out++ = std::uint16_t(base + i - 1);
            *out++ = std::uint16_t(base + i);
        }
        break;
    default:
        for (std::uint32_t i = 0; i < vertices; ++i) {
            *out++ = std::uint16_t(base + i);
        }
        break;
    }
    return true;
}

// A block contains one triangle batch or a sequence of independent strips.
// Vertex records grow from the start. Strip lengths grow from the end.
// Each record has the same stride. The caller owns the memory.
class BlockWriter {
    std::uint8_t* data_{};
    std::size_t capacity_{}, used_{};
    std::uint16_t vertices_{}, strips_{};
    bool failed_{};

    bool reject() {
        failed_ = true;
        return false;
    }

public:
    void reset(void* data, std::size_t capacity) {
        data_ = static_cast<std::uint8_t*>(data);
        capacity_ = capacity;
        used_ = vertices_ = strips_ = 0;
        failed_ = !data || capacity < 32;
    }

    // A short strip contributes no triangles. It still consumes its records.
    bool begin(Primitive primitive, std::uint32_t vertices) {
        if (failed_ || !data_ || !vertices || vertices > 65535u - vertices_) {
            return reject();
        }
        if (primitive == Primitive::Triangles) {
            if (vertices_ || vertices % 3) {
                return reject();
            }
        } else if (primitive == Primitive::TriangleStrip) {
            if ((vertices_ && !strips_) || capacity_ - used_ < 6u + 2u * strips_) {
                return reject();
            }
            const auto length = std::uint16_t(vertices);
            ++strips_;
            std::memcpy(data_ + capacity_ - 4 - 2 * strips_, &length, 2);
        } else {
            return reject();
        }
        vertices_ = std::uint16_t(vertices_ + vertices);
        return true;
    }

    std::uint8_t* reserve(std::size_t bytes) {
        if (failed_ || !vertices_ || !bytes || bytes > capacity_ - used_ - 4 - 2 * strips_) {
            reject();
            return nullptr;
        }
        auto* dst = data_ + used_;
        used_ += bytes;
        return dst;
    }

    // Return the byte count to copy, rounded up to 32. Zero means failure.
    // Always reset before starting another block.
    std::size_t finish() {
        if (failed_ || !vertices_ || !used_ || used_ % vertices_) {
            reject();
            return 0;
        }
        const std::size_t tail = 4u + 2u * strips_;
        const std::size_t pad = (0u - used_ - tail) & 31u;
        if (pad > capacity_ - used_ - tail) {
            reject();
            return 0;
        }
        const std::uint16_t fields[] = {vertices_, strips_};
        std::memcpy(data_ + capacity_ - 4, fields, sizeof fields);
        std::memset(data_ + used_, 0, pad);
        std::memmove(data_ + used_ + pad, data_ + capacity_ - tail, tail);
        data_ = nullptr;
        const auto size = used_ + pad + tail;
        vertices_ = strips_ = 0;
        return size;
    }
};

// A borrowed view. Keep the bytes immutable and alive until the last use.
// Reopen a copy to bind its own strip table.
class Block {
    const std::uint8_t* end_{};
    std::uint32_t indices_{};
    std::uint16_t vertices_{}, strips_{};

    std::uint32_t length(unsigned i) const { return detail::read16(end_ - 2 * (i + 1)); }

public:
    static Block open(const void* memory, std::size_t bytes, std::size_t stride) {
        if (!memory || bytes < 32 || (bytes & 31u) || !stride) {
            return {};
        }
        Block b;
        b.end_ = static_cast<const std::uint8_t*>(memory) + bytes - 4;
        b.vertices_ = detail::read16(b.end_);
        b.strips_ = detail::read16(b.end_ + 2);
        const std::size_t tail = 4u + 2u * b.strips_;
        if (!b.vertices_ || tail > bytes || stride > (bytes - tail) / b.vertices_) {
            return {};
        }
        const auto payload = stride * b.vertices_;
        if (bytes - tail - payload >= 32) {
            return {};
        }
        if (!b.strips_) {
            if (b.vertices_ % 3) {
                return {};
            }
            b.indices_ = b.vertices_;
        } else {
            unsigned remaining = b.vertices_;
            for (unsigned i = 0; i < b.strips_; ++i) {
                const auto n = b.length(i);
                if (!n || n > remaining) {
                    return {};
                }
                remaining -= n;
                b.indices_ += indexCount(Primitive::TriangleStrip, n);
            }
            if (remaining) {
                return {};
            }
        }
        return b;
    }

    explicit operator bool() const { return vertices_ != 0; }
    std::uint32_t vertices() const { return vertices_; }
    std::uint32_t strips() const { return strips_; }
    std::uint32_t indices() const { return indices_; }

    bool write(std::uint32_t base, std::uint16_t* out, std::size_t capacity) const {
        if (!vertices_ || indices_ > capacity || (indices_ && !out) || base > 65536u - vertices_) {
            return false;
        }
        if (!strips_) {
            return writeIndices(Primitive::Triangles, vertices_, base, out, capacity);
        }
        for (unsigned i = 0; i < strips_; ++i) {
            const auto n = length(i);
            detail::emitStrip(out, base, n);
            base += n;
        }
        return true;
    }
};

// Byte range required by one indexed attribute. Validate this range against
// the source array before gathering. Source stride zero selects a constant.
inline bool sourceExtent(const void* data, std::size_t bytes, std::uint32_t vertices,
                         std::size_t recordStride, std::size_t offset, Index type,
                         std::size_t sourceStride, std::size_t elementBytes, std::size_t& extent) {
    if (!data || !vertices || !recordStride || !elementBytes || vertices > bytes / recordStride) {
        return false;
    }
    const unsigned width = type == Index::U8 ? 1u : 2u;
    if (width > recordStride || offset > recordStride - width) {
        return false;
    }
    const auto* src = static_cast<const std::uint8_t*>(data) + offset;
    std::size_t highest = 0;
    for (std::uint32_t i = 0; i < vertices; ++i) {
        const auto* p = src + i * recordStride;
        std::size_t index;
        switch (type) {
        case Index::U8:
            index = p[0];
            break;
        case Index::U16:
            index = detail::read16(p);
            break;
        case Index::BigEndianU16:
            index = (p[0] << 8) | p[1];
            break;
        default:
            return false;
        }
        if (index > highest) {
            highest = index;
        }
    }
    if (highest && sourceStride > (std::numeric_limits<std::size_t>::max() - elementBytes) / highest) {
        return false;
    }
    extent = highest * sourceStride + elementBytes;
    return true;
}

} // namespace citrogx::gx::geometry
