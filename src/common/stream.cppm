// openhal.stream: the same conversation where the two sides share no memory and pass no handles (SPEC.md §3.13): over a network, or
// through a machine's channel. What a message would have in memory or in a file comes after it, compressed where that is shorter.
export module openhal.stream;

import std;

export namespace openhal::stream {

// A message as its class writes it, and what belongs to it.
struct Carried {
    std::vector<std::byte> message, content;
};

inline constexpr std::uint64_t kMostContent = 1u << 28;
// How many bytes belong to a message; the error says why a stream does not carry it. Of openhal's classes it is this one; another
// standard that speaks so has its own.
using Measure = std::function<std::expected<std::uint64_t, std::string>(std::span<const std::byte> message)>;
std::expected<std::uint64_t, std::string> content_of(std::span<const std::byte> message);
// Of a picture so large: its rows without gaps; of a frame those of what changed, four numbers a rectangle, all of it where none is said.
std::expected<std::uint64_t, std::string> picture(std::uint64_t width, std::uint64_t height, std::span<const std::uint32_t> changed = {});

// As it goes; nothing where the content is not as long as it is to be, or a stream carries no such message.
std::optional<std::vector<std::byte>> pack(const Carried& carried, const Measure& measure = content_of);

// What comes, in whatever pieces.
class Reader {
public:
    explicit Reader(Measure measure = content_of) : measure_{std::move(measure)} {}
    void feed(std::span<const std::byte> bytes) { come_.insert(come_.end(), bytes.begin(), bytes.end()); }
    // The next that is whole; nothing while there is none. An error ends the conversation.
    std::expected<std::optional<Carried>, std::string> next();

private:
    Measure                measure_;
    std::vector<std::byte> come_;
    std::size_t            taken_ { 0 };
};

// One block of LZ4 (lz4.org, "LZ4 Block Format Description"), and what it holds, where that is so many bytes.
std::vector<std::byte> compress(std::span<const std::byte> in);
std::optional<std::vector<std::byte>> expand(std::span<const std::byte> in, std::size_t size);

}  // namespace openhal::stream

module :private;

import openhal.audio;
import openhal.display;

namespace openhal::stream {

std::expected<std::uint64_t, std::string> picture(std::uint64_t width, std::uint64_t height, std::span<const std::uint32_t> changed) {
    if (width > 16384 || height > 16384 || changed.size() % 4 != 0) return std::unexpected("no picture is as large");
    if (changed.empty()) return width * height * 4;
    std::uint64_t all = 0;
    for (std::size_t i = 0; i < changed.size(); i += 4) {
        const std::uint64_t x = changed[i], y = changed[i + 1], w = changed[i + 2], h = changed[i + 3];
        if (x + w > width || y + h > height) return std::unexpected("what changed lies outside of the picture");
        all += w * h * 4;
    }
    return all;
}

std::expected<std::uint64_t, std::string> content_of(std::span<const std::byte> message) {
    namespace d = openhal::display;
    namespace a = openhal::audio;
    namespace p = openhal::provider;
    const auto number = static_cast<std::uint32_t>(wire::Reader{message}.number(4));
    const auto of = [&](const auto& decoded) -> std::expected<std::uint64_t, std::string> {
        if (!decoded) return std::unexpected(decoded.error());
        return std::visit([&]<class M>(const M& m) -> std::expected<std::uint64_t, std::string> {
            if constexpr (std::same_as<M, p::Memory> || std::same_as<M, p::Forget> || std::same_as<M, d::Files> || std::same_as<M, d::Reader> || std::same_as<M, a::Tell> || std::same_as<M, a::Reached>)
                return std::unexpected(std::format("a stream does not carry this message {}", number));
            else if constexpr (std::same_as<M, d::Frame>) return picture(m.width, m.height, m.changed);
            else if constexpr (std::same_as<M, d::Pointer>) return m.memory ? picture(m.width, m.height) : 0;
            else if constexpr (std::same_as<M, d::Set>) return m.icon ? picture(m.icon_side, m.icon_side) : 0;
            else if constexpr (std::same_as<M, d::Give>) return m.there ? m.bytes : 0;
            else if constexpr (std::same_as<M, d::File> || std::same_as<M, d::Coded> || std::same_as<M, a::Sound>) return m.bytes;
            else return 0;
        }, *decoded);
    };
    // The numbers of a class are its own (§3.11), and what every class says is in each.
    const auto bytes = number >= p::numbers::audio && number < p::numbers::gpu ? of(a::decode(message)) : of(d::decode(message));
    if (bytes && *bytes > kMostContent) return std::unexpected("more than a stream carries at once");
    return bytes;
}

std::optional<std::vector<std::byte>> pack(const Carried& c, const Measure& measure) {
    const auto size = measure(c.message);
    if (!size || *size != c.content.size() || *size > kMostContent || c.message.size() > wire::kMaxMessage) return std::nullopt;
    wire::Writer out;
    out.put(static_cast<std::uint32_t>(c.message.size()));
    out.out.append_range(c.message);
    if (*size == 0) return std::move(out.out);
    const auto packed = compress(c.content);
    const auto& goes = packed.size() < c.content.size() ? packed : c.content;
    out.put(static_cast<std::uint32_t>(goes.size()));
    out.out.append_range(goes);
    return std::move(out.out);
}

std::expected<std::optional<Carried>, std::string> Reader::next() {
    const auto there = std::span<const std::byte>(come_).subspan(taken_);
    const auto number = [&](std::size_t at) { return static_cast<std::uint32_t>(wire::Reader{there.subspan(at)}.number(4)); };
    if (there.size() < 4) return std::nullopt;
    const std::size_t length = number(0);
    if (length > wire::kMaxMessage) return std::unexpected("a message longer than one is");
    if (there.size() < 4 + length) return std::nullopt;
    const auto message = there.subspan(4, length);
    const auto size = measure_(message);
    if (!size) return std::unexpected(size.error());
    if (*size > kMostContent) return std::unexpected("more than a stream carries at once");
    Carried     c{{message.begin(), message.end()}, {}};
    std::size_t end = 4 + length;
    if (*size > 0) {
        if (there.size() < end + 4) return std::nullopt;
        const std::size_t goes = number(end);
        if (goes > *size) return std::unexpected("more follows a message than belongs to it");
        if (there.size() < end + 4 + goes) return std::nullopt;
        const auto bytes = there.subspan(end + 4, goes);
        if (goes == *size) c.content.assign(bytes.begin(), bytes.end());
        else if (auto whole = expand(bytes, static_cast<std::size_t>(*size))) c.content = *std::move(whole);
        else return std::unexpected("what follows a message is not what it says");
        end += 4 + goes;
    }
    taken_ += end;
    if (taken_ == come_.size() || taken_ > 1u << 20) come_.erase(come_.begin(), come_.begin() + static_cast<std::ptrdiff_t>(taken_)), taken_ = 0;
    return c;
}

// ── LZ4 ─────────────────────────────────────────────────────────────

namespace {
constexpr std::size_t kLeastMatch = 4, kLastLiterals = 5, kMatchesEnd = 12, kFarthest = 0xffff;
constexpr int         kHashBits = 14;

void put_length(std::vector<std::byte>& out, std::size_t n) {
    for (; n >= 255; n -= 255) out.push_back(std::byte{255});
    out.push_back(static_cast<std::byte>(n));
}
}  // namespace

// A greedy one: where the last four bytes with the same hash were is all it remembers, which suffices for a picture's runs.
std::vector<std::byte> compress(std::span<const std::byte> in) {
    const auto four = [&](std::size_t at) {
        std::uint32_t v;
        std::memcpy(&v, in.data() + at, 4);
        return v;
    };
    std::vector<std::byte> out;
    out.reserve(in.size() / 2 + 16);
    std::vector<std::uint32_t> last(std::size_t{1} << kHashBits, 0);
    std::size_t                 begun = 0;
    const auto put = [&](std::size_t literals_end, std::size_t match, std::size_t back) {
        const std::size_t literals = literals_end - begun, more = match ? match - kLeastMatch : 0;
        out.push_back(static_cast<std::byte>(std::min<std::size_t>(literals, 15) << 4 | std::min<std::size_t>(more, 15)));
        if (literals >= 15) put_length(out, literals - 15);
        const auto from = in.subspan(begun, literals);
        out.insert(out.end(), from.begin(), from.end());
        if (!match) return;
        out.push_back(static_cast<std::byte>(back)), out.push_back(static_cast<std::byte>(back >> 8));
        if (more >= 15) put_length(out, more - 15);
    };
    if (in.size() > kMatchesEnd)
        for (std::size_t i = 0; i < in.size() - kMatchesEnd;) {
            auto&             slot = last[(four(i) * 2654435761u) >> (32 - kHashBits)];
            const std::size_t there = std::exchange(slot, static_cast<std::uint32_t>(i));
            if (there >= i || i - there > kFarthest || four(there) != four(i)) {
                ++i;
                continue;
            }
            std::size_t length = kLeastMatch;
            while (length < in.size() - kLastLiterals - i && in[there + length] == in[i + length]) ++length;
            put(i, length, i - there);
            begun = i += length;
        }
    put(in.size(), 0, 0);
    return out;
}

std::optional<std::vector<std::byte>> expand(std::span<const std::byte> in, std::size_t size) {
    std::vector<std::byte> out;
    out.reserve(size);
    std::size_t at = 0;
    const auto  length = [&](std::size_t n) -> std::optional<std::size_t> {
        for (bool more = n == 15; more;) {
            if (at == in.size()) return std::nullopt;
            const auto b = std::to_integer<std::size_t>(in[at++]);
            n += b;
            more = b == 255;
        }
        return n;
    };
    while (at < in.size()) {
        const auto token = std::to_integer<std::size_t>(in[at++]);
        const auto literals = length(token >> 4);
        if (!literals || *literals > in.size() - at || *literals > size - out.size()) return std::nullopt;
        const auto from = in.subspan(at, *literals);
        out.insert(out.end(), from.begin(), from.end());
        at += *literals;
        if (at == in.size()) break;    // the last sequence has no match
        if (in.size() - at < 2) return std::nullopt;
        const auto back = std::to_integer<std::size_t>(in[at]) | std::to_integer<std::size_t>(in[at + 1]) << 8;
        at += 2;
        const auto match = length(token & 15);
        if (!match || back == 0 || back > out.size() || *match + kLeastMatch > size - out.size()) return std::nullopt;
        // One after another: a match may reach into what it makes.
        for (std::size_t i = 0; i < *match + kLeastMatch; ++i) out.push_back(out[out.size() - back]);
    }
    if (out.size() != size) return std::nullopt;
    return out;
}

}  // namespace openhal::stream
