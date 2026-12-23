// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Small C++ wrappers for libdrm: the objects free themselves, and errors are Results.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include <xf86drm.h>
#include <xf86drmMode.h>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dc::screen::drm {

/// Calls a free function of libdrm in the destructor of a unique_ptr.
template <auto free_function>
struct Freer {
    /// Frees the object.
    template <class T>
    void operator()(T* p) const noexcept {
        free_function(p);
    }
};

using ResourcesPtr = std::unique_ptr<drmModeRes, Freer<drmModeFreeResources>>;
using ConnectorPtr = std::unique_ptr<drmModeConnector, Freer<drmModeFreeConnector>>;
using EncoderPtr = std::unique_ptr<drmModeEncoder, Freer<drmModeFreeEncoder>>;
using PlaneResourcesPtr = std::unique_ptr<drmModePlaneRes, Freer<drmModeFreePlaneResources>>;
using PlanePtr = std::unique_ptr<drmModePlane, Freer<drmModeFreePlane>>;
using RequestPtr = std::unique_ptr<drmModeAtomicReq, Freer<drmModeAtomicFree>>;

/// Makes an error from errno.
[[nodiscard]] Error errno_error(const std::string& what);

/// A file descriptor that closes itself.
class File {
public:
    /// Takes the descriptor. -1 is no file.
    explicit File(int fd = -1) noexcept : fd_(fd) {}
    /// Closes the file.
    ~File();
    /// Takes the descriptor of the other file.
    File(File&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    /// Swaps the descriptors. The other file closes the old one.
    File& operator=(File&& other) noexcept;
    /// Gives the descriptor.
    [[nodiscard]] int get() const noexcept { return fd_; }
    /// Tells if there is a file.
    explicit operator bool() const noexcept { return fd_ >= 0; }

private:
    int fd_;
};

/// The properties of one object of the display hardware, by name.
class Properties {
public:
    /// Reads the properties of an object.
    static Properties read(int fd, u32 object, u32 type);

    /// Gives the number of a property, or 0 when the object does not have it.
    [[nodiscard]] u32 id(const std::string& name) const;
    /// Gives the value at the time of the read.
    [[nodiscard]] std::optional<u64> value(const std::string& name) const;
    /// Gives the number of a named value of a property.
    [[nodiscard]] std::optional<u64> choice(const std::string& name, const std::string& value) const;
    /// Tells if a program can change the property.
    [[nodiscard]] bool writable(const std::string& name) const;

private:
    /// One property.
    struct Entry {
        u32 id{0};
        u64 value{0};
        bool writable{true};
        std::map<std::string, u64> choices;
    };
    std::map<std::string, Entry> entries_;
};

/// How the pixels are in a buffer.
enum class BufferKind : u8 {
    rgb,     ///< 4 bytes for each pixel.
    yuv420,  ///< 8-bit planes Y, U and V in one memory block.
};

/// A picture in memory that the display hardware can read.
class Buffer {
public:
    /// Makes a buffer of a size. The format is a DRM fourcc that agrees with the kind.
    static Result<std::unique_ptr<Buffer>> create(int fd, u32 width, u32 height, u32 format, BufferKind kind);
    /// Frees the memory. The display must not use the buffer.
    ~Buffer();
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;

    /// Gives the number of the frame buffer.
    [[nodiscard]] u32 id() const noexcept { return id_; }
    /// Gives the first byte of a plane. RGB has only plane 0.
    [[nodiscard]] u8* plane(usize index) const noexcept { return memory_ + offsets_[index]; }
    /// Gives the bytes from the start of one row of a plane to the start of the next row.
    [[nodiscard]] u32 stride(usize index) const noexcept { return strides_[index]; }
    /// Tells if the buffer has this size and format.
    [[nodiscard]] bool is(u32 width, u32 height, u32 format) const noexcept {
        return width_ == width && height_ == height && format_ == format;
    }
    /// Gives the width.
    [[nodiscard]] u32 width() const noexcept { return width_; }
    /// Gives the height.
    [[nodiscard]] u32 height() const noexcept { return height_; }
    /// Gives the format.
    [[nodiscard]] u32 format() const noexcept { return format_; }

private:
    /// Keeps the file. The file must live longer than the buffer.
    explicit Buffer(int fd) noexcept : fd_(fd) {}

    int fd_;
    u32 handle_{0};
    u32 id_{0};
    u8* memory_{nullptr};
    usize bytes_{0};
    u32 width_{0};
    u32 height_{0};
    u32 format_{0};
    std::array<u32, 4> offsets_{};
    std::array<u32, 4> strides_{};
};

}  // namespace dc::screen::drm
