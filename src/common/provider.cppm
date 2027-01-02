// openhal.provider: what a provider and its user say to each other whichever class of devices it is about (SPEC.md §3.5 to
// §3.12): what the provider does, which devices there are, memory both share, and the end.
//
// A class of devices adds messages of its own, whose numbers are its own as well (`numbers`), so that one connection may
// carry several classes. A handle a message carries travels beside it and is not part of these values.
export module openhal.provider;

import std;
export import openhal;
export import openhal.wire;

export namespace openhal::provider {

inline constexpr std::uint32_t kProtocol = 1;

// The part a provider states that is reached over a stream of bytes (§3.14), and the trait of a device of another computer's.
inline constexpr std::string_view kFar = "far", kAt = "at";

// The first number of each class's messages; a class has 32.
namespace numbers {
inline constexpr std::uint32_t common = 1, display = 32, input = 64, audio = 96, gpu = 128, terminal = 160, codec = 192, power = 224;
}

// Provider → user, first and unasked.
struct Hello {
    static constexpr std::uint32_t kNumber = 1;
    std::uint32_t            protocol { kProtocol };
    std::vector<std::string> interfaces;               // `openhal.display@0.7`: the classes this connection carries
    std::vector<std::string> parts;                    // what was given and is there, by the names of §3.8
    std::uint64_t            memory_unit { 4096 };     // shared memory is a multiple of this
    static void members(auto& m, auto&& f) { f(m.protocol, m.interfaces, m.parts, m.memory_unit); }
};
struct Refused {                                       // in the place of a hello
    static constexpr std::uint32_t kNumber = 2;
    std::vector<std::string> reasons;
    static void members(auto& m, auto&& f) { f(m.reasons); }
};
struct Ended {                                         // nothing more is done
    static constexpr std::uint32_t kNumber = 3;
    std::string reason;
    static void members(auto& m, auto&& f) { f(m.reason); }
};
// A device there is, or one that is other than it was. By this number the messages of its class name it.
struct There {
    static constexpr std::uint32_t kNumber = 4;
    std::uint32_t number { 0 };
    Device        device;
    static void members(auto& m, auto&& f) { f(m.number, m.device.kind, m.device.id, m.device.name, m.device.vendor, m.device.traits); }
};
struct Gone {
    static constexpr std::uint32_t kNumber = 5;
    std::uint32_t number { 0 };
    std::string   reason;
    static void members(auto& m, auto&& f) { f(m.number, m.reason); }
};

// User → provider. Memory has a number of the user's choosing, not 0.
struct Memory {                                        // + the memory file
    static constexpr std::uint32_t kNumber = 6;
    static constexpr std::size_t   kHandles = 1;
    std::uint32_t memory { 0 };
    std::uint64_t bytes { 0 };
    static void members(auto& m, auto&& f) { f(m.memory, m.bytes); }
};
struct Forget {
    static constexpr std::uint32_t kNumber = 7;
    std::uint32_t memory { 0 };
    static void members(auto& m, auto&& f) { f(m.memory); }
};

using Common = std::variant<Hello, Refused, Ended, There, Gone, Memory, Forget>;

// Of every message of a class, whose variant holds these.
using wire::handles_of;

}  // namespace openhal::provider

template <> struct openhal::wire::Range<openhal::Kind> {
    static constexpr auto first = openhal::Kind::Gpu, last = openhal::Kind::Power;
};
template <> struct openhal::wire::Range<openhal::Known> {
    static constexpr auto first = openhal::Known::unknown, last = openhal::Known::yes;
};
