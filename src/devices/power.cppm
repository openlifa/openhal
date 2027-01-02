// openhal.power: what a computer runs by, and what is left of it (SPEC.md §14) -- what a provider says of it. It is read, and
// changes nothing: a user has no message of this class.
export module openhal.power;

import std;
export import openhal.provider;

export namespace openhal::power {

inline constexpr std::string_view kInterface = "openhal.power@0.8";

namespace part { inline constexpr std::string_view supply = "supply", batteries = "batteries"; }

// Of the computer as a whole, once after the hello and again when it is other than it was.
struct Supply {
    static constexpr std::uint32_t kNumber = 224;
    Known outside { Known::unknown };                  // it runs by what comes from outside
    Known saves { Known::unknown };                    // it was asked to do less, for longer
    static void members(auto& m, auto&& f) { f(m.outside, m.saves); }
    bool operator==(const Supply&) const = default;
};

enum class Does : std::uint8_t { unknown, used, charged, kept };
enum class Stands : std::uint8_t { unknown, enough, low, critical };    // the system's word, and not a reader's

// Of each battery after the message that says it is there, and again when it is other than it was; of device 0: no more of them.
struct Battery {
    static constexpr std::uint32_t kNumber = 225;
    static constexpr std::uint32_t kNotKnown = 255;
    std::uint32_t device { 0 };
    bool          feeds { false };                     // the computer runs by it; else it is another device's: a mouse's, a headset's
    Does          does { Does::unknown };
    std::uint32_t charge { kNotKnown };                // hundredths of what it holds
    std::uint32_t left { 0 };                          // seconds until it is empty or full, as the system reckons; 0: not known
    Stands        stands { Stands::unknown };
    static void members(auto& m, auto&& f) { f(m.device, m.feeds, m.does, m.charge, m.left, m.stands); }
    constexpr bool taken() const { return charge <= 100 || charge == kNotKnown; }
    // Whether this is worth saying after `before`: the time left goes on by itself, and is no reason.
    constexpr bool other_than(const Battery& before) const {
        return feeds != before.feeds || does != before.does || charge != before.charge || stands != before.stands;
    }
    bool operator==(const Battery&) const = default;
};

using Own = std::variant<Supply, Battery>;
using Message = wire::Join<provider::Common, Own>;

std::vector<std::byte> encode(const Message& message);
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

// Whether a user has a reason to do less. What is not known is none.
constexpr bool is_short(const Supply& supply) { return supply.saves == Known::yes || supply.outside == Known::no; }

}  // namespace openhal::power

module :private;

template <> struct openhal::wire::Range<openhal::power::Does> {
    static constexpr auto first = openhal::power::Does::unknown, last = openhal::power::Does::kept;
};
template <> struct openhal::wire::Range<openhal::power::Stands> {
    static constexpr auto first = openhal::power::Stands::unknown, last = openhal::power::Stands::critical;
};

namespace openhal::power {

std::vector<std::byte> encode(const Message& message) { return wire::encode(message); }
std::expected<Message, std::string> decode(std::span<const std::byte> bytes) { return wire::decode<Message>(bytes); }

}  // namespace openhal::power
