// openhal.gpu: a system's graphics cards over a connection (SPEC.md §11) -- what a provider and a program that uses them
// say to each other.
//
// The commands themselves are not among these messages: they lie in memory both sides map, in the format the provider
// names.
export module openhal.gpu;

import std;
export import openhal.provider;

export namespace openhal::gpu {

inline constexpr std::string_view kInterface = "openhal.gpu@0.7";
inline constexpr std::string_view kVenus = "venus";    // Vulkan's commands as Mesa's Venus writes them, which every provider takes

namespace part { inline constexpr std::string_view render = "render", compute = "compute"; }

// Provider → user, after the hello: what can be asked of it.
struct Takes {
    static constexpr std::uint32_t kNumber = 128;
    std::string                commands { kVenus };
    std::uint32_t              format { 0 };           // that format's version
    std::uint32_t              registry { 0 };         // of Khronos' registry, the version its commands are of
    std::vector<std::uint32_t> extensions;             // and the numbers of the extensions it knows, ascending
    static void members(auto& m, auto&& f) { f(m.commands, m.format, m.registry, m.extensions); }
};

// User → provider. Commands name memory by the number it was given under.
struct Commands {                                      // a few, carried out before the next message is read
    static constexpr std::uint32_t kNumber = 129;
    std::vector<std::byte> bytes;
    static void members(auto& m, auto&& f) { f(m.bytes); }
};
// Asks to be told when a ring's head has come to a position, or beyond.
struct Tell {
    static constexpr std::uint32_t kNumber = 130;
    std::uint64_t ring { 0 };
    std::uint32_t position { 0 };
    static void members(auto& m, auto&& f) { f(m.ring, m.position); }
};
struct Reached {                                       // provider → user: the position asked for
    static constexpr std::uint32_t kNumber = 131;
    std::uint64_t ring { 0 };
    std::uint32_t position { 0 };
    static void members(auto& m, auto&& f) { f(m.ring, m.position); }
};
// Asks for the file of memory a command allocated without one, by the number of its object. `memory` is the file's number from
// then on, as if the user had given it.
struct Lend {
    static constexpr std::uint32_t kNumber = 132;
    std::uint64_t object { 0 };
    std::uint32_t memory { 0 };
    static void members(auto& m, auto&& f) { f(m.object, m.memory); }
};
struct Lent {                                          // provider → user, + the memory file
    static constexpr std::uint32_t kNumber = 133;
    static constexpr std::size_t   kHandles = 1;
    std::uint32_t memory { 0 };
    std::uint64_t bytes { 0 };
    static void members(auto& m, auto&& f) { f(m.memory, m.bytes); }
};
struct Kept {                                          // in the place of Lent
    static constexpr std::uint32_t kNumber = 134;
    std::uint32_t memory { 0 };
    std::string   reason;
    static void members(auto& m, auto&& f) { f(m.memory, m.reason); }
};
// Asks to be told when what a timeline was given before this has been carried out: 0 is the connection itself, and any other
// the queue that was bound to that number when it was made. `number` is the user's own.
struct Fence {
    static constexpr std::uint32_t kNumber = 135;
    std::uint32_t timeline { 0 };
    std::uint64_t number { 0 };
    static void members(auto& m, auto&& f) { f(m.timeline, m.number); }
};
struct Signalled {                                     // provider → user: the fence asked for
    static constexpr std::uint32_t kNumber = 136;
    std::uint32_t timeline { 0 };
    std::uint64_t number { 0 };
    static void members(auto& m, auto&& f) { f(m.timeline, m.number); }
};

using Own = std::variant<Takes, Commands, Tell, Reached, Lend, Lent, Kept, Fence, Signalled>;
using Message = wire::Join<provider::Common, Own>;

// Whether a head has come to a position: both count bytes, and go on from 2^32 - 1 to 0.
constexpr bool reached(std::uint32_t head, std::uint32_t position) { return static_cast<std::int32_t>(head - position) >= 0; }

std::vector<std::byte> encode(const Message& message);
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

}  // namespace openhal::gpu

module :private;

namespace openhal::gpu {

std::vector<std::byte> encode(const Message& message) { return wire::encode(message); }
std::expected<Message, std::string> decode(std::span<const std::byte> bytes) { return wire::decode<Message>(bytes); }

}  // namespace openhal::gpu
