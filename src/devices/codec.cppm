// openhal.codec: video across a boundary (SPEC.md §13) -- what a provider that encodes and decodes it and its user say to each other.
//
// Neither the pictures nor their bytes are among these messages: both lie in memory the two sides map. What the bytes say is the
// specification of their form.
export module openhal.codec;

import std;
export import openhal.provider;

export namespace openhal::codec {

inline constexpr std::string_view kInterface = "openhal.codec@0.8";

namespace part { inline constexpr std::string_view encode = "encode", decode = "decode"; }
namespace form { inline constexpr std::string_view hevc = "hevc", h264 = "h264", av1 = "av1", vp9 = "vp9"; }

enum class Way : std::uint8_t { encodes, decodes };

// What a picture's colours have: how many bits, and whether there are as many of them as of its light. A set is their sum.
namespace kind { inline constexpr std::uint32_t halved = 1, full = 2, deep = 4, deep_full = 8; }

// How many pictures come, what they may take together, and how good each is (§13.7).
struct Pace {
    std::uint32_t rate { 60'000 };                     // thousandths of a picture a second
    std::uint64_t bits { 0 };                          // a second; 0: no limit
    std::uint32_t quality { 75 };                      // 1 to 100
    constexpr bool taken() const { return rate >= 1 && rate <= 1'000'000 && quality >= 1 && quality <= 100; }
    bool operator==(const Pace&) const = default;
};

// Provider → user, for each form and way of a codec, after the message that says it is there; without a form: no more of them.
struct Can {
    static constexpr std::uint32_t kNumber = 192;
    std::uint32_t device { 0 };
    std::string   form;
    Way           way { Way::encodes };
    std::uint32_t kinds { kind::halved };
    std::uint32_t width { 0 }, height { 0 };           // the greatest it takes
    std::uint32_t rate { 0 };                          // pictures of that size a second; 0: not known
    bool          hardware { false };
    static void members(auto& m, auto&& f) { f(m.device, m.form, m.way, m.kinds, m.width, m.height, m.rate, m.hardware); }
};

// User → provider. A coder has a number of the user's choosing.
struct Open {
    static constexpr std::uint32_t kNumber = 193;
    std::uint32_t coder { 1 }, device { 0 };           // 0: any codec that can, hardware before others
    Way           way { Way::encodes };
    std::string   form;
    std::uint32_t kind { kind::halved };
    std::uint32_t width { 0 }, height { 0 };
    Pace          pace;
    static void members(auto& m, auto&& f) { f(m.coder, m.device, m.way, m.form, m.kind, m.width, m.height, m.pace.rate, m.pace.bits, m.pace.quality); }
};
struct Place {                                         // in memory the user gave
    std::uint32_t memory { 0 };
    std::uint64_t offset { 0 };
};
struct Code {
    static constexpr std::uint32_t kNumber = 194;
    std::uint32_t coder { 1 };
    std::uint64_t number { 0 };                        // greater than the one before
    bool          whole { false };                     // of an encoder: it is to refer to none before it
    Place         picture;
    std::uint32_t stride { 0 };
    Place         data;
    std::uint32_t bytes { 0 };                         // the room there is, or what there is to decode
    static void members(auto& m, auto&& f) { f(m.coder, m.number, m.whole, m.picture.memory, m.picture.offset, m.stride, m.data.memory, m.data.offset, m.bytes); }
};
struct Repace {
    static constexpr std::uint32_t kNumber = 196;
    std::uint32_t coder { 1 };
    Pace          pace;
    static void members(auto& m, auto&& f) { f(m.coder, m.pace.rate, m.pace.bits, m.pace.quality); }
};
struct Lost {                                          // whoever decodes has all up to this one, and not what came after it
    static constexpr std::uint32_t kNumber = 197;
    std::uint32_t coder { 1 };
    std::uint64_t number { 0 };
    static void members(auto& m, auto&& f) { f(m.coder, m.number); }
};
struct Close {
    static constexpr std::uint32_t kNumber = 198;
    std::uint32_t coder { 1 };
    static void members(auto& m, auto&& f) { f(m.coder); }
};

// Provider → user.
struct Coded {                                         // the answer to each `code`, in their order
    static constexpr std::uint32_t kNumber = 195;
    std::uint32_t coder { 1 };
    std::uint64_t number { 0 };
    bool          whole { false };
    std::uint32_t bytes { 0 };
    std::string   reason;                              // why it is not encoded, or not decoded; empty: it is
    static void members(auto& m, auto&& f) { f(m.coder, m.number, m.whole, m.bytes, m.reason); }
};
struct Closed {                                        // a coder that was not opened, or goes on no more
    static constexpr std::uint32_t kNumber = 199;
    std::uint32_t coder { 1 };
    std::string   reason;
    static void members(auto& m, auto&& f) { f(m.coder, m.reason); }
};

struct Read {                                          // an encoder looks at the picture no more; its answer is still to come
    static constexpr std::uint32_t kNumber = 200;
    std::uint32_t coder { 1 };
    std::uint64_t number { 0 };
    static void members(auto& m, auto&& f) { f(m.coder, m.number); }
};

using Own = std::variant<Can, Open, Code, Coded, Repace, Lost, Close, Closed, Read>;
using Message = wire::Join<provider::Common, Own>;

std::vector<std::byte> encode(const Message& message);
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

// Whether a coder can be of such pictures at all: a provider asks before it looks whether it has one that can.
constexpr bool taken(const Open& o) {
    const bool halved = o.kind == kind::halved || o.kind == kind::deep;
    return std::has_single_bit(o.kind) && o.kind <= kind::deep_full && o.width >= 16 && o.height >= 16 && o.width <= 16384 && o.height <= 16384
        && (!halved || (o.width % 2 == 0 && o.height % 2 == 0)) && o.pace.taken();
}

}  // namespace openhal::codec

module :private;

template <> struct openhal::wire::Range<openhal::codec::Way> {
    static constexpr auto first = openhal::codec::Way::encodes, last = openhal::codec::Way::decodes;
};

namespace openhal::codec {

std::vector<std::byte> encode(const Message& message) { return wire::encode(message); }
std::expected<Message, std::string> decode(std::span<const std::byte> bytes) { return wire::decode<Message>(bytes); }

}  // namespace openhal::codec
