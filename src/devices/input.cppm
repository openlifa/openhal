// openhal.input: keyboards, pointers, touch screens, pens and gamepads (SPEC.md §6.10 to §6.12) -- what they give, as events of
// Linux's input layer, and what is said to them.
export module openhal.input;

import std;
export import openhal.provider;

export namespace openhal::input {

inline constexpr std::string_view kInterface = "openhal.input@0.7";
inline constexpr std::int32_t     kAxisMost = 32767;    // what a position runs to, from 0, across a display

namespace part { inline constexpr std::string_view input = "input", gamepad = "gamepad", layout = "layout", listens = "listens"; }

// One event of that layer.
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

// What a device is, of these one or several.
namespace kind {
inline constexpr std::uint32_t keyboard = 1, pointer = 2, touch = 4, pen = 8, gamepad = 16;
inline constexpr std::uint32_t heard = keyboard | pointer | touch | pen;    // where the user says nothing of it (§6.24)
}

// Provider → user, for each device after the message that says it is there.
struct Capabilities {
    static constexpr std::uint32_t kNumber = 64;
    std::uint32_t              device { 0 }, kinds { 0 };
    std::uint32_t              display { 0 };          // the one it is bound to, or 0
    std::vector<std::uint32_t> axes;                   // three each: code, least, most
    static void members(auto& m, auto&& f) { f(m.device, m.kinds, m.display, m.axes); }
};
struct Report {
    static constexpr std::uint32_t kNumber = 65;
    std::uint32_t              device { 0 };
    std::uint64_t              when { 0 };
    std::vector<std::uint64_t> events;                 // `Event::packed`, of one time and whole
    static void members(auto& m, auto&& f) { f(m.device, m.when, m.events); }
};
struct Effect {                                        // user → provider
    static constexpr std::uint32_t kNumber = 66;
    std::uint32_t device { 0 }, lamps { 0 }, strong { 0 }, weak { 0 }, milliseconds { 0 };
    static void members(auto& m, auto&& f) { f(m.device, m.lamps, m.strong, m.weak, m.milliseconds); }
};
struct Layout {
    static constexpr std::uint32_t kNumber = 67;
    std::string                name;
    bool                       first { true };
    std::vector<std::uint64_t> keys;                   // `Event`s: code, level, character
    static void members(auto& m, auto&& f) { f(m.name, m.first, m.keys); }
};

struct Listens {                                       // user → provider: of these kinds from now on
    static constexpr std::uint32_t kNumber = 68;
    std::uint32_t kinds { kind::heard };
    static void members(auto& m, auto&& f) { f(m.kinds); }
};

using Own = std::variant<Capabilities, Report, Effect, Layout, Listens>;
using Message = wire::Join<provider::Common, Own>;    // of a connection that carries input alone

std::vector<std::byte> encode(const Message& message);
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

}  // namespace openhal::input

module :private;

namespace openhal::input {

std::vector<std::byte> encode(const Message& message) { return wire::encode(message); }
std::expected<Message, std::string> decode(std::span<const std::byte> bytes) { return wire::decode<Message>(bytes); }

}  // namespace openhal::input
