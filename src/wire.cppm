// openhal.wire: how what a provider and whoever uses it say to each other is written as bytes (SPEC.md §9.9): the
// processors of a machine (`openhal.cpu`) and a graphics card (`openhal.gpu`) alike.
//
// One message is a 32-bit number, its place among the messages from 1, and then its members in order, little-endian; a
// string or a list is a 32-bit count and then its elements; an enumeration is 32 bits, a truth 8.
export module openhal.wire;

import std;

export namespace openhal::wire {

// The first and the last value of an enumeration that is a member of a message.
template <class E> struct Range;

struct Writer {
    std::vector<std::byte> out;

    void number(std::uint64_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::byte>(value >> (8 * i)));
    }
    void put(std::byte v) { out.push_back(v); }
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

// Nothing it reads is trusted: what is no message leaves it no longer `good`.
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
    void get(std::byte& v) { v = static_cast<std::byte>(number(1)); }
    void get(std::uint32_t& v) { v = static_cast<std::uint32_t>(number(4)); }
    void get(std::uint64_t& v) { v = number(8); }
    void get(bool& v) { v = number(1) != 0; }
    template <class E> requires std::is_enum_v<E> void get(E& v) {
        const auto n = static_cast<std::uint32_t>(number(4));
        if (n < static_cast<std::uint32_t>(Range<E>::first) || n > static_cast<std::uint32_t>(Range<E>::last)) good = false;
        v = static_cast<E>(n);
    }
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
    // Every element takes at least one byte, so a count beyond what is left is not a count.
    std::size_t count() {
        const auto n = static_cast<std::size_t>(number(4));
        if (n > in.size()) { good = false; return 0; }
        return n;
    }
};

// `Message` is a variant of the messages in the wire's order; `members(m, f)` calls `f` with all members of one, in order.
template <class Message, class Members>
std::vector<std::byte> encode(const Message& message, Members members) {
    Writer writer;
    writer.put(static_cast<std::uint32_t>(message.index() + 1));
    std::visit([&](const auto& m) { members(m, [&](const auto&... each) { (writer.put(each), ...); }); }, message);
    return std::move(writer.out);
}

template <class Message, class Members>
std::expected<Message, std::string> decode(std::span<const std::byte> bytes, Members members) {
    Reader        reader {bytes};
    std::uint32_t kind = 0;
    reader.get(kind);
    std::optional<Message> message;
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        ((kind == I + 1 ? void(message.emplace(std::in_place_index<I>)) : void()), ...);
    }(std::make_index_sequence<std::variant_size_v<Message>>{});
    if (!reader.good || !message) return std::unexpected(std::format("a message of an unknown kind ({})", kind));
    std::visit([&](auto& m) { members(m, [&](auto&... each) { (reader.get(each), ...); }); }, *message);
    if (!reader.good || !reader.in.empty()) return std::unexpected(std::format("a malformed message of kind {}", kind));
    return *std::move(message);
}

}  // namespace openhal::wire
