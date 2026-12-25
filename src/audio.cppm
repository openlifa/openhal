// openhal.audio: sound between a program and an endpoint across a boundary (SPEC.md §5) -- what a provider and a program
// that plays or records say to each other, and the ring the sound itself lies in.
export module openhal.audio;

import std;

export namespace openhal::audio {

inline constexpr std::uint32_t    kProtocol = 1;
inline constexpr std::size_t      kMaxMessage = 4096;
inline constexpr std::string_view kInterface = "openhal.audio@0.7";
inline constexpr std::string_view kPlay = "play", kRecord = "record";    // the parts of a provider

enum class Direction : std::uint8_t { output, input };
enum class Sample : std::uint8_t { integer16, float32 };

// Samples are little-endian, the channels interleaved.
struct Format {
    std::uint32_t rate { 48000 };
    std::uint32_t channels { 2 };
    Sample        sample { Sample::integer16 };
    constexpr std::size_t frame_bytes() const { return std::size_t{channels} * (sample == Sample::float32 ? 4 : 2); }
    // What every provider takes.
    constexpr bool taken() const { return rate >= 8000 && rate <= 192000 && channels >= 1 && channels <= 8; }
    bool operator==(const Format&) const = default;
};

// Provider → user.
struct Hello {
    std::uint32_t            protocol { kProtocol };
    std::vector<std::string> parts;
};
struct Refused { std::vector<std::string> reasons; };                        // in the place of a hello
// One there is, or one that is other than it was.
struct Endpoint {
    std::string   id, name;
    Direction     direction { Direction::output };
    bool          is_default { false };
    std::uint32_t rate { 0 }, channels { 0 };
};
struct Gone { std::string id; };

// User → provider. A stream has a number of the user's choosing.
struct Open {                                                                // + the memory file, `ring_bytes` long
    std::uint32_t stream { 1 };
    Direction     direction { Direction::output };
    Format        format;
    std::uint32_t frames { 4096 };                                           // the ring's room, a power of two
    std::string   endpoint;                                                  // its id; empty: the default one
};
struct Start { std::uint32_t stream { 1 }; };
struct Stop { std::uint32_t stream { 1 }; };
struct Volume { std::uint32_t stream { 1 }; std::uint32_t level { 65536 }; bool muted { false }; };
struct Close { std::uint32_t stream { 1 }; };
struct Tell { std::uint32_t stream { 1 }; std::uint32_t position { 0 }; };   // asks to be told when the provider's counter is there

// Provider → user.
struct Reached { std::uint32_t stream { 1 }; std::uint32_t position { 0 }; };
struct Ended { std::uint32_t stream { 1 }; std::string reason; };

// The order is the wire's: a message's number is its place here, from 1. New ones are added at the end.
using Message = std::variant<Hello, Refused, Endpoint, Gone, Open, Start, Stop, Volume, Close, Tell, Reached, Ended>;

// How many handles travel beside a message.
constexpr std::size_t handles_of(const Message& message) { return std::holds_alternative<Open>(message) ? 1 : 0; }

std::vector<std::byte> encode(const Message& message);
// The error says why the bytes are not a message; nothing in them is trusted.
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

// THE RING (§5.4): a head of 64 bytes, then room for `frames` frames. Whoever writes the sound moves `written`, whoever
// reads it `read`; both count frames and go round.
inline constexpr std::size_t kHead = 64;
inline constexpr std::uint32_t kMostFrames = 1u << 20;

constexpr bool holds(std::uint32_t frames) { return std::has_single_bit(frames) && frames <= kMostFrames; }
constexpr std::size_t ring_bytes(const Format& format, std::uint32_t frames) { return kHead + std::size_t{frames} * format.frame_bytes(); }

// One side's view of a ring in memory both map. What the other side wrote there is bounded and never believed.
class Ring {
public:
    Ring() = default;
    // `memory` is at least `ring_bytes(format, frames)` long and stays mapped.
    Ring(std::span<std::byte> memory, const Format& format, std::uint32_t frames)
        : memory_{memory.data()}, frame_{format.frame_bytes()}, frames_{frames} {}

    std::uint32_t written() const { return word(0).load(std::memory_order_acquire); }
    std::uint32_t read() const { return word(4).load(std::memory_order_acquire); }
    std::uint32_t lacked() const { return word(8).load(std::memory_order_relaxed); }
    std::uint32_t frames() const { return frames_; }
    // Frames there are to read, and frames there is room for.
    std::uint32_t there() const { return std::min(written() - read(), frames_); }
    std::uint32_t room() const { return frames_ - there(); }

    // Takes as many whole frames as fit, or as many as there are; how many. One context writes, and one reads.
    std::uint32_t put(std::span<const std::byte> bytes);
    std::uint32_t take(std::span<std::byte> bytes);

    // The provider's words (§5.4).
    void lack(std::uint32_t frames) { word(8).fetch_add(frames, std::memory_order_relaxed); }
    void stands(std::uint32_t delay, std::uint64_t when);
    // The frames between what was given or taken and what is heard now, and when that held.
    std::pair<std::uint32_t, std::uint64_t> delay() const;

private:
    std::atomic_ref<std::uint32_t> word(std::size_t at) const { return std::atomic_ref{*reinterpret_cast<std::uint32_t*>(memory_ + at)}; }
    // Copies frames between a place of the ring and `bytes`, round its end.
    void move(std::uint32_t at, std::byte* bytes, std::uint32_t count, bool in) const;

    std::byte*    memory_ { nullptr };
    std::size_t   frame_ { 1 };
    std::uint32_t frames_ { 0 };
};

// Whether a counter has come to a position: both go on from 2^32 - 1 to 0.
constexpr bool reached(std::uint32_t counter, std::uint32_t position) { return static_cast<std::int32_t>(counter - position) >= 0; }

}  // namespace openhal::audio

module :private;

import openhal.wire;

template <> struct openhal::wire::Range<openhal::audio::Direction> {
    static constexpr auto first = openhal::audio::Direction::output, last = openhal::audio::Direction::input;
};
template <> struct openhal::wire::Range<openhal::audio::Sample> {
    static constexpr auto first = openhal::audio::Sample::integer16, last = openhal::audio::Sample::float32;
};

namespace openhal::audio {

namespace {

// The members of each message in the wire's order, for writing and for reading.
template <class T, class F>
void members(T& m, F&& f) {
    using M = std::remove_const_t<T>;
    if constexpr (std::is_same_v<M, Hello>) f(m.protocol, m.parts);
    else if constexpr (std::is_same_v<M, Refused>) f(m.reasons);
    else if constexpr (std::is_same_v<M, Endpoint>) f(m.id, m.name, m.direction, m.is_default, m.rate, m.channels);
    else if constexpr (std::is_same_v<M, Gone>) f(m.id);
    else if constexpr (std::is_same_v<M, Open>) f(m.stream, m.direction, m.format.sample, m.format.rate, m.format.channels, m.frames, m.endpoint);
    else if constexpr (std::is_same_v<M, Volume>) f(m.stream, m.level, m.muted);
    else if constexpr (std::is_same_v<M, Tell> || std::is_same_v<M, Reached>) f(m.stream, m.position);
    else if constexpr (std::is_same_v<M, Ended>) f(m.stream, m.reason);
    else f(m.stream);
}

}  // namespace

std::vector<std::byte> encode(const Message& message) {
    return wire::encode(message, [](const auto& m, auto&& f) { members(m, f); });
}

std::expected<Message, std::string> decode(std::span<const std::byte> bytes) {
    return wire::decode<Message>(bytes, [](auto& m, auto&& f) { members(m, f); });
}

void Ring::move(std::uint32_t at, std::byte* bytes, std::uint32_t count, bool in) const {
    while (count != 0) {
        const auto place = at % frames_, run = std::min(count, frames_ - place);
        auto* const ring = memory_ + kHead + place * frame_;
        if (in) std::memcpy(ring, bytes, run * frame_);
        else std::memcpy(bytes, ring, run * frame_);
        bytes += run * frame_;
        at += run;
        count -= run;
    }
}

std::uint32_t Ring::put(std::span<const std::byte> bytes) {
    const auto count = static_cast<std::uint32_t>(std::min<std::size_t>(bytes.size() / frame_, room()));
    const auto at    = written();
    move(at, const_cast<std::byte*>(bytes.data()), count, true);
    word(0).store(at + count, std::memory_order_release);
    return count;
}

std::uint32_t Ring::take(std::span<std::byte> bytes) {
    const auto count = static_cast<std::uint32_t>(std::min<std::size_t>(bytes.size() / frame_, there()));
    const auto at    = read();
    move(at, bytes.data(), count, false);
    word(4).store(at + count, std::memory_order_release);
    return count;
}

void Ring::stands(std::uint32_t delay, std::uint64_t when) {
    word(12).store(delay, std::memory_order_relaxed);
    std::atomic_ref{*reinterpret_cast<std::uint64_t*>(memory_ + 16)}.store(when, std::memory_order_release);
}

std::pair<std::uint32_t, std::uint64_t> Ring::delay() const {
    const auto when = std::atomic_ref{*reinterpret_cast<std::uint64_t*>(memory_ + 16)}.load(std::memory_order_acquire);
    return {word(12).load(std::memory_order_relaxed), when};
}

}  // namespace openhal::audio
