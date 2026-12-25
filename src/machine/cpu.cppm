// openhal.cpu: the execution context over a connection (SPEC.md §9) -- what a processors' provider and
// whoever runs a machine say to each other.
//
// Processors are where a machine runs, and no device in it: the conversation is one of its own, written as every other
// (`openhal.wire`). A handle a message carries travels beside it and is not part of these values.
export module openhal.cpu;

import std;
export import openhal.wire;

export namespace openhal::cpu {

inline constexpr std::uint32_t kProtocol = 1;

// Where a machine's memory is (§8.1): at zero, and on x86_64 and arm64 what does not fit below 3 GiB
// continues at 4 GiB. The memory file holds the two one after the other, then `kRegisterBytes` of registers the
// guest does not see (§9.9).
inline constexpr std::uint64_t kLowMemoryEnd    = 3ull << 30;
inline constexpr std::uint64_t kHighMemoryStart = 4ull << 30;
inline constexpr std::uint64_t kRegisterBytes   = 65536;
inline constexpr std::uint64_t kMemoryUnit      = 65536;    // a machine's memory is a multiple of this

// The state the first processor starts in (§9.2).
enum class Mode : std::uint32_t { x86_64_long = 1, x86_32_protected = 2, arm64_el1 = 3 };

struct Start {
    Mode          mode { Mode::x86_64_long };
    std::uint64_t instruction { 0 };
    std::uint64_t stack { 0 };
    std::uint64_t argument0 { 0 };           // rsi; eax; x0
    std::uint64_t argument1 { 0 };           // rdi; ebx; x1
    std::uint64_t page_table { 0 };          // long mode: cr3
    std::uint64_t descriptor_table { 0 };    // long mode: the GDT's address
    std::uint32_t descriptor_limit { 0 };
};

enum class Space : std::uint32_t { memory = 1, port = 2 };
enum class RegisterKind : std::uint32_t { read = 1, write_clears = 2 };
enum class End : std::uint32_t { power_off = 1, reboot = 2, crashed = 3, stopped = 4, fault = 5 };

std::string_view name_of(End end);
std::string_view name_of(Mode mode);

// Provider → machine, first and unasked: what it can give.
struct Hello {
    static constexpr std::uint32_t kNumber = 1;
    std::uint32_t     protocol { kProtocol };
    std::string       backend;                 // `kvm`, `hvf`, `whp`, or a name of an emulation
    std::uint32_t     processors { 0 };        // the most of one machine
    std::uint64_t     memory_bytes { 0 };
    std::vector<Mode> modes;                   // the initial states it can start in
    bool              hardware { false };      // the guest runs on the processor itself
    // How often a second the guest's time stamp counter counts; 0 where the provider does not know, and
    // where a guest reads it from its own registers (arm64).
    std::uint64_t     counter_hz { 0 };
    static void members(auto& m, auto&& f) { f(m.protocol, m.backend, m.processors, m.memory_bytes, m.modes, m.hardware, m.counter_hz); }
};
struct Create {                                // + the memory file
    static constexpr std::uint32_t kNumber = 2;
    static constexpr std::size_t   kHandles = 1;
    std::uint32_t processors { 1 };
    std::uint64_t memory_bytes { 0 };
    Start         start;
    static void members(auto& m, auto&& f) {
        f(m.processors, m.memory_bytes, m.start.mode, m.start.instruction, m.start.stack, m.start.argument0, m.start.argument1, m.start.page_table,
          m.start.descriptor_table, m.start.descriptor_limit);
    }
};
// A message that is its number alone.
template <std::uint32_t Number>
struct Said {
    static constexpr std::uint32_t kNumber = Number;
    static void members(auto&, auto&& f) { f(); }
};
struct Created : Said<3> {};
struct Refused {                               // what was asked is not done
    static constexpr std::uint32_t kNumber = 4;
    std::vector<std::string> reasons;
    static void members(auto& m, auto&& f) { f(m.reasons); }
};
struct Notify {
    static constexpr std::uint32_t kNumber = 5;
    std::uint64_t address { 0 };
    std::uint32_t size { 4 };
    static void members(auto& m, auto&& f) { f(m.address, m.size); }
};
struct Interrupt {
    static constexpr std::uint32_t kNumber = 6;
    std::uint32_t line { 0 };
    static void members(auto& m, auto&& f) { f(m.line); }
};
struct Register {
    static constexpr std::uint32_t kNumber = 7;
    std::uint64_t address { 0 };
    RegisterKind  kind { RegisterKind::read };
    std::uint32_t offset { 0 };
    static void members(auto& m, auto&& f) { f(m.address, m.kind, m.offset); }
};
struct Event : Said<8> { static constexpr std::size_t kHandles = 1; };    // + the event: the answer to Notify and Interrupt
struct Done : Said<9> {};
struct Run : Said<10> {};
struct Pause : Said<11> {};
struct Paused : Said<12> {};
struct Stop : Said<13> {};
struct Access {
    static constexpr std::uint32_t kNumber = 14;
    std::uint32_t processor { 0 };
    Space         space { Space::memory };
    std::uint64_t address { 0 };
    std::uint32_t size { 0 };
    bool          write { false };
    std::uint64_t value { 0 };                 // what is written
    static void members(auto& m, auto&& f) { f(m.processor, m.space, m.address, m.size, m.write, m.value); }
};
struct Answer {                                // to an Access
    static constexpr std::uint32_t kNumber = 15;
    std::uint32_t processor { 0 };
    std::uint64_t value { 0 };
    static void members(auto& m, auto&& f) { f(m.processor, m.value); }
};
struct Ended {
    static constexpr std::uint32_t kNumber = 16;
    End         how { End::fault };
    std::string reason;
    static void members(auto& m, auto&& f) { f(m.how, m.reason); }
};
// Memory beside the guest's own, while the machine runs or before: what a device of the machine shows it. Both are answered by
// Done or Refused; after the Done of a Withdraw the guest reaches it no more.
struct Place {                                 // + the memory file, whose start lies there
    static constexpr std::uint32_t kNumber = 17;
    static constexpr std::size_t   kHandles = 1;
    std::uint64_t address { 0 }, bytes { 0 };
    static void members(auto& m, auto&& f) { f(m.address, m.bytes); }
};
struct Withdraw {
    static constexpr std::uint32_t kNumber = 18;
    std::uint64_t address { 0 };
    static void members(auto& m, auto&& f) { f(m.address); }
};

using Message = std::variant<Hello, Create, Created, Refused, Notify, Interrupt, Register, Event, Done, Run, Pause,
                             Paused, Stop, Access, Answer, Ended, Place, Withdraw>;

using wire::handles_of, wire::kMaxMessage;

std::vector<std::byte> encode(const Message& message);
// The error says why the bytes are not a message; nothing in them is trusted.
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

}  // namespace openhal::cpu

module :private;

template <> struct openhal::wire::Range<openhal::cpu::Mode> { static constexpr auto first = cpu::Mode::x86_64_long, last = cpu::Mode::arm64_el1; };
template <> struct openhal::wire::Range<openhal::cpu::Space> { static constexpr auto first = cpu::Space::memory, last = cpu::Space::port; };
template <> struct openhal::wire::Range<openhal::cpu::RegisterKind> { static constexpr auto first = cpu::RegisterKind::read, last = cpu::RegisterKind::write_clears; };
template <> struct openhal::wire::Range<openhal::cpu::End> { static constexpr auto first = cpu::End::power_off, last = cpu::End::fault; };

namespace openhal::cpu {

std::string_view name_of(End end) {
    switch (end) {
        case End::power_off: return "powered off";
        case End::reboot:    return "asked to reboot";
        case End::crashed:   return "crashed";
        case End::stopped:   return "stopped";
        case End::fault:     return "fault";
    }
    return "unknown";
}

std::string_view name_of(Mode mode) {
    switch (mode) {
        case Mode::x86_64_long:      return "x86_64-long";
        case Mode::x86_32_protected: return "x86-protected";
        case Mode::arm64_el1:        return "arm64-el1";
    }
    return "unknown";
}

std::vector<std::byte> encode(const Message& message) {
    auto bytes = wire::encode(message);
    // Reasons are for a person: the last are left out before a message grows beyond a receiver's room.
    if (const auto* refused = std::get_if<Refused>(&message); refused && bytes.size() > wire::kMaxMessage) {
        Refused shorter {*refused};
        shorter.reasons.pop_back();
        return encode(shorter);
    }
    return bytes;
}

std::expected<Message, std::string> decode(std::span<const std::byte> bytes) {
    return wire::decode<Message>(bytes);
}

}  // namespace openhal::cpu
