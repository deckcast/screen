// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/display_output.hpp>

#include <drm_fourcc.h>
#include <fcntl.h>
#include <poll.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <utility>
#include <vector>

#include "drm_device.hpp"

namespace dc::screen {

using namespace drm;

namespace {

/// The number of cards that the search looks at.
constexpr int kCards = 8;
/// The longest wait for the TV to show a frame, in milliseconds. After it the player continues.
constexpr int kFlipWait = 200;
/// ui::Color in memory: red is the first byte.
constexpr u32 kColorFormat = DRM_FORMAT_XBGR8888;
/// The format that each display accepts: blue is the first byte.
constexpr u32 kFallbackFormat = DRM_FORMAT_XRGB8888;

/// Gives the refresh rate of a mode. The clock is in kHz.
f64 refresh_of(const drmModeModeInfo& m) noexcept {
    return m.htotal > 0 && m.vtotal > 0 ? m.clock * 1000.0 / (static_cast<f64>(m.htotal) * m.vtotal) : m.vrefresh;
}

/// Copies the rows of a plane.
void copy_plane(const u8* from, usize from_stride, u8* to, usize to_stride, usize width, usize height) noexcept {
    for (usize y = 0; y < height; ++y) {
        std::memcpy(to + y * to_stride, from + y * from_stride, width);
    }
}

/// Swaps red and blue in the rows of a picture.
void copy_swapped(const std::vector<ui::Color>& from, PixelSize size, u8* to, usize to_stride) noexcept {
    for (int y = 0; y < size.height; ++y) {
        const ui::Color* const row = from.data() + static_cast<ssize>(y) * size.width;
        auto* const out = reinterpret_cast<u32*>(to + static_cast<usize>(y) * to_stride);
        std::transform(row, row + size.width, out, [](ui::Color c) {
            return 0xFF000000U | static_cast<u32>(c.r) << 16 | static_cast<u32>(c.g) << 8 | c.b;
        });
    }
}

/// Gives the name of a color matrix in the DRM interface.
const char* encoding_name(media::VideoMatrix matrix) noexcept {
    switch (matrix) {
        case media::VideoMatrix::bt601: return "ITU-R BT.601 YCbCr";
        case media::VideoMatrix::bt2020: return "ITU-R BT.2020 YCbCr";
        case media::VideoMatrix::bt709: break;
    }
    return "ITU-R BT.709 YCbCr";
}

/// A plane of the display hardware, and the two buffers that it shows by turns.
struct Slot {
    u32 plane{0};
    Properties properties;
    std::vector<u32> formats;
    std::array<std::unique_ptr<Buffer>, 2> buffers;
    usize front{0};  ///< The buffer that shows after the next commit.
    usize shown{0};  ///< The buffer that was in the last commit. The display can read it, so nobody writes to it.

    const LayerSource* source{nullptr};  ///< The picture in the front buffer, or nullptr.
    PixelRect area;                      ///< Where it shows. It is empty when the plane is off.
    u64 encoding{0};                     ///< The color matrix of a video.
    u64 range{0};                        ///< The color range of a video.

    /// Tells if the plane accepts a format.
    [[nodiscard]] bool accepts(u32 format) const {
        return std::find(formats.begin(), formats.end(), format) != formats.end();
    }
};

/// What the hardware must do for a frame, without the pixels. A check is necessary only when it changes.
struct Arrangement {
    /// One plane.
    struct Entry {
        u32 format{0};
        PixelSize size;
        PixelRect area;
        /// Compares all fields.
        friend bool operator==(const Entry&, const Entry&) = default;
    };
    std::vector<Entry> entries;
    /// Compares the entries.
    friend bool operator==(const Arrangement&, const Arrangement&) = default;
};

}  // namespace

/// The display and its state.
struct DisplayOutput::Impl {
    File file;  ///< The first member, because all others need it until they are gone.
    ModeLimit limit;
    u32 connector{0};
    u32 crtc{0};
    drmModeModeInfo mode{};
    u32 mode_blob{0};
    Properties connector_properties;
    Properties crtc_properties;
    std::vector<Slot> slots;  ///< The planes from the bottom to the top.
    std::vector<ui::Color> mixed;
    std::optional<Arrangement> accepted;  ///< The last arrangement that the hardware accepted.
    std::optional<Arrangement> refused;   ///< The last arrangement that the hardware refused.
    bool needs_modeset{true};
    bool flip_pending{false};
    DisplayStats stats;

    /// Frees the mode. The file closes last, and then the kernel turns the display off.
    ~Impl() {
        wait_flip();
        if (mode_blob != 0) {
            drmModeDestroyPropertyBlob(file.get(), mode_blob);
        }
    }

    /// Opens one card, and finds its TV and its planes.
    static Result<std::unique_ptr<Impl>> open_card(int number, const ModeLimit& limit);
    /// Reads the TV, and selects the mode.
    Result<void> choose(const drmModeConnector& tv);
    /// Finds the planes of the display, in their order.
    Result<void> find_planes(int crtc_index);

    /// Gives the size of the mode.
    [[nodiscard]] PixelSize size() const noexcept { return {mode.hdisplay, mode.vdisplay}; }

    /// Waits for the last frame to be on the screen.
    void wait_flip();
    /// Gives a buffer that the display does not read.
    Result<Buffer*> back_buffer(Slot& slot, u32 width, u32 height, u32 format, BufferKind kind);
    /// Tells which planes the layers need, or nothing when they cannot have one plane each.
    [[nodiscard]] std::optional<Arrangement> arrange(std::span<const Layer> layers) const;
    /// Puts the picture of a layer into its plane.
    Result<void> fill(Slot& slot, const Layer& layer, u32 format);
    /// Mixes the layers into the lowest plane.
    Result<void> fill_mixed(std::span<const Layer> layers);
    /// Sends the state of all planes to the hardware. A test changes nothing. Returns 0 or an error of errno.
    int commit(bool test);
};

/// Copies the properties that do not change.
Result<std::unique_ptr<DisplayOutput::Impl>> DisplayOutput::Impl::open_card(int number, const ModeLimit& limit) {
    auto impl = std::make_unique<Impl>();
    Impl& d = *impl;
    d.limit = limit;
    d.file = File(::open(("/dev/dri/card" + std::to_string(number)).c_str(), O_RDWR | O_CLOEXEC));
    const int fd = d.file.get();
    if (!d.file || drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0 ||
        drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0) {
        return fail(ErrorCode::not_found, "There is no display");
    }
    const ResourcesPtr resources(drmModeGetResources(fd));
    for (int c = 0; resources && c < resources->count_connectors; ++c) {
        const ConnectorPtr tv(drmModeGetConnector(fd, resources->connectors[c]));
        if (!tv || tv->connection == DRM_MODE_DISCONNECTED || tv->count_modes == 0) {
            continue;
        }
        u32 possible = 0;
        for (int e = 0; e < tv->count_encoders; ++e) {
            const EncoderPtr encoder(drmModeGetEncoder(fd, tv->encoders[e]));
            possible |= encoder ? encoder->possible_crtcs : 0;
        }
        for (int i = 0; i < resources->count_crtcs; ++i) {
            if ((possible >> i & 1U) == 0) {
                continue;
            }
            d.connector = tv->connector_id;
            d.crtc = resources->crtcs[i];
            d.connector_properties = Properties::read(fd, d.connector, DRM_MODE_OBJECT_CONNECTOR);
            d.crtc_properties = Properties::read(fd, d.crtc, DRM_MODE_OBJECT_CRTC);
            if (auto found = d.find_planes(i); !found.ok()) {
                return found.error();
            }
            if (auto chosen = d.choose(*tv); !chosen.ok()) {
                return chosen.error();
            }
            return impl;
        }
    }
    return fail(ErrorCode::not_found, "No TV is connected");
}

/// Uses the rules of choose_mode().
Result<void> DisplayOutput::Impl::choose(const drmModeConnector& tv) {
    std::vector<DisplayMode> modes;
    for (int i = 0; i < tv.count_modes; ++i) {
        const drmModeModeInfo& m = tv.modes[i];
        modes.push_back({{m.hdisplay, m.vdisplay},
                         refresh_of(m),
                         (m.type & DRM_MODE_TYPE_PREFERRED) != 0,
                         (m.flags & DRM_MODE_FLAG_INTERLACE) != 0});
    }
    const auto best = choose_mode(modes, limit);
    if (!best) {
        return fail(ErrorCode::not_found, "The TV has no picture format");
    }
    mode = tv.modes[*best];
    if (mode_blob != 0) {
        drmModeDestroyPropertyBlob(file.get(), std::exchange(mode_blob, 0));
    }
    if (drmModeCreatePropertyBlob(file.get(), &mode, sizeof(mode), &mode_blob) != 0) {
        return errno_error("Cannot set the picture format of the TV");
    }
    needs_modeset = true;
    accepted.reset();
    refused.reset();
    stats.connected = true;
    stats.mode = std::to_string(mode.hdisplay) + "x" + std::to_string(mode.vdisplay) + "@" +
                 std::to_string(std::lround(refresh_of(mode)));
    return {};
}

/// Sorts the overlay planes by their place, above the primary plane.
Result<void> DisplayOutput::Impl::find_planes(int crtc_index) {
    const PlaneResourcesPtr resources(drmModeGetPlaneResources(file.get()));
    std::vector<std::pair<u64, Slot>> found;
    for (u32 i = 0; resources && i < resources->count_planes; ++i) {
        const PlanePtr plane(drmModeGetPlane(file.get(), resources->planes[i]));
        if (!plane || (plane->possible_crtcs >> crtc_index & 1U) == 0) {
            continue;
        }
        Slot slot;
        slot.plane = plane->plane_id;
        slot.properties = Properties::read(file.get(), slot.plane, DRM_MODE_OBJECT_PLANE);
        const auto type = slot.properties.value("type");
        if (type == static_cast<u64>(DRM_PLANE_TYPE_CURSOR)) {
            continue;
        }
        slot.formats.assign(plane->formats, plane->formats + plane->count_formats);
        const u64 order =
            type == static_cast<u64>(DRM_PLANE_TYPE_PRIMARY) ? 0 : 1 + slot.properties.value("zpos").value_or(i);
        found.emplace_back(order, std::move(slot));
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (found.empty() || found.front().first != 0) {
        return fail(ErrorCode::unsupported, "The display has no main plane");
    }
    for (auto& [order, slot] : found) {
        slots.push_back(std::move(slot));
    }
    return {};
}

/// Reads the events until the event of the frame comes.
void DisplayOutput::Impl::wait_flip() {
    drmEventContext events{};
    events.version = 2;
    events.page_flip_handler = [](int, unsigned, unsigned, unsigned, void* self) {
        static_cast<Impl*>(self)->flip_pending = false;
    };
    while (flip_pending) {
        pollfd waiting{file.get(), POLLIN, 0};
        if (::poll(&waiting, 1, kFlipWait) <= 0 || drmHandleEvent(file.get(), &events) != 0) {
            flip_pending = false;  // A TV that is off can stop the events. The next commit tells if there is a problem.
        }
    }
}

/// Makes a new buffer only when the size or the format changes.
Result<Buffer*> DisplayOutput::Impl::back_buffer(Slot& slot, u32 width, u32 height, u32 format, BufferKind kind) {
    std::unique_ptr<Buffer>& back = slot.buffers[1 - slot.shown];
    if (!back || !back->is(width, height, format)) {
        back.reset();
        auto made = Buffer::create(file.get(), width, height, format, kind);
        if (!made.ok()) {
            return made.error();
        }
        back = std::move(made).value();
    }
    return back.get();
}

/// Uses the video size for YUV planes, because the hardware scales them, and the place for all other pictures.
std::optional<Arrangement> DisplayOutput::Impl::arrange(std::span<const Layer> layers) const {
    if (layers.empty() || layers.size() > slots.size()) {
        return std::nullopt;
    }
    Arrangement out;
    for (usize i = 0; i < layers.size(); ++i) {
        const auto planes = layers[i].source->planes();
        if (planes && slots[i].accepts(DRM_FORMAT_YUV420)) {
            const PixelSize video{static_cast<int>(planes->width), static_cast<int>(planes->height)};
            out.entries.push_back({DRM_FORMAT_YUV420, video, layers[i].area});
        } else if (slots[i].accepts(kColorFormat)) {
            out.entries.push_back({kColorFormat, layers[i].area.size(), layers[i].area});
        } else {
            return std::nullopt;
        }
    }
    return out;
}

/// Copies the planes of a video, or lets the source draw. A picture that did not change stays in its buffer.
Result<void> DisplayOutput::Impl::fill(Slot& slot, const Layer& layer, u32 format) {
    const Buffer* const shown = slot.buffers[slot.front].get();
    const bool same = !layer.changed && slot.source == layer.source && slot.area.size() == layer.area.size() &&
                      shown != nullptr && shown->format() == format;
    slot.area = layer.area;
    if (same) {
        return {};
    }
    if (format == DRM_FORMAT_YUV420) {
        const media::VideoPlanes video = layer.source->planes().value_or(media::VideoPlanes{});
        auto buffer = back_buffer(slot, video.width, video.height, format, BufferKind::yuv420);
        if (!buffer.ok()) {
            return buffer.error();
        }
        for (usize p = 0; p < video.data.size(); ++p) {
            const usize width = p == 0 ? video.width : (video.width + 1) / 2;
            const usize height = p == 0 ? video.height : (video.height + 1) / 2;
            copy_plane(video.data[p], video.stride[p], buffer.value()->plane(p), buffer.value()->stride(p), width,
                       height);
        }
        slot.encoding = slot.properties.choice("COLOR_ENCODING", encoding_name(video.matrix)).value_or(0);
        slot.range =
            slot.properties.choice("COLOR_RANGE", video.full_range ? "YCbCr full range" : "YCbCr limited range")
                .value_or(0);
    } else {
        auto buffer = back_buffer(slot, static_cast<u32>(layer.area.width), static_cast<u32>(layer.area.height), format,
                                  BufferKind::rgb);
        if (!buffer.ok()) {
            return buffer.error();
        }
        layer.source->draw({reinterpret_cast<ui::Color*>(buffer.value()->plane(0)), layer.area.width, layer.area.height,
                            static_cast<int>(buffer.value()->stride(0) / sizeof(ui::Color))});
    }
    slot.source = layer.source;
    slot.front = 1 - slot.shown;
    return {};
}

/// Draws straight into the memory of the display when its format agrees.
Result<void> DisplayOutput::Impl::fill_mixed(std::span<const Layer> layers) {
    Slot& slot = slots.front();
    const PixelSize screen = size();
    const bool direct = slot.accepts(kColorFormat);
    auto buffer = back_buffer(slot, static_cast<u32>(screen.width), static_cast<u32>(screen.height),
                              direct ? kColorFormat : kFallbackFormat, BufferKind::rgb);
    if (!buffer.ok()) {
        return buffer.error();
    }
    Buffer& b = *buffer.value();
    if (direct) {
        mix_layers(layers, {reinterpret_cast<ui::Color*>(b.plane(0)), screen.width, screen.height,
                            static_cast<int>(b.stride(0) / sizeof(ui::Color))});
    } else {
        mixed.resize(static_cast<usize>(screen.width) * static_cast<usize>(screen.height));
        mix_layers(layers, {mixed.data(), screen.width, screen.height, screen.width});
        copy_swapped(mixed, screen, b.plane(0), b.stride(0));
    }
    for (Slot& s : slots) {
        s.area = {};
        s.source = nullptr;
        s.front = s.shown;
    }
    slot.area = {0, 0, screen.width, screen.height};
    slot.front = 1 - slot.shown;
    return {};
}

/// Makes one atomic request with all the planes.
int DisplayOutput::Impl::commit(bool test) {
    const RequestPtr request(drmModeAtomicAlloc());
    const auto set = [&request](u32 object, const Properties& properties, const char* name, u64 value) {
        if (const u32 id = properties.id(name); id != 0 && properties.writable(name)) {
            drmModeAtomicAddProperty(request.get(), object, id, value);
        }
    };
    if (needs_modeset) {
        set(connector, connector_properties, "CRTC_ID", crtc);
        set(crtc, crtc_properties, "MODE_ID", mode_blob);
        set(crtc, crtc_properties, "ACTIVE", 1);
    }
    for (usize i = 0; i < slots.size(); ++i) {
        const Slot& s = slots[i];
        const Buffer* const b = s.area.empty() ? nullptr : s.buffers[s.front].get();
        set(s.plane, s.properties, "FB_ID", b != nullptr ? b->id() : 0);
        set(s.plane, s.properties, "CRTC_ID", b != nullptr ? crtc : 0);
        if (b == nullptr) {
            continue;
        }
        // The part of the picture is in 16.16 fixed point.
        set(s.plane, s.properties, "SRC_X", 0);
        set(s.plane, s.properties, "SRC_Y", 0);
        set(s.plane, s.properties, "SRC_W", static_cast<u64>(b->width()) << 16);
        set(s.plane, s.properties, "SRC_H", static_cast<u64>(b->height()) << 16);
        set(s.plane, s.properties, "CRTC_X", static_cast<u64>(s.area.x));
        set(s.plane, s.properties, "CRTC_Y", static_cast<u64>(s.area.y));
        set(s.plane, s.properties, "CRTC_W", static_cast<u64>(s.area.width));
        set(s.plane, s.properties, "CRTC_H", static_cast<u64>(s.area.height));
        set(s.plane, s.properties, "zpos", i);
        if (b->format() == DRM_FORMAT_YUV420) {
            set(s.plane, s.properties, "COLOR_ENCODING", s.encoding);
            set(s.plane, s.properties, "COLOR_RANGE", s.range);
        }
    }
    const u32 modeset = needs_modeset ? DRM_MODE_ATOMIC_ALLOW_MODESET : 0U;
    const u32 flags = test ? DRM_MODE_ATOMIC_TEST_ONLY | modeset
                           : DRM_MODE_PAGE_FLIP_EVENT | (needs_modeset ? modeset : DRM_MODE_ATOMIC_NONBLOCK);
    if (drmModeAtomicCommit(file.get(), request.get(), flags, this) != 0) {
        return errno;
    }
    if (!test) {
        needs_modeset = false;
        flip_pending = true;
        for (Slot& s : slots) {
            s.shown = s.front;
        }
    }
    return 0;
}

// --- DisplayOutput ------------------------------------------------------------------------

/// Keeps the state.
DisplayOutput::DisplayOutput(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

/// Closes the display.
DisplayOutput::~DisplayOutput() = default;

/// Tries each card. The first error that tells more than "nothing here" wins.
Result<std::unique_ptr<DisplayOutput>> DisplayOutput::open(const ModeLimit& limit) {
    Error error = fail(ErrorCode::not_found, "There is no display");
    for (int i = 0; i < kCards; ++i) {
        auto impl = Impl::open_card(i, limit);
        if (impl.ok()) {
            return std::unique_ptr<DisplayOutput>(new DisplayOutput(std::move(impl).value()));
        }
        if (error.code == ErrorCode::not_found && impl.error().message != "There is no display") {
            error = impl.error();
        }
    }
    return error;
}

/// Asks the state.
PixelSize DisplayOutput::size() const {
    return impl_->size();
}

/// Tries one plane for each layer first. The hardware checks each new arrangement before it shows.
Result<void> DisplayOutput::present(std::span<const Layer> layers) {
    Impl& d = *impl_;
    d.wait_flip();
    const std::optional<Arrangement> arrangement = d.arrange(layers);
    bool hardware = arrangement && arrangement != d.refused;
    if (hardware) {
        for (usize i = 0; i < d.slots.size(); ++i) {
            Slot& slot = d.slots[i];
            if (i >= layers.size()) {
                slot.area = {};
                slot.source = nullptr;
            } else if (auto filled = d.fill(slot, layers[i], arrangement->entries[i].format); !filled.ok()) {
                hardware = false;  // For example, there is no memory for the buffer.
                break;
            }
        }
        if (hardware && arrangement != d.accepted) {
            hardware = d.commit(true) == 0;
        }
        (hardware ? d.accepted : d.refused) = arrangement;
    }
    if (!hardware) {
        if (auto filled = d.fill_mixed(layers); !filled.ok()) {
            return filled.error();
        }
    }
    if (const int error = d.commit(false); error != 0) {
        for (Slot& s : d.slots) {
            s.source = nullptr;
            s.front = s.shown;
        }
        errno = error;
        return errno_error("The display did not show the picture");
    }
    ++(hardware ? d.stats.hardware_frames : d.stats.mixed_frames);
    return {};
}

/// Sleeps when no frame waits.
void DisplayOutput::wait_frame() {
    Impl& d = *impl_;
    if (d.flip_pending) {
        d.wait_flip();
    } else {
        std::this_thread::sleep_for(std::chrono::duration<f64>(1.0 / std::max(24.0, refresh_of(d.mode))));
    }
}

/// Reads the state that the kernel already has, because a new question to the TV takes many frames.
Result<void> DisplayOutput::check_connection() {
    Impl& d = *impl_;
    const ConnectorPtr current(drmModeGetConnectorCurrent(d.file.get(), d.connector));
    if (!current) {
        return errno_error("Cannot read the state of the display");
    }
    const bool connected = current->connection != DRM_MODE_DISCONNECTED;
    if (!connected || d.stats.connected) {
        d.stats.connected = connected;
        return {};
    }
    const ConnectorPtr tv(drmModeGetConnector(d.file.get(), d.connector));
    if (!tv || tv->count_modes == 0) {
        return {};  // The TV is not ready. The next call tries again.
    }
    const PixelSize before = d.size();
    d.wait_flip();
    if (auto chosen = d.choose(*tv); !chosen.ok()) {
        return chosen.error();
    }
    // A new size needs new pictures, and the player makes them because size() changed.
    if (d.size() == before) {
        if (const int error = d.commit(false); error != 0) {
            errno = error;
            return errno_error("Cannot start the new TV");
        }
    }
    return {};
}

/// Gives the numbers.
const DisplayStats& DisplayOutput::stats() const noexcept {
    return impl_->stats;
}

}  // namespace dc::screen
