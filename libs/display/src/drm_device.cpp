// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "drm_device.hpp"

#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace dc::screen::drm {

/// Adds the text of the system.
Error errno_error(const std::string& what) {
    return fail(ErrorCode::io, what + ": " + std::strerror(errno));
}

/// Closes the descriptor.
File::~File() {
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

/// Swaps the descriptors.
File& File::operator=(File&& other) noexcept {
    fd_ = std::exchange(other.fd_, fd_);
    return *this;
}

/// Asks for the details of each property.
Properties Properties::read(int fd, u32 object, u32 type) {
    Properties out;
    const std::unique_ptr<drmModeObjectProperties, Freer<drmModeFreeObjectProperties>> list(
        drmModeObjectGetProperties(fd, object, type));
    for (u32 i = 0; list && i < list->count_props; ++i) {
        const std::unique_ptr<drmModePropertyRes, Freer<drmModeFreeProperty>> property(
            drmModeGetProperty(fd, list->props[i]));
        if (!property) {
            continue;
        }
        Entry entry{property->prop_id, list->prop_values[i], (property->flags & DRM_MODE_PROP_IMMUTABLE) == 0, {}};
        for (int c = 0; c < property->count_enums; ++c) {
            entry.choices[property->enums[c].name] = property->enums[c].value;
        }
        out.entries_[property->name] = std::move(entry);
    }
    return out;
}

/// Looks in the map.
u32 Properties::id(const std::string& name) const {
    const auto it = entries_.find(name);
    return it != entries_.end() ? it->second.id : 0;
}

/// Looks in the map.
std::optional<u64> Properties::value(const std::string& name) const {
    const auto it = entries_.find(name);
    return it != entries_.end() ? std::optional(it->second.value) : std::nullopt;
}

/// Looks in the map of the values.
std::optional<u64> Properties::choice(const std::string& name, const std::string& value) const {
    const auto it = entries_.find(name);
    if (it == entries_.end()) {
        return std::nullopt;
    }
    const auto found = it->second.choices.find(value);
    return found != it->second.choices.end() ? std::optional(found->second) : std::nullopt;
}

/// Looks in the map.
bool Properties::writable(const std::string& name) const {
    const auto it = entries_.find(name);
    return it != entries_.end() && it->second.writable;
}

/// Allocates the memory, tells the display how the pixels are in it, and maps it.
Result<std::unique_ptr<Buffer>> Buffer::create(int fd, u32 width, u32 height, u32 format, BufferKind kind) {
    std::unique_ptr<Buffer> b(new Buffer(fd));
    b->width_ = width;
    b->height_ = height;
    b->format_ = format;
    const bool yuv = kind == BufferKind::yuv420;
    const u32 half_height = (height + 1) / 2;
    // YUV: the U and V planes are below the Y plane. Each has half the stride, so together they need half_height rows.
    drm_mode_create_dumb create{};
    create.width = yuv ? (width + 1) / 2 * 2 : width;
    create.height = yuv ? height + half_height : height;
    create.bpp = yuv ? 8 : 32;
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) != 0) {
        return errno_error("The display has no memory for a picture");
    }
    b->handle_ = create.handle;
    b->strides_[0] = create.pitch;
    if (yuv) {
        b->strides_[1] = b->strides_[2] = create.pitch / 2;
        b->offsets_[1] = create.pitch * height;
        b->offsets_[2] = b->offsets_[1] + create.pitch / 2 * half_height;
    }
    const std::array<u32, 4> handles{create.handle, yuv ? create.handle : 0, yuv ? create.handle : 0, 0};
    if (drmModeAddFB2(fd, width, height, format, handles.data(), b->strides_.data(), b->offsets_.data(), &b->id_, 0) !=
        0) {
        return errno_error("The display does not accept the picture format");
    }
    drm_mode_map_dumb map{};
    map.handle = create.handle;
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != 0) {
        return errno_error("Cannot use the memory of the display");
    }
    void* const memory =
        ::mmap(nullptr, create.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, static_cast<off_t>(map.offset));
    if (memory == MAP_FAILED) {
        return errno_error("Cannot use the memory of the display");
    }
    b->memory_ = static_cast<u8*>(memory);
    b->bytes_ = create.size;
    return b;
}

/// Frees in the opposite order.
Buffer::~Buffer() {
    if (memory_ != nullptr) {
        ::munmap(memory_, bytes_);
    }
    if (id_ != 0) {
        drmModeRmFB(fd_, id_);
    }
    if (handle_ != 0) {
        drm_mode_destroy_dumb destroy{};
        destroy.handle = handle_;
        drmIoctl(fd_, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
    }
}

}  // namespace dc::screen::drm
