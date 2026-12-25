// openhal.cpu: the execution context over a connection (SPEC.md §9) -- what a processors' provider and
// whoever runs a machine say to each other, and how it is written as bytes.
//
// One message is one message of the connection. A handle it carries travels beside it and is not part of
// these values (`handles_of`): the transport attaches it.
export module openhal.cpu;

import std;

export namespace openhal::cpu {

inline constexpr std::uint32_t kProtocol = 1;
inline constexpr std::size_t   kMaxMessage = 4096;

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
    std::uint32_t     protocol { kProtocol };
    std::string       backend;                 // `kvm`, `hvf`, `whp`, or a name of an emulation
    std::uint32_t     processors { 0 };        // the most of one machine
    std::uint64_t     memory_bytes { 0 };
    std::vector<Mode> modes;                   // the initial states it can start in
    bool              hardware { false };      // the guest runs on the processor itself
    // How often a second the guest's time stamp counter counts; 0 where the provider does not know, and
    // where a guest reads it from its own registers (arm64).
    std::uint64_t     counter_hz { 0 };
};
struct Create {                                // + the memory file
    std::uint32_t processors { 1 };
    std::uint64_t memory_bytes { 0 };
    Start         start;
};
struct Created {};
struct Refused { std::vector<std::string> reasons; };              // what was asked is not done
struct Notify    { std::uint64_t address { 0 }; std::uint32_t size { 4 }; };
struct Interrupt { std::uint32_t line { 0 }; };
struct Register  { std::uint64_t address { 0 }; RegisterKind kind { RegisterKind::read }; std::uint32_t offset { 0 }; };
struct Event {};                               // + the event: the answer to Notify and Interrupt
struct Done {};
struct Run {};
struct Pause {};
struct Paused {};
struct Stop {};
struct Access {
    std::uint32_t processor { 0 };
    Space         space { Space::memory };
    std::uint64_t address { 0 };
    std::uint32_t size { 0 };
    bool          write { false };
    std::uint64_t value { 0 };                 // what is written
};
struct Answer { std::uint32_t processor { 0 }; std::uint64_t value { 0 }; };    // to an Access
struct Ended { End how { End::fault }; std::string reason; };

// The order is the wire's: a message's number is its place here, from 1. New ones are added at the end.
using Message = std::variant<Hello, Create, Created, Refused, Notify, Interrupt, Register, Event, Done, Run, Pause,
                             Paused, Stop, Access, Answer, Ended>;

// How many handles travel beside a message.
constexpr std::size_t handles_of(const Message& message) {
    return std::holds_alternative<Create>(message) || std::holds_alternative<Event>(message) ? 1 : 0;
}

std::vector<std::byte> encode(const Message& message);
// The error says why the bytes are not a message; nothing in them is trusted.
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

}  // namespace openhal::cpu

module :private;

namespace openhal::cpu {

namespace {

// The members of each message in the wire's order, for writing and for reading.
template <class T, class F>
void members(T& m, F&& f) {
    using M = std::remove_const_t<T>;
    if constexpr (std::is_same_v<M, Hello>) f(m.protocol, m.backend, m.processors, m.memory_bytes, m.modes, m.hardware, m.counter_hz);
    else if constexpr (std::is_same_v<M, Create>)
        f(m.processors, m.memory_bytes, m.start.mode, m.start.instruction, m.start.stack, m.start.argument0,
          m.start.argument1, m.start.page_table, m.start.descriptor_table, m.start.descriptor_limit);
    else if constexpr (std::is_same_v<M, Refused>) f(m.reasons);
    else if constexpr (std::is_same_v<M, Notify>) f(m.address, m.size);
    else if constexpr (std::is_same_v<M, Interrupt>) f(m.line);
    else if constexpr (std::is_same_v<M, Register>) f(m.address, m.kind, m.offset);
    else if constexpr (std::is_same_v<M, Access>) f(m.processor, m.space, m.address, m.size, m.write, m.value);
    else if constexpr (std::is_same_v<M, Answer>) f(m.processor, m.value);
    else if constexpr (std::is_same_v<M, Ended>) f(m.how, m.reason);
}

// Numbers are little-endian; a byte string and a list are a 32-bit count and then their elements.
struct Writer {
    std::vector<std::byte> out;

    void number(std::uint64_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::byte>(value >> (8 * i)));
    }
    void put(std::uint32_t v) { number(v, 4); }
    void put(std::uint64_t v) { number(v, 8); }
    void put(bool v) { number(v, 1); }
    template <class E> requires std::is_enum_v<E> void put(E v) { number(static_cast<std::uint32_t>(v), 4); }
    void put(const std::string& v) {
        put(static_cast<std::uint32_t>(v.size()));
        for (const char c : v) out.push_back(static_cast<std::byte>(c));
    }
    template <class T> void put(const std::vector<T>& v) {
        put(static_cast<std::uint32_t>(v.size()));
        for (const auto& element : v) put(element);
    }
};

struct Reader {
    std::span<const std::byte> in;
    bool                       good { true };

    std::uint64_t number(int bytes) {
        if (in.size() < static_cast<std::size_t>(bytes)) { good = false; in = {}; return 0; }
        std::uint64_t value = 0;
        for (int i = bytes; i > 0; --i) value = value << 8 | std::to_integer<std::uint64_t>(in[static_cast<std::size_t>(i - 1)]);
        in = in.subspan(static_cast<std::size_t>(bytes));
        return value;
    }
    void get(std::uint32_t& v) { v = static_cast<std::uint32_t>(number(4)); }
    void get(std::uint64_t& v) { v = number(8); }
    void get(bool& v) { v = number(1) != 0; }
    void get(Mode& v) { v = named<Mode>(1, 3); }
    void get(Space& v) { v = named<Space>(1, 2); }
    void get(RegisterKind& v) { v = named<RegisterKind>(1, 2); }
    void get(End& v) { v = named<End>(1, 5); }
    void get(std::string& v) {
        const auto n = count();
        v.clear();
        for (std::size_t i = 0; i < n; ++i) v.push_back(static_cast<char>(number(1)));
    }
    template <class T> void get(std::vector<T>& v) {
        const auto n = count();
        v.clear();
        for (std::size_t i = 0; i < n && good; ++i) get(v.emplace_back());
    }

private:
    template <class E> E named(std::uint32_t first, std::uint32_t last) {
        const auto v = static_cast<std::uint32_t>(number(4));
        if (v < first || v > last) good = false;
        return static_cast<E>(v);
    }
    // Every element takes at least one byte, so a count beyond what is left is not a count.
    std::size_t count() {
        const auto n = static_cast<std::size_t>(number(4));
        if (n > in.size()) { good = false; return 0; }
        return n;
    }
};

template <std::size_t I = 0>
std::optional<Message> empty_of(std::uint32_t kind) {
    if constexpr (I < std::variant_size_v<Message>) {
        if (kind == I + 1) return Message{std::in_place_index<I>};
        return empty_of<I + 1>(kind);
    }
    return std::nullopt;
}

}  // namespace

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
    Writer writer;
    writer.put(static_cast<std::uint32_t>(message.index() + 1));
    std::visit([&](const auto& m) { members(m, [&](const auto&... each) { (writer.put(each), ...); }); }, message);
    // Reasons are for a person: the last are left out before a message grows beyond a receiver's room.
    if (const auto* refused = std::get_if<Refused>(&message); refused && writer.out.size() > kMaxMessage) {
        Refused shorter {*refused};
        shorter.reasons.pop_back();
        return encode(shorter);
    }
    return writer.out;
}

std::expected<Message, std::string> decode(std::span<const std::byte> bytes) {
    Reader reader {bytes};
    std::uint32_t kind = 0;
    reader.get(kind);
    auto message = empty_of(kind);
    if (!reader.good || !message) return std::unexpected(std::format("a message of an unknown kind ({})", kind));
    std::visit([&](auto& m) { members(m, [&](auto&... each) { (reader.get(each), ...); }); }, *message);
    if (!reader.good || !reader.in.empty()) return std::unexpected(std::format("a malformed message of kind {}", kind));
    return *std::move(message);
}

}  // namespace openhal::cpu
