// openhal.gpu: a system's graphics cards over a connection (SPEC.md §11) -- what a provider and a program that uses them
// say to each other, and how it is written as bytes.
//
// The commands themselves are not among these messages: they lie in memory both sides map, in the format the provider
// names. A handle a message carries travels beside it and is not part of these values (`handles_of`).
export module openhal.gpu;

import std;

export namespace openhal::gpu {

inline constexpr std::uint32_t    kProtocol = 1;
inline constexpr std::size_t      kMaxMessage = 4096;
inline constexpr std::string_view kVenus = "venus";    // Vulkan's commands as Mesa's Venus writes them, which every provider takes

// Provider → user, first and unasked: what can be asked of it.
struct Hello {
    std::uint32_t              protocol { kProtocol };
    std::string                commands { kVenus };
    std::uint32_t              format { 0 };           // that format's version
    std::uint32_t              registry { 0 };         // of Khronos' registry, the version its commands are of
    std::vector<std::uint32_t> extensions;             // and the numbers of the extensions it knows, ascending
    std::uint64_t              memory_unit { 4096 };   // shared memory is a multiple of this
};
struct Refused { std::vector<std::string> reasons; };                           // in the place of a hello

// User → provider. Shared memory has a number of the user's choosing, not 0, by which commands name it.
struct Memory { std::uint32_t id { 0 }; std::uint64_t bytes { 0 }; };           // + the memory file
struct Forget { std::uint32_t id { 0 }; };
struct Commands { std::vector<std::byte> bytes; };                              // a few, carried out before the next message is read
// Asks to be told when a ring's head has come to a position, or beyond.
struct Tell { std::uint64_t ring { 0 }; std::uint32_t position { 0 }; };
// Asks for the file of memory a command allocated without one, by the number of its object. `id` is the file's from then on, as
// if the user had given it.
struct Lend { std::uint64_t object { 0 }; std::uint32_t id { 0 }; };
// Asks to be told when what a timeline was given before this has been carried out: 0 is the connection itself, and any other
// the queue that was bound to that number when it was made. `number` is the user's own.
struct Fence { std::uint32_t timeline { 0 }; std::uint64_t number { 0 }; };

// Provider → user.
struct Reached { std::uint64_t ring { 0 }; std::uint32_t position { 0 }; };     // the position asked for
struct Ended { std::string reason; };                                           // nothing more is carried out
struct Lent { std::uint32_t id { 0 }; std::uint64_t bytes { 0 }; };             // + the memory file
struct Kept { std::uint32_t id { 0 }; std::string reason; };                    // in the place of Lent
struct Signalled { std::uint32_t timeline { 0 }; std::uint64_t number { 0 }; }; // the fence asked for

// The order is the wire's: a message's number is its place here, from 1. New ones are added at the end.
using Message = std::variant<Hello, Refused, Memory, Forget, Commands, Tell, Reached, Ended, Lend, Lent, Kept, Fence, Signalled>;

// How many handles travel beside a message.
constexpr std::size_t handles_of(const Message& message) { return std::holds_alternative<Memory>(message) || std::holds_alternative<Lent>(message) ? 1 : 0; }

// Whether a head has come to a position: both count bytes, and go on from 2^32 - 1 to 0.
constexpr bool reached(std::uint32_t head, std::uint32_t position) {
    return static_cast<std::int32_t>(head - position) >= 0;
}

std::vector<std::byte> encode(const Message& message);
// The error says why the bytes are not a message; nothing in them is trusted.
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

}  // namespace openhal::gpu

module :private;

import openhal.wire;

namespace openhal::gpu {

namespace {

// The members of each message in the wire's order, for writing and for reading.
template <class T, class F>
void members(T& m, F&& f) {
    using M = std::remove_const_t<T>;
    if constexpr (std::is_same_v<M, Hello>) f(m.protocol, m.commands, m.format, m.registry, m.extensions, m.memory_unit);
    else if constexpr (std::is_same_v<M, Refused>) f(m.reasons);
    else if constexpr (std::is_same_v<M, Memory>) f(m.id, m.bytes);
    else if constexpr (std::is_same_v<M, Forget>) f(m.id);
    else if constexpr (std::is_same_v<M, Commands>) f(m.bytes);
    else if constexpr (std::is_same_v<M, Tell> || std::is_same_v<M, Reached>) f(m.ring, m.position);
    else if constexpr (std::is_same_v<M, Ended>) f(m.reason);
    else if constexpr (std::is_same_v<M, Lend>) f(m.object, m.id);
    else if constexpr (std::is_same_v<M, Lent>) f(m.id, m.bytes);
    else if constexpr (std::is_same_v<M, Kept>) f(m.id, m.reason);
    else if constexpr (std::is_same_v<M, Fence> || std::is_same_v<M, Signalled>) f(m.timeline, m.number);
}

}  // namespace

std::vector<std::byte> encode(const Message& message) {
    return wire::encode(message, [](const auto& m, auto&& f) { members(m, f); });
}

std::expected<Message, std::string> decode(std::span<const std::byte> bytes) {
    return wire::decode<Message>(bytes, [](auto& m, auto&& f) { members(m, f); });
}

}  // namespace openhal::gpu
