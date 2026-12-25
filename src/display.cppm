// openhal.display: displays and input across a boundary (SPEC.md §6) -- what a provider and whoever draws and is typed to say
// to each other, and how it is written as bytes.
//
// Pictures are not among these messages: they lie in memory both sides map. A handle a message carries travels beside it and
// is not part of these values (`handles_of`).
export module openhal.display;

import std;

export namespace openhal::display {

inline constexpr std::uint32_t    kProtocol = 1;
inline constexpr std::size_t      kMaxMessage = 4096;
inline constexpr std::size_t      kMostHandles = 8;            // beside one message
inline constexpr std::uint32_t    kAskedFor = 1u << 31;        // the first number of a display its user asks for
inline constexpr std::uint32_t    kDensity = 120;              // one device pixel a logical one
inline constexpr std::int32_t     kAxisMost = 32767;           // what a position runs to, from 0, across a display
inline constexpr std::string_view kInterface = "openhal.display@0.7";

// The parts a provider states (§6.3).
namespace part {
inline constexpr std::string_view display = "display", hosted = "hosted", input = "input", gamepad = "gamepad", pointers = "pointers",
                                  layout = "layout", text = "text", exchange = "exchange", drop = "drop", pick = "pick";
}

enum class Kind : std::uint8_t { physical, hosted, virtual_, remote };
constexpr std::string_view name_of(Kind k) {
    switch (k) {
        case Kind::physical: return "physical";
        case Kind::hosted:   return "hosted";
        case Kind::virtual_: return "virtual";
        case Kind::remote:   return "remote";
    }
    return "virtual";
}

// Device pixels, and thousandths of a picture a second (0: not known).
struct Mode {
    std::uint32_t width { 0 }, height { 0 }, refresh { 0 };
    bool operator==(const Mode&) const = default;
    constexpr std::uint64_t packed() const { return std::uint64_t{width & 0xffff} << 48 | std::uint64_t{height & 0xffff} << 32 | refresh; }
    static constexpr Mode of(std::uint64_t p) {
        return {static_cast<std::uint32_t>(p >> 48), static_cast<std::uint32_t>(p >> 32 & 0xffff), static_cast<std::uint32_t>(p)};
    }
};

// Pixels from the top left.
struct Rect {
    std::int32_t x { 0 }, y { 0 }, width { 0 }, height { 0 };
    bool operator==(const Rect&) const = default;
};
std::vector<std::uint32_t> packed(std::span<const Rect> rects);
// Whole rectangles only: what is left over is none.
std::vector<Rect> rects_of(std::span<const std::uint32_t> numbers);

// One event of Linux's input layer (§6.2).
struct Event {
    std::uint16_t type { 0 }, code { 0 };
    std::int32_t  value { 0 };
    bool operator==(const Event&) const = default;
    constexpr std::uint64_t packed() const { return std::uint64_t{type} << 48 | std::uint64_t{code} << 32 | static_cast<std::uint32_t>(value); }
    static constexpr Event of(std::uint64_t p) {
        return {static_cast<std::uint16_t>(p >> 48), static_cast<std::uint16_t>(p >> 32), static_cast<std::int32_t>(static_cast<std::uint32_t>(p))};
    }
};
// The numbers of that layer this specification names.
namespace ev {
inline constexpr std::uint16_t key = 1, rel = 2, abs = 3;                                         // types
inline constexpr std::uint16_t rel_x = 0, rel_y = 1, rel_hwheel = 6, rel_wheel = 8, rel_wheel_hi = 11, rel_hwheel_hi = 12;
inline constexpr std::uint16_t abs_x = 0, abs_y = 1, abs_z = 2, abs_rx = 3, abs_ry = 4, abs_rz = 5, abs_hat_x = 16, abs_hat_y = 17,
                               abs_pressure = 24, abs_tilt_x = 26, abs_tilt_y = 27, abs_slot = 47, abs_touch_x = 53, abs_touch_y = 54,
                               abs_tracking = 57, abs_touch_pressure = 58;
inline constexpr std::uint16_t left = 0x110, right = 0x111, middle = 0x112, side = 0x113, extra = 0x114;
inline constexpr std::uint16_t here = 0x146, pen = 0x140, eraser = 0x141, touch = 0x14a, stylus = 0x14b, stylus2 = 0x14c;    // `here`: BTN_TOOL_MOUSE
}

// Provider → user.
struct Hello {
    std::uint32_t            protocol { kProtocol };
    std::vector<std::string> parts;
    std::uint64_t            memory_unit { 4096 };     // shared memory is a multiple of this
};
struct Refused { std::vector<std::string> reasons; };  // in the place of a hello
struct Ended { std::string reason; };                  // nothing more is done
// One there is, or one that is other than it was.
struct Display {
    std::uint32_t              id { 0 };
    Kind                       kind { Kind::physical };
    std::string                name;
    std::uint32_t              width_mm { 0 }, height_mm { 0 };
    std::uint32_t              turned { 0 };           // how the panel is mounted: 0, 90, 180, 270
    std::uint32_t              density { kDensity };   // 120ths of a device pixel for a logical one
    std::uint64_t              mode { 0 };
    std::vector<std::uint64_t> modes;
};
struct Gone { std::uint32_t id { 0 }; std::string reason; };

// User → provider.
struct Take { std::uint32_t display { 0 }; std::uint64_t mode { 0 }; };
struct Leave { std::uint32_t display { 0 }; };
struct Memory { std::uint32_t id { 0 }; std::uint64_t bytes { 0 }; };          // + the memory file
struct Forget { std::uint32_t id { 0 }; };
struct Frame {
    std::uint32_t              display { 0 };
    std::uint64_t              number { 0 };
    std::uint32_t              memory { 0 };
    std::uint64_t              offset { 0 };
    std::uint32_t              stride { 0 }, width { 0 }, height { 0 };
    std::vector<std::uint32_t> changed;                                        // `packed` rectangles; none: all of it
};
struct Shown { std::uint32_t display { 0 }; std::uint64_t number { 0 }, when { 0 }; };    // provider → user
struct Pointer {
    std::uint32_t display { 0 };
    std::string   name;                                                        // one of the system's, or
    std::uint32_t memory { 0 };                                                // a picture; neither: none is shown
    std::uint64_t offset { 0 };
    std::uint32_t width { 0 }, height { 0 }, hot_x { 0 }, hot_y { 0 };
};
struct Point { std::uint32_t display { 0 }, x { 0 }, y { 0 }; };

// Provider → user.
namespace kind { inline constexpr std::uint32_t keyboard = 1, pointer = 2, touch = 4, pen = 8, gamepad = 16; }
struct Device {
    std::uint32_t              id { 0 };
    std::string                name;
    std::uint32_t              display { 0 }, kinds { 0 };
    std::vector<std::uint32_t> axes;                                           // three each: code, least, most
};
struct Report { std::uint32_t device { 0 }; std::uint64_t when { 0 }; std::vector<std::uint64_t> events; };
struct Effect { std::uint32_t device { 0 }, lamps { 0 }, strong { 0 }, weak { 0 }, milliseconds { 0 }; };    // user → provider
struct Layout { std::string name; bool first { true }; std::vector<std::uint64_t> keys; };    // `Event`s: code, level, character

// A display of the system beneath (§6.9).
struct Open {
    std::uint32_t display { kAskedFor };
    std::string   title;
    std::uint32_t width { 0 }, height { 0 };
    bool          framed { true };
    std::uint32_t beside { 0 }, x { 0 }, y { 0 };                              // upon another, two's complement
};
struct Shut { std::uint32_t display { 0 }; };
struct Asked { std::uint32_t display { 0 }; };                                 // provider → user: a person closes it
namespace is { inline constexpr std::uint32_t typed_to = 1, seen = 2, maximised = 4, whole_screen = 8, put_away = 16, before_others = 32; }
struct State { std::uint32_t display { 0 }, flags { 0 }; };                    // provider → user
struct Set {
    std::uint32_t display { 0 };
    std::string   title;
    std::uint32_t flags { 0 }, least_width { 0 }, least_height { 0 }, most_width { 0 }, most_height { 0 };
};
namespace area { inline constexpr std::uint32_t move = 0, top_left = 1, top = 2, top_right = 3, right = 4, bottom_right = 5, bottom = 6,
                                                bottom_left = 7, left = 8, put_away = 9, maximise = 10, close = 11; }
struct Areas { std::uint32_t display { 0 }; std::vector<std::uint32_t> areas; };    // five each: what, and a rectangle
struct Menu { std::uint32_t display { 0 }, x { 0 }, y { 0 }; };
struct Hold { std::uint32_t display { 0 }; bool pointer { false }, keys { false }; };

// What passes between the two systems (§6.10).
enum class Purpose : std::uint8_t { text, secret, number, address, lines };
struct Typing {
    std::uint32_t display { 0 };
    bool          wanted { false };
    std::uint32_t x { 0 }, y { 0 }, width { 0 }, height { 0 };
    Purpose       purpose { Purpose::text };
};
struct Text { std::uint32_t display { 0 }; bool typed { true }; std::string text; std::uint32_t begin { 0 }, end { 0 }; };
enum class Place : std::uint8_t { clipboard, over };
struct Offer {
    Place                    place { Place::clipboard };
    std::uint64_t            number { 0 };
    std::uint32_t            display { 0 }, x { 0 }, y { 0 };
    bool                     dropped { false };
    std::vector<std::string> types;
};
struct Ask { std::uint64_t number { 0 }; std::string type; };
struct Give { std::uint64_t number { 0 }; std::string type; bool there { false }; std::uint64_t bytes { 0 }; };    // + the file, where it is there
struct Files { std::uint64_t number { 0 }; std::vector<std::string> names; bool more { false }; };                   // + a handle for each
enum class What : std::uint8_t { file, files, directory, save };
struct Pick {
    std::uint64_t            number { 0 };
    std::uint32_t            display { 0 };
    What                     what { What::file };
    std::string              title, name;
    std::vector<std::string> endings;
};
enum class Known : std::uint8_t { unknown, no, yes };
struct Looks { Known dark { Known::unknown }, still { Known::unknown }; };

// The order is the wire's: a message's number is its place here, from 1. New ones are added at the end.
using Message = std::variant<Hello, Refused, Ended, Display, Gone, Take, Leave, Memory, Forget, Frame, Shown, Pointer, Point, Device, Report, Effect,
                             Layout, Open, Shut, Asked, State, Set, Areas, Menu, Hold, Typing, Text, Offer, Ask, Give, Files, Pick, Looks>;

// How many handles travel beside a message.
std::size_t handles_of(const Message& message);

std::vector<std::byte> encode(const Message& message);
// The error says why the bytes are not a message; nothing in them is trusted.
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

// Whether a picture lies within a memory of so many bytes, and is one: a provider asks before it reads (§6.11).
bool lies_within(std::uint64_t memory, std::uint64_t offset, std::uint32_t stride, std::uint32_t width, std::uint32_t height);

}  // namespace openhal::display

module :private;

import openhal.wire;

namespace openhal::display {
template <class E, E Last> struct From0 { static constexpr E first {}, last { Last }; };
}
template <> struct openhal::wire::Range<openhal::display::Kind> : openhal::display::From0<openhal::display::Kind, openhal::display::Kind::remote> {};
template <> struct openhal::wire::Range<openhal::display::Purpose> : openhal::display::From0<openhal::display::Purpose, openhal::display::Purpose::lines> {};
template <> struct openhal::wire::Range<openhal::display::Place> : openhal::display::From0<openhal::display::Place, openhal::display::Place::over> {};
template <> struct openhal::wire::Range<openhal::display::What> : openhal::display::From0<openhal::display::What, openhal::display::What::save> {};
template <> struct openhal::wire::Range<openhal::display::Known> : openhal::display::From0<openhal::display::Known, openhal::display::Known::yes> {};

namespace openhal::display {

namespace {

// The members of each message in the wire's order, for writing and for reading.
template <class T, class F>
void members(T& m, F&& f) {
    using M = std::remove_const_t<T>;
    if constexpr (std::is_same_v<M, Hello>) f(m.protocol, m.parts, m.memory_unit);
    else if constexpr (std::is_same_v<M, Refused>) f(m.reasons);
    else if constexpr (std::is_same_v<M, Ended>) f(m.reason);
    else if constexpr (std::is_same_v<M, Display>) f(m.id, m.kind, m.name, m.width_mm, m.height_mm, m.turned, m.density, m.mode, m.modes);
    else if constexpr (std::is_same_v<M, Gone>) f(m.id, m.reason);
    else if constexpr (std::is_same_v<M, Take>) f(m.display, m.mode);
    else if constexpr (std::is_same_v<M, Memory>) f(m.id, m.bytes);
    else if constexpr (std::is_same_v<M, Forget>) f(m.id);
    else if constexpr (std::is_same_v<M, Frame>) f(m.display, m.number, m.memory, m.offset, m.stride, m.width, m.height, m.changed);
    else if constexpr (std::is_same_v<M, Shown>) f(m.display, m.number, m.when);
    else if constexpr (std::is_same_v<M, Pointer>) f(m.display, m.name, m.memory, m.offset, m.width, m.height, m.hot_x, m.hot_y);
    else if constexpr (std::is_same_v<M, Point> || std::is_same_v<M, Menu>) f(m.display, m.x, m.y);
    else if constexpr (std::is_same_v<M, Device>) f(m.id, m.name, m.display, m.kinds, m.axes);
    else if constexpr (std::is_same_v<M, Report>) f(m.device, m.when, m.events);
    else if constexpr (std::is_same_v<M, Effect>) f(m.device, m.lamps, m.strong, m.weak, m.milliseconds);
    else if constexpr (std::is_same_v<M, Layout>) f(m.name, m.first, m.keys);
    else if constexpr (std::is_same_v<M, Open>) f(m.display, m.title, m.width, m.height, m.framed, m.beside, m.x, m.y);
    else if constexpr (std::is_same_v<M, State>) f(m.display, m.flags);
    else if constexpr (std::is_same_v<M, Set>) f(m.display, m.title, m.flags, m.least_width, m.least_height, m.most_width, m.most_height);
    else if constexpr (std::is_same_v<M, Areas>) f(m.display, m.areas);
    else if constexpr (std::is_same_v<M, Hold>) f(m.display, m.pointer, m.keys);
    else if constexpr (std::is_same_v<M, Typing>) f(m.display, m.wanted, m.x, m.y, m.width, m.height, m.purpose);
    else if constexpr (std::is_same_v<M, Text>) f(m.display, m.typed, m.text, m.begin, m.end);
    else if constexpr (std::is_same_v<M, Offer>) f(m.place, m.number, m.display, m.x, m.y, m.dropped, m.types);
    else if constexpr (std::is_same_v<M, Ask>) f(m.number, m.type);
    else if constexpr (std::is_same_v<M, Give>) f(m.number, m.type, m.there, m.bytes);
    else if constexpr (std::is_same_v<M, Files>) f(m.number, m.names, m.more);
    else if constexpr (std::is_same_v<M, Pick>) f(m.number, m.display, m.what, m.title, m.name, m.endings);
    else if constexpr (std::is_same_v<M, Looks>) f(m.dark, m.still);
    else f(m.display);
}

}  // namespace

std::vector<std::byte> encode(const Message& message) {
    return wire::encode(message, [](const auto& m, auto&& f) { members(m, f); });
}

std::expected<Message, std::string> decode(std::span<const std::byte> bytes) {
    return wire::decode<Message>(bytes, [](auto& m, auto&& f) { members(m, f); });
}

std::size_t handles_of(const Message& message) {
    if (std::holds_alternative<Memory>(message)) return 1;
    if (const auto* give = std::get_if<Give>(&message)) return give->there ? 1 : 0;
    if (const auto* files = std::get_if<Files>(&message)) return files->names.size();
    return 0;
}

std::vector<std::uint32_t> packed(std::span<const Rect> rects) {
    std::vector<std::uint32_t> out;
    out.reserve(rects.size() * 4);
    for (const auto& r : rects)
        for (const auto v : {r.x, r.y, r.width, r.height}) out.push_back(static_cast<std::uint32_t>(v));
    return out;
}

std::vector<Rect> rects_of(std::span<const std::uint32_t> numbers) {
    std::vector<Rect> out;
    for (std::size_t i = 0; i + 4 <= numbers.size(); i += 4) {
        const auto at = [&](std::size_t k) { return static_cast<std::int32_t>(numbers[i + k]); };
        out.push_back({at(0), at(1), at(2), at(3)});
    }
    return out;
}

bool lies_within(std::uint64_t memory, std::uint64_t offset, std::uint32_t stride, std::uint32_t width, std::uint32_t height) {
    if (width == 0 || height == 0 || width > 16384 || height > 16384 || stride < width * 4 || stride % 4 != 0 || offset % 4 != 0 || stride > 1u << 20) return false;
    const auto bytes = std::uint64_t{stride} * (height - 1) + width * 4;
    return offset <= memory && bytes <= memory - offset;
}

}  // namespace openhal::display
