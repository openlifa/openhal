// openhal.conformance.audio: what a provider of sound must hold (SPEC.md §5).
//
// The harness stands for the program: it makes the memory and carries the messages.
export module openhal.conformance.audio;

import std;
import openhal.conformance;
export import openhal.conformance.provider;
import openhal.audio;

export namespace openhal::conformance {

template <class H>
concept AudioHarness = ProviderHarness<H, audio::Message>;

template <AudioHarness H>
Report check_audio(H& h) {
    using audio::Message;
    Report r;
    const auto hold  = [&](bool b, std::string_view what) { return r.hold(b, what); };
    const auto hello = meets<Message>(h, r, audio::kInterface);
    if (!hello) return r;
    const auto unit = hello->memory_unit;
    const auto does = [&](std::string_view part) { return std::ranges::contains(hello->parts, part); };
    hold(does(audio::part::play) || does(audio::part::record), "5.1 it states playing, recording, or both");
    Told told;
    bool told_first = true;
    // The next message that is none of an endpoint, which may come at any time.
    const auto next = [&]() -> std::optional<audio::Message> {
        while (auto m = h.receive()) {
            told.hear(*m);
            if (const auto* e = std::get_if<audio::Endpoint>(&*m)) {
                const auto at = told.devices.find(e->device);
                told_first &= at != told.devices.end() && (at->second.kind == Kind::AudioOutput || at->second.kind == Kind::AudioInput);
            } else if (!std::holds_alternative<provider::There>(*m) && !std::holds_alternative<provider::Gone>(*m)) return m;
        }
        return std::nullopt;
    };
    const auto closed = [&](std::uint32_t stream) {
        const auto  m = next();
        const auto* e = m ? std::get_if<audio::Closed>(&*m) : nullptr;
        return e && e->stream == stream && !e->reason.empty();
    };
    std::uint32_t memories = 0;
    const auto share = [&](std::uint64_t bytes) {
        const auto memory = h.memory((bytes + unit - 1) / unit * unit);
        if (!memory.empty()) h.send(provider::Memory{++memories, memory.size()});
        return memory;
    };
    if (!hold(!share(8192).empty(), "the harness makes the memory")) return r;
    // What cannot be a stream, and what is not one's right.
    h.send(audio::Open{.stream = 90, .format = {.rate = 1, .channels = 2}, .frames = 1024, .memory = 1});
    hold(closed(90), "5.6 a stream of a rate nobody has is closed, with its reason");
    h.send(audio::Open{.stream = 91, .frames = 1000, .memory = 1});
    hold(closed(91), "5.4 so is one whose room is no power of two");
    if (!does(audio::part::record)) {
        h.send(audio::Open{.stream = 93, .direction = audio::Direction::input, .frames = 1024, .memory = 1});
        hold(closed(93), "5.1 a provider that was not given recording records nothing");
    }
    if (!does(audio::part::play)) return r;

    for (const auto sample : {audio::Sample::integer16, audio::Sample::float32}) {
        const audio::Format format{.rate = 48000, .channels = 2, .sample = sample};
        constexpr std::uint32_t kFrames = 4096;
        const auto stream = sample == audio::Sample::float32 ? 2u : 1u;
        const auto memory = share(audio::ring_bytes(format, kFrames));
        if (!hold(memory.size() >= audio::ring_bytes(format, kFrames), "the harness makes the memory")) return r;
        h.send(audio::Open{.stream = stream, .format = format, .frames = kFrames, .memory = memories});
        audio::Ring ring{memory, format, kFrames};
        const std::vector<std::byte> sound(kFrames * format.frame_bytes());
        hold(ring.put(sound) == kFrames && ring.room() == 0, "5.4 a ring takes as many frames as it has room for");
        h.send(audio::Start{stream});
        h.send(audio::Tell{stream, kFrames / 2});
        auto m = next();
        const auto* at = m ? std::get_if<audio::Reached>(&*m) : nullptr;
        if (!hold(at && at->stream == stream && at->position == kFrames / 2 && audio::reached(ring.read(), kFrames / 2), "5.5 a program is told when so much was played")) return r;
        // Round the ring's end, without a word but the one that is asked for.
        std::uint32_t given = kFrames;
        bool flows = true;
        for (int i = 0; i < 6 && flows; ++i) {
            given += ring.put(sound);
            h.send(audio::Tell{stream, given - kFrames / 4});
            m  = next();
            at = m ? std::get_if<audio::Reached>(&*m) : nullptr;
            flows = at && at->position == given - kFrames / 4 && audio::reached(ring.read(), at->position) && !audio::reached(ring.read(), given + 1);
        }
        hold(flows, "5.4 sound goes on round the ring, and no more is read than was written");
        const auto [delay, when] = ring.delay();
        hold(when != 0 && delay < 10 * format.rate, "5.4 how far behind it is heard is told, and since when");
        h.send(audio::Volume{stream, 32768, true});
        h.send(audio::Tell{stream, given});
        m  = next();
        at = m ? std::get_if<audio::Reached>(&*m) : nullptr;
        hold(at && ring.there() == 0, "5.6 a stream that is muted goes on");
        for (int i = 0; i < 100 && ring.lacked() == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds{20});
        hold(ring.lacked() != 0 && ring.read() == given, "5.4 where nothing was written silence is played, and counted");
        h.send(audio::Stop{stream});
        h.send(audio::Close{stream});
    }
    // How soon it is heard is said again and again while it plays, and nothing is left out or played twice for it.
    if (does(audio::part::latency)) {
        constexpr std::uint32_t kFrames = 1u << 15, kPiece = 48 * 300, kStream = 3;
        const audio::Format format{};
        const auto memory = share(audio::ring_bytes(format, kFrames));
        if (!hold(memory.size() >= audio::ring_bytes(format, kFrames), "the harness makes the memory")) return r;
        h.send(audio::Open{.stream = kStream, .format = format, .frames = kFrames, .memory = memories});
        audio::Ring ring{memory, format, kFrames};
        const std::vector<std::byte> sound(kFrames * format.frame_bytes());
        auto given = ring.put(sound);
        h.send(audio::Latency{kStream, 500'000'000});
        h.send(audio::Start{kStream});
        std::uint32_t at = 0;
        bool          flows = true;
        std::array<std::uint32_t, 2> least{~0u, ~0u};    // of what is held: where much is allowed, and where as little as can be
        for (const std::uint32_t soon : {0u, 1u, 0u, 1u}) {
            h.send(audio::Latency{kStream, soon ? 0u : 500'000'000u});
            for (int i = 0; i < 2 && flows; ++i) {
                at += kPiece;
                h.send(audio::Tell{kStream, at});
                const auto  m = next();
                const auto* e = m ? std::get_if<audio::Reached>(&*m) : nullptr;
                flows = e && e->stream == kStream && e->position == at && audio::reached(ring.read(), at) && !audio::reached(ring.read(), given + 1);
                given += ring.put(sound);
                least[soon] = std::min(least[soon], ring.delay().first);
            }
        }
        hold(flows, "5.8 a stream goes on when how soon it is heard is said anew, and no more is read than was written");
        hold(least[1] <= least[0] + format.rate / 50, "5.8 no more is held where as little as can be is asked for than where much is allowed");
        h.send(audio::Close{kStream});
    }
    // One stream's end is no other's; what reaches outside of the memory ends them all.
    h.send(audio::Open{.stream = 94, .frames = 1000, .memory = 1});
    hold(closed(94), "5.6 the rest goes on when a stream is closed");
    hold(told.whole() && told_first, "3.7 an endpoint is told of, with its id and its name, before what it is");
    h.send(audio::Open{.stream = 95, .frames = 1u << 20, .memory = 1});
    ends<Message>(h, r, "3.12 a ring that reaches outside of its memory ends the conversation, with its reason");
    return r;
}

}  // namespace openhal::conformance
