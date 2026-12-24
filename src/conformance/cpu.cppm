// openhal.conformance.cpu: what a processors' provider must hold (SPEC.md §9).
//
// The harness stands for whoever runs a machine: it makes the memory, carries the messages and keeps the
// handles that come beside them. `check_processors` holds the conversation, and a pretended processor
// passes it; `check_guest` runs a program in the machine, which needs a processor that executes it.
export module openhal.conformance.cpu;

import std;
import openhal.conformance;
import openhal.cpu;

export namespace openhal::conformance {

template <class H>
concept MachineHarness = requires(H& h, const cpu::Message& m, std::uint64_t bytes, std::size_t event) {
    // The memory file the next Create carries, mapped: `bytes` long, zero.
    { h.memory(bytes) } -> std::same_as<std::span<std::byte>>;
    h.send(m);
    // The provider's next message; nothing when it is gone or has been silent too long.
    { h.receive() } -> std::same_as<std::optional<cpu::Message>>;
    // Events are numbered in the order their messages came.
    { h.wait(event) } -> std::same_as<bool>;      // it was signalled, within a bound
    { h.signal(event) } -> std::same_as<bool>;
};

}  // namespace openhal::conformance

namespace openhal::conformance::detail {

// The program of `check_guest`, loaded at 0x1000 and started in 32-bit protected mode. It writes
// 0x1234 to 0xd0000100, reads 0xd0000104 and writes one more than it read to 0xd0000108; writes 0x5a
// to port 0x10, reads port 0x11 and writes what it read to port 0x12; takes interrupt line 5 as vector
// 0x25 through the I/O APIC, writes 1 to 0xd0000050 and halts. Its handler reads the status at
// 0xd0000060, clears it through 0xd0000064, writes it to 0xd0000108 and the status left to 0xd000010c,
// and ends with a triple fault.
inline constexpr std::array<std::uint8_t, 260> kGuest {
    0xfa, 0xbc, 0x00, 0x80, 0x00, 0x00, 0x0f, 0x01, 0x15, 0xf8, 0x10, 0x00, 0x00, 0xea, 0x14, 0x10, 0x00, 0x00, 0x08, 0x00,
    0x66, 0xb8, 0x10, 0x00, 0x66, 0x8e, 0xd8, 0x66, 0x8e, 0xc0, 0x66, 0x8e, 0xd0, 0xc7, 0x05, 0x00, 0x01, 0x00, 0xd0, 0x34,
    0x12, 0x00, 0x00, 0xa1, 0x04, 0x01, 0x00, 0xd0, 0x40, 0xa3, 0x08, 0x01, 0x00, 0xd0, 0xb0, 0x5a, 0xe6, 0x10, 0xe4, 0x11,
    0xe6, 0x12, 0xb0, 0xff, 0xe6, 0x21, 0xe6, 0xa1, 0xb8, 0xb1, 0x10, 0x00, 0x00, 0x66, 0xa3, 0x28, 0x21, 0x00, 0x00, 0x66,
    0xc7, 0x05, 0x2a, 0x21, 0x00, 0x00, 0x08, 0x00, 0x66, 0xc7, 0x05, 0x2c, 0x21, 0x00, 0x00, 0x00, 0x8e, 0xc1, 0xe8, 0x10,
    0x66, 0xa3, 0x2e, 0x21, 0x00, 0x00, 0x0f, 0x01, 0x1d, 0xfe, 0x10, 0x00, 0x00, 0xc7, 0x05, 0xf0, 0x00, 0xe0, 0xfe, 0xff,
    0x01, 0x00, 0x00, 0xc7, 0x05, 0x00, 0x00, 0xc0, 0xfe, 0x1a, 0x00, 0x00, 0x00, 0xc7, 0x05, 0x10, 0x00, 0xc0, 0xfe, 0x25,
    0x00, 0x00, 0x00, 0xc7, 0x05, 0x00, 0x00, 0xc0, 0xfe, 0x1b, 0x00, 0x00, 0x00, 0xc7, 0x05, 0x10, 0x00, 0xc0, 0xfe, 0x00,
    0x00, 0x00, 0x00, 0xc7, 0x05, 0x50, 0x00, 0x00, 0xd0, 0x01, 0x00, 0x00, 0x00, 0xfb, 0xf4, 0xeb, 0xfd, 0xa1, 0x60, 0x00,
    0x00, 0xd0, 0xa3, 0x64, 0x00, 0x00, 0xd0, 0xa3, 0x08, 0x01, 0x00, 0xd0, 0x8b, 0x1d, 0x60, 0x00, 0x00, 0xd0, 0x89, 0x1d,
    0x0c, 0x01, 0x00, 0xd0, 0x0f, 0x01, 0x1d, 0xd4, 0x10, 0x00, 0x00, 0xcc, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x66, 0x0f,
    0x1f, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00, 0x00, 0x9b, 0xcf, 0x00,
    0xff, 0xff, 0x00, 0x00, 0x00, 0x93, 0xcf, 0x00, 0x17, 0x00, 0xe0, 0x10, 0x00, 0x00, 0xff, 0x07, 0x00, 0x20, 0x00, 0x00};

inline constexpr std::uint64_t kGuestMemory = 2u << 20;

// The programs of `check_start`, both started by `check_start`'s machine. The first processor, at 0x1000
// in 32-bit protected mode, sends every other an INIT and a start-up (vector 2) through its local APIC and
// halts.
inline constexpr std::array<std::uint8_t, 41> kStarter {
    0xfa, 0xc7, 0x05, 0xf0, 0x00, 0xe0, 0xfe, 0xff, 0x01, 0x00, 0x00, 0xc7, 0x05, 0x00, 0x03, 0xe0, 0xfe, 0x00, 0x45, 0x0c,
    0x00, 0xb9, 0x00, 0x00, 0x10, 0x00, 0xe2, 0xfe, 0xc7, 0x05, 0x00, 0x03, 0xe0, 0xfe, 0x02, 0x46, 0x0c, 0x00, 0xf4, 0xeb,
    0xfd};
// The second, at 0x2000 in real mode, writes its number (CPUID leaf 1, EBX bits 31 to 24) to port 0x13.
inline constexpr std::array<std::uint8_t, 20> kStarted {
    0x66, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x0f, 0xa2, 0x66, 0xc1, 0xeb, 0x18, 0x88, 0xd8, 0xe6, 0x13, 0xfa, 0xf4, 0xeb, 0xfd};

// The reply of type T, answering every access that comes before it.
template <class T, MachineHarness H>
std::optional<T> expect(H& h) {
    for (int skipped = 0; skipped < 10000; ++skipped) {
        const auto message = h.receive();
        if (!message) return std::nullopt;
        if (const auto* wanted = std::get_if<T>(&*message)) return *wanted;
        const auto* access = std::get_if<cpu::Access>(&*message);
        if (!access) return std::nullopt;
        h.send(cpu::Answer{access->processor, 0});
    }
    return std::nullopt;
}

// The hello, a machine refused, and a machine of `processors` made whose memory holds `program` at 0x1000 and
// `second` at 0x2000.
template <MachineHarness H>
bool made(H& h, Report& r, std::span<const std::uint8_t> program, std::uint32_t processors = 1,
          std::span<const std::uint8_t> second = {}) {
    const auto hold = [&](bool b, std::string_view what) {
        if (b) ++r.held;
        else r.failed.emplace_back(what);
        return b;
    };
    const auto first = h.receive();
    const auto* hello = first ? std::get_if<cpu::Hello>(&*first) : nullptr;
    if (!hold(hello && hello->protocol == cpu::kProtocol && !hello->backend.empty() && hello->processors > 0
                  && hello->memory_bytes >= kGuestMemory && !hello->modes.empty() && hello->processors >= processors,
              "9.4 a provider says first what it can give"))
        return false;

    cpu::Create create{.processors = hello->processors + 1, .memory_bytes = kGuestMemory,
                       .start = {.mode = cpu::Mode::x86_32_protected, .instruction = 0x1000, .stack = 0x8000}};
    h.memory(kGuestMemory + cpu::kRegisterBytes);
    h.send(create);
    const auto refused = expect<cpu::Refused>(h);
    if (!hold(refused && !refused->reasons.empty(), "9.4 what cannot be given is refused at create, saying why"))
        return false;

    create.processors = processors;
    const auto memory = h.memory(kGuestMemory + cpu::kRegisterBytes);
    if (!hold(memory.size() == kGuestMemory + cpu::kRegisterBytes, "the harness makes the memory")) return false;
    const auto placed = [](std::uint8_t b) { return static_cast<std::byte>(b); };
    std::ranges::transform(program, memory.begin() + 0x1000, placed);
    std::ranges::transform(second, memory.begin() + 0x2000, placed);
    h.send(create);
    if (!hold(expect<cpu::Created>(h).has_value(), "9.1 a machine that can be given is made")) return false;

    h.send(cpu::Notify{0xd0000050, 4});
    if (!hold(expect<cpu::Event>(h).has_value(), "9.9 a written address becomes an event")) return false;
    h.send(cpu::Interrupt{5});
    if (!hold(expect<cpu::Event>(h).has_value(), "9.9 an event becomes an interrupt")) return false;
    h.send(cpu::Register{0xd0000060, cpu::RegisterKind::read, 0});
    if (!hold(expect<cpu::Done>(h).has_value(), "9.9 a register is answered from shared memory")) return false;
    h.send(cpu::Register{0xd0000064, cpu::RegisterKind::write_clears, 0});
    return hold(expect<cpu::Done>(h).has_value(), "9.9 a register is cleared in shared memory");
}

}  // namespace openhal::conformance::detail

export namespace openhal::conformance {

// The conversation of §9.9: what a provider answers to each message. One provider holds one machine.
template <MachineHarness H>
Report check_processors(H& h) {
    Report r;
    const auto hold = [&](bool b, std::string_view what) {
        if (b) ++r.held;
        else r.failed.emplace_back(what);
    };
    // cli; hlt; a jump back: a processor that waits for ever.
    constexpr std::array<std::uint8_t, 4> waits{0xfa, 0xf4, 0xeb, 0xfd};
    if (!detail::made(h, r, waits)) return r;
    h.send(cpu::Register{0xd0000070, cpu::RegisterKind::read, static_cast<std::uint32_t>(cpu::kRegisterBytes)});
    const auto outside = detail::expect<cpu::Refused>(h);
    hold(outside && !outside->reasons.empty(), "9.9 a register outside the shared registers is refused");
    h.send(cpu::Run{});
    h.send(cpu::Pause{});
    hold(detail::expect<cpu::Paused>(h).has_value(), "9.5 a running machine pauses, a waiting processor too");
    h.send(cpu::Run{});
    h.send(cpu::Stop{});
    const auto ended = detail::expect<cpu::Ended>(h);
    hold(ended && ended->how == cpu::End::stopped, "9.5 a machine stops, and says that it did");
    return r;
}

// A program in the machine: its accesses, the event its notify becomes, the interrupt, the registers
// answered without an access, and its end.
template <MachineHarness H>
Report check_guest(H& h) {
    Report r;
    const auto hold = [&](bool b, std::string what) {
        if (b) ++r.held;
        else r.failed.push_back(std::move(what));
        return b;
    };
    if (!detail::made(h, r, detail::kGuest)) return r;
    const auto memory = h.memory(0);    // the machine's, again
    h.send(cpu::Run{});

    struct Step { cpu::Space space; std::uint64_t address; bool write; std::uint64_t value; };
    const auto take = [&](const Step& step) {
        const auto message = h.receive();
        const auto* a = message ? std::get_if<cpu::Access>(&*message) : nullptr;
        const bool right = a && a->space == step.space && a->address == step.address && a->write == step.write
                           && (!step.write || a->value == step.value);
        if (right) h.send(cpu::Answer{a->processor, step.write ? 0 : step.value});
        return hold(right, std::format("9.6 the access at {:#x} comes back as it was made", step.address));
    };
    constexpr auto memory_space = cpu::Space::memory;
    constexpr auto port = cpu::Space::port;
    for (const Step& step : {Step{memory_space, 0xd0000100, true, 0x1234}, Step{memory_space, 0xd0000104, false, 41},
                             Step{memory_space, 0xd0000108, true, 42}, Step{port, 0x10, true, 0x5a},
                             Step{port, 0x11, false, 0x37}, Step{port, 0x12, true, 0x37}})
        if (!take(step)) return r;
    if (!hold(h.wait(0), "9.9 the notify arrives as an event, not as an access")) return r;
    std::atomic_ref<std::uint32_t>(*reinterpret_cast<std::uint32_t*>(memory.data() + detail::kGuestMemory)).store(1);
    if (!hold(h.signal(1), "9.9 the interrupt's event takes a signal")) return r;
    if (!take({memory_space, 0xd0000108, true, 1}) || !take({memory_space, 0xd000010c, true, 0})) return r;
    const auto ended = detail::expect<cpu::Ended>(h);
    hold(ended && ended->how == cpu::End::crashed, "9.2 a triple fault ends the machine as crashed");
    return r;
}

// A machine of two processors (§9.2): the second waits until the first starts it, the architecture's way,
// and then runs as processor 1.
template <MachineHarness H>
Report check_start(H& h) {
    Report r;
    const auto hold = [&](bool b, std::string_view what) {
        if (b) ++r.held;
        else r.failed.emplace_back(what);
        return b;
    };
    if (!detail::made(h, r, detail::kStarter, 2, detail::kStarted)) return r;
    h.send(cpu::Run{});
    const auto message = h.receive();
    const auto* a = message ? std::get_if<cpu::Access>(&*message) : nullptr;
    if (!hold(a && a->processor == 1 && a->space == cpu::Space::port && a->address == 0x13 && a->write && a->value == 1,
              "9.2 a processor that is started runs, and knows its number"))
        return r;
    h.send(cpu::Answer{a->processor, 0});
    h.send(cpu::Stop{});
    const auto ended = detail::expect<cpu::Ended>(h);
    hold(ended && ended->how == cpu::End::stopped, "9.5 a machine of two processors stops");
    return r;
}

}  // namespace openhal::conformance
