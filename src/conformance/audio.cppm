// openhal.conformance.audio: what a provider of sound must hold (SPEC.md §5).
//
// The harness stands for the program: it makes the memory and carries the messages.
export module openhal.conformance.audio;

import std;
import openhal.conformance;
import openhal.audio;

export namespace openhal::conformance {

template <class H>
concept AudioHarness = requires(H& h, const audio::Message& m, std::uint64_t bytes) {
    // New shared memory of so many bytes, zero, which the next Open carries; the harness keeps every one mapped.
    { h.memory(bytes) } -> std::same_as<std::span<std::byte>>;
    h.send(m);
    // The provider's next message; nothing when it is gone or has been silent for some seconds.
    { h.receive() } -> std::same_as<std::optional<audio::Message>>;
};

template <AudioHarness H>
Report check_audio(H& h) {
    Report r;
    const auto hold = [&](bool b, std::string_view what) {
        if (b) ++r.held;
        else r.failed.emplace_back(what);
        return b;
    };
    const auto first = h.receive();
    const auto* hello = first ? std::get_if<audio::Hello>(&*first) : nullptr;
    if (!hold(hello && hello->protocol == audio::kProtocol && !hello->parts.empty(), "5.3 a provider says first what it does")) return r;
    const auto parts = hello->parts;
    const auto does  = [&](std::string_view part) { return std::ranges::contains(parts, part); };
    hold(std::ranges::all_of(parts, [](const auto& p) { return p == audio::kPlay || p == audio::kRecord; }), "5.1 it states playing, recording, or both");
    std::vector<audio::Endpoint> ends;
    // The next message that is none of an endpoint, which may come at any time.
    const auto next = [&]() -> std::optional<audio::Message> {
        while (auto m = h.receive()) {
            if (const auto* e = std::get_if<audio::Endpoint>(&*m)) ends.push_back(*e);
            else if (!std::holds_alternative<audio::Gone>(*m)) return m;
        }
        return std::nullopt;
    };
    const auto ended = [&](std::uint32_t stream) {
        const auto m = next();
        const auto* e = m ? std::get_if<audio::Ended>(&*m) : nullptr;
        return e && e->stream == stream && !e->reason.empty();
    };
    // What cannot be a stream, and what is not one's right.
    h.memory(8192);
    h.send(audio::Open{.stream = 90, .format = {.rate = 1, .channels = 2}, .frames = 1024});
    hold(ended(90), "5.6 a stream of a rate nobody has is ended, with its reason");
    h.memory(8192);
    h.send(audio::Open{.stream = 91, .frames = 1000});
    hold(ended(91), "5.4 so is one whose room is no power of two");
    h.memory(64);
    h.send(audio::Open{.stream = 92, .frames = 1024});
    hold(ended(92), "5.4 and one whose memory is less than its ring");
    if (!does(audio::kRecord)) {
        h.memory(8192);
        h.send(audio::Open{.stream = 93, .direction = audio::Direction::input, .frames = 1024});
        hold(ended(93), "5.1 a provider that was not given recording records nothing");
    }
    if (!does(audio::kPlay)) return r;

    for (const auto sample : {audio::Sample::integer16, audio::Sample::float32}) {
        const audio::Format format{.rate = 48000, .channels = 2, .sample = sample};
        constexpr std::uint32_t kFrames = 4096;
        const auto stream = sample == audio::Sample::float32 ? 2u : 1u;
        const auto memory = h.memory(audio::ring_bytes(format, kFrames));
        if (!hold(memory.size() >= audio::ring_bytes(format, kFrames), "the harness makes the memory")) return r;
        h.send(audio::Open{.stream = stream, .format = format, .frames = kFrames});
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
    // One stream's end is no other's.
    h.memory(8192);
    h.send(audio::Open{.stream = 94, .frames = 1000});
    hold(ended(94), "5.6 the rest goes on when a stream has ended");
    hold(std::ranges::all_of(ends, [](const auto& e) { return !e.id.empty() && !e.name.empty(); }), "5.3 every endpoint has an id and a name");
    return r;
}

}  // namespace openhal::conformance
