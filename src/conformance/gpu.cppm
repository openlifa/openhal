// openhal.conformance.gpu: what a graphics cards' provider must hold (SPEC.md §11).
//
// The harness stands for the program: it makes the memory and carries the messages. The commands are a few of the
// format's own and one of Vulkan's that needs no card (`vkEnumerateInstanceVersion`), written here byte by byte.
export module openhal.conformance.gpu;

import std;
import openhal.conformance;
import openhal.gpu;

export namespace openhal::conformance {

template <class H>
concept GpuHarness = requires(H& h, const gpu::Message& m, std::uint64_t bytes) {
    // New shared memory of so many bytes, zero, which the next Memory carries; the harness keeps every one mapped.
    { h.memory(bytes) } -> std::same_as<std::span<std::byte>>;
    h.send(m);
    // The provider's next message; nothing when it is gone or has been silent too long.
    { h.receive() } -> std::same_as<std::optional<gpu::Message>>;
};

}  // namespace openhal::conformance

namespace openhal::conformance::detail {

// Commands of the format, version 1: in units of four bytes, little-endian.
struct Stream {
    std::vector<std::byte> bytes;

    Stream& u32(std::uint32_t v) {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<std::byte>(v >> (8 * i)));
        return *this;
    }
    Stream& u64(std::uint64_t v) { return u32(static_cast<std::uint32_t>(v)).u32(static_cast<std::uint32_t>(v >> 32)); }
    Stream& command(std::uint32_t number, bool answered = false) { return u32(number).u32(answered); }

    // vkSetReplyCommandStreamMESA: replies go to this part of a memory from now on.
    Stream& replies(std::uint32_t memory, std::uint64_t offset, std::uint64_t size) {
        return command(178).u64(1).u32(memory).u64(offset).u64(size);
    }
    Stream& create_ring(std::uint64_t ring, std::uint32_t memory, std::uint64_t buffer) {
        command(188).u64(ring).u64(1).u32(1000384000).u64(0);
        return u32(0).u32(memory).u64(0).u64(kRing + buffer).u64(0)    // flags, memory, offset, size, idle at once
            .u64(kHead).u64(kTail).u64(kStatus).u64(kRing).u64(buffer).u64(kRing).u64(0);
    }
    Stream& destroy_ring(std::uint64_t ring) { return command(189).u64(ring); }
    Stream& notify_ring(std::uint64_t ring, std::uint32_t tail) { return command(190).u64(ring).u32(tail).u32(0); }
    Stream& messages_until(std::uint64_t ring, std::uint64_t number) { return command(251).u64(ring).u64(number); }
    Stream& wait_messages(std::uint64_t number) { return command(252).u64(number); }
    Stream& wait_ring(std::uint64_t ring, std::uint64_t position) { return command(253).u64(ring).u64(position); }
    Stream& version() { return command(137, true).u64(1); }

    // Where the words of a ring are, and its bytes.
    static constexpr std::uint64_t kHead = 0, kTail = 64, kStatus = 128, kRing = 192;
};

inline constexpr std::uint32_t kIdle = 1, kFatal = 2;    // of a ring's status

// A ring as its writer has it.
struct Ring {
    std::uint64_t        number;
    std::span<std::byte> memory;
    std::uint32_t        written { 0 };

    std::uint32_t load(std::uint64_t at) const {
        return std::atomic_ref<std::uint32_t>(*reinterpret_cast<std::uint32_t*>(memory.data() + at)).load();
    }
    void write(const Stream& s) {
        const auto size = memory.size() - Stream::kRing;
        for (const auto b : s.bytes) memory[Stream::kRing + written++ % size] = b;
        std::atomic_ref<std::uint32_t>(*reinterpret_cast<std::uint32_t*>(memory.data() + Stream::kTail)).store(written);
    }
};

}  // namespace openhal::conformance::detail

export namespace openhal::conformance {

// The conversation of §11: memory, rings, and being told. One provider serves one program.
template <GpuHarness H>
Report check_gpu(H& h) {
    using detail::Ring, detail::Stream;
    Report r;
    const auto hold = [&](bool b, std::string_view what) {
        if (b) ++r.held;
        else r.failed.emplace_back(what);
        return b;
    };
    const auto first = h.receive();
    const auto* hello = first ? std::get_if<gpu::Hello>(&*first) : nullptr;
    if (!hold(hello && hello->protocol == gpu::kProtocol && hello->commands == gpu::kVenus && hello->format == 1 && hello->registry != 0,
              "11.3 a provider says first what it takes, and it takes Venus' commands"))
        return r;
    hold(std::ranges::adjacent_find(hello->extensions, std::greater_equal{}) == hello->extensions.end(),
         "11.3 the extensions it knows are ascending");
    if (!hold(std::has_single_bit(hello->memory_unit) && hello->memory_unit >= 4096 && hello->memory_unit <= 1u << 20,
              "11.4 memory is given in units of a page or some"))
        return r;

    const auto give = [&](std::uint32_t id) {
        const auto unit   = std::max<std::uint64_t>(hello->memory_unit, 65536);
        const auto memory = h.memory(unit);
        if (memory.size() == unit) h.send(gpu::Memory{id, unit});
        return memory;
    };
    const auto say = [&](const Stream& s) { h.send(gpu::Commands{s.bytes}); };
    // The ring is told of what was written where it had said that it sleeps, and its head is waited for.
    const auto done = [&](Ring& ring) {
        if (ring.load(Stream::kStatus) & detail::kIdle) say(Stream{}.notify_ring(ring.number, ring.written));
        h.send(gpu::Tell{ring.number, ring.written});
        const auto told = h.receive();
        const auto* at = told ? std::get_if<gpu::Reached>(&*told) : nullptr;
        return at && at->ring == ring.number && at->position == ring.written && gpu::reached(ring.load(Stream::kHead), ring.written);
    };
    constexpr std::uint64_t kBuffer = 4096;
    const auto ring_of = [&](std::uint64_t number, std::uint32_t id) {
        const auto memory = give(id);
        if (memory.size() < Stream::kRing + kBuffer) return Ring{number, {}};
        say(Stream{}.create_ring(number, id, kBuffer));
        return Ring{number, memory.first(Stream::kRing + kBuffer)};
    };

    auto one = ring_of(7, 1);
    const auto replies = give(2);
    if (!hold(!one.memory.empty() && !replies.empty(), "the harness makes the memory")) return r;
    const auto word = [&](std::uint64_t at) {
        std::uint32_t v = 0;
        std::memcpy(&v, replies.data() + at, sizeof v);
        return v;
    };
    // A message and a ring have no order of their own: the ring waits for the message that gave the memory.
    say(Stream{}.messages_until(one.number, 1));
    one.write(Stream{}.wait_messages(1).replies(2, 256, 64).version());
    if (!hold(done(one), "11.5 a ring's commands are carried out, and its head says how far")) return r;
    // The command, its result, that a version follows, and the version.
    hold(word(256) == 137 && word(260) == 0 && word(264) == 1 && word(268) == 0 && word(272) >= 1u << 22 && word(252) == 0,
         "11.5 an answer is written where the ring says");

    // Round the ring's end, many times over.
    bool round = true;
    for (int i = 0; i < 300 && round; ++i) {
        std::ranges::fill(replies.first(1024), std::byte{0});
        one.write(Stream{}.replies(2, 512, 64).version());
        round = done(one) && word(512) == 137;
    }
    hold(round, "11.5 a ring goes on from its end at its beginning");

    // A ring that waits: for a message that comes later, while another goes on.
    auto two = ring_of(8, 3);
    one.write(Stream{}.wait_messages(2).replies(2, 0, 64).version());
    if (one.load(Stream::kStatus) & detail::kIdle) say(Stream{}.notify_ring(one.number, one.written));
    std::ranges::fill(replies.first(1024), std::byte{0});
    say(Stream{}.messages_until(two.number, 1));
    two.write(Stream{}.wait_messages(1).replies(2, 128, 64).version());
    hold(done(two) && word(128) == 137 && word(0) == 0, "11.5 a ring that waits holds back no other");
    say(Stream{}.messages_until(one.number, 2));
    hold(done(one) && word(0) == 137, "11.5 a ring goes on when the message it waits for was read");

    say(Stream{}.destroy_ring(two.number));
    h.send(gpu::Forget{3});
    one.write(Stream{}.replies(2, 0, 64).version());
    hold(done(one), "11.4 memory is forgotten, and the rest goes on");

    h.send(gpu::Lend{12345, 9});
    const auto lent = h.receive();
    const auto* kept = lent ? std::get_if<gpu::Kept>(&*lent) : nullptr;
    hold(kept && kept->id == 9 && !kept->reason.empty(), "11.4 what has no memory of the provider's is not lent, and why is said");

    // What the connection is given after it is to wait for a ring is answered after the ring has come there.
    one.write(Stream{}.version());
    if (one.load(Stream::kStatus) & detail::kIdle) say(Stream{}.notify_ring(one.number, one.written));
    say(Stream{}.wait_ring(one.number, one.written));
    for (const std::uint64_t number : {41, 42}) h.send(gpu::Fence{0, number});
    bool in_order = true;
    for (const std::uint64_t number : {41, 42}) {
        const auto  m  = h.receive();
        const auto* is = m ? std::get_if<gpu::Signalled>(&*m) : nullptr;
        in_order = in_order && is && is->timeline == 0 && is->number == number && gpu::reached(one.load(Stream::kHead), one.written);
    }
    hold(in_order, "11.6 a fence is signalled when what the connection was given before it has been carried out");

    // What is no command ends the conversation, and says so.
    one.write(Stream{}.u32(0x7fff'ffff).u32(0));
    if (one.load(Stream::kStatus) & detail::kIdle) say(Stream{}.notify_ring(one.number, one.written));
    h.send(gpu::Tell{one.number, one.written});
    const auto last = h.receive();
    const auto* ended = last ? std::get_if<gpu::Ended>(&*last) : nullptr;
    hold(ended && !ended->reason.empty() && !h.receive(), "11.7 what is no command ends the conversation, with its reason");
    return r;
}

}  // namespace openhal::conformance
