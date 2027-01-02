// openhal.audio: sound between a program and an endpoint across a boundary (SPEC.md §5) -- what a provider and a program
// that plays or records say to each other, and the ring the sound itself lies in.
export module openhal.audio;

import std;
export import openhal.provider;

export namespace openhal::audio {

inline constexpr std::string_view kInterface = "openhal.audio@0.7";

namespace part { inline constexpr std::string_view play = "play", record = "record", latency = "latency"; }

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

// Where a channel is heard, and where each of a stream's is, by their number (§5.2).
enum class Position : std::uint8_t { one, left, right, centre, low, back_left, back_right, back_centre, side_left, side_right };
constexpr std::span<const Position> positions(std::uint32_t channels) {
    using enum Position;
    static constexpr std::array alone{one};
    static constexpr std::array few{left, right, low, back_left, back_right};
    static constexpr std::array four{left, right, back_left, back_right};
    static constexpr std::array seven{left, right, centre, low, back_centre, side_left, side_right};
    static constexpr std::array many{left, right, centre, low, back_left, back_right, side_left, side_right};
    const std::span<const Position> all = channels == 1 ? std::span<const Position>{alone} : channels == 4 ? std::span<const Position>{four}
                                        : channels == 7 ? std::span<const Position>{seven} : channels <= 5 ? std::span<const Position>{few} : std::span<const Position>{many};
    return all.first(std::min<std::size_t>(channels, all.size()));
}

// Provider → user, for each endpoint after the message that says it is there: an `audio-output` or an `audio-input`.
struct Endpoint {
    static constexpr std::uint32_t kNumber = 96;
    std::uint32_t device { 0 };
    bool          is_default { false };                // of its direction
    std::uint32_t rate { 0 }, channels { 0 };          // its own
    static void members(auto& m, auto&& f) { f(m.device, m.is_default, m.rate, m.channels); }
};

// User → provider. A stream has a number of the user's choosing.
struct Open {
    static constexpr std::uint32_t kNumber = 97;
    std::uint32_t stream { 1 };
    Direction     direction { Direction::output };
    Format        format;
    std::uint32_t frames { 4096 };                     // the ring's room, a power of two
    std::uint32_t memory { 0 };                        // where the ring lies, `ring_bytes` long
    std::uint64_t offset { 0 };                        // a multiple of 64
    std::uint32_t device { 0 };                        // the endpoint; 0: the default one
    static void members(auto& m, auto&& f) { f(m.stream, m.direction, m.format.sample, m.format.rate, m.format.channels, m.frames, m.memory, m.offset, m.device); }
};
struct Start {
    static constexpr std::uint32_t kNumber = 98;
    std::uint32_t stream { 1 };
    static void members(auto& m, auto&& f) { f(m.stream); }
};
struct Stop {
    static constexpr std::uint32_t kNumber = 99;
    std::uint32_t stream { 1 };
    static void members(auto& m, auto&& f) { f(m.stream); }
};
struct Volume {
    static constexpr std::uint32_t kNumber = 100;
    std::uint32_t stream { 1 }, level { 65536 };
    bool          muted { false };
    static void members(auto& m, auto&& f) { f(m.stream, m.level, m.muted); }
};
struct Close {
    static constexpr std::uint32_t kNumber = 101;
    std::uint32_t stream { 1 };
    static void members(auto& m, auto&& f) { f(m.stream); }
};
struct Tell {                                          // asks to be told when the provider's counter is there
    static constexpr std::uint32_t kNumber = 102;
    std::uint32_t stream { 1 }, position { 0 };
    static void members(auto& m, auto&& f) { f(m.stream, m.position); }
};

// Provider → user.
struct Reached {
    static constexpr std::uint32_t kNumber = 103;
    std::uint32_t stream { 1 }, position { 0 };
    static void members(auto& m, auto&& f) { f(m.stream, m.position); }
};
struct Closed {                                        // a stream that was not opened, or goes on no more
    static constexpr std::uint32_t kNumber = 104;
    std::uint32_t stream { 1 };
    std::string   reason;
    static void members(auto& m, auto&& f) { f(m.stream, m.reason); }
};

// Over a stream of bytes, where each side has a ring of its own (§5.7).
struct Sound {                                         // + the frames, which follow it
    static constexpr std::uint32_t kNumber = 105;
    std::uint32_t stream { 1 }, position { 0 }, bytes { 0 };
    static void members(auto& m, auto&& f) { f(m.stream, m.position, m.bytes); }
};
struct Heard {                                         // whoever reads has read to there
    static constexpr std::uint32_t kNumber = 106;
    std::uint32_t stream { 1 }, position { 0 }, lacked { 0 }, delay { 0 };
    static void members(auto& m, auto&& f) { f(m.stream, m.position, m.lacked, m.delay); }
};

// User → provider, where the part `latency` is stated: how long its frames may lie at the provider, beside those in the ring (§5.8).
struct Latency {
    static constexpr std::uint32_t kNumber = 107;
    std::uint32_t stream { 1 };
    std::uint64_t most { 0 };                          // nanoseconds; 0: as little as can be kept up
    static void members(auto& m, auto&& f) { f(m.stream, m.most); }
};

using Own = std::variant<Endpoint, Open, Start, Stop, Volume, Close, Tell, Reached, Closed, Sound, Heard, Latency>;
using Message = wire::Join<provider::Common, Own>;

std::vector<std::byte> encode(const Message& message);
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

template <> struct openhal::wire::Range<openhal::audio::Direction> {
    static constexpr auto first = openhal::audio::Direction::output, last = openhal::audio::Direction::input;
};
template <> struct openhal::wire::Range<openhal::audio::Sample> {
    static constexpr auto first = openhal::audio::Sample::integer16, last = openhal::audio::Sample::float32;
};

namespace openhal::audio {

std::vector<std::byte> encode(const Message& message) { return wire::encode(message); }
std::expected<Message, std::string> decode(std::span<const std::byte> bytes) { return wire::decode<Message>(bytes); }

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
