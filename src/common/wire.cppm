// openhal.wire: how what two sides say to each other is written as bytes (SPEC.md §3.11), whichever device it is about.
//
// One message is a 32-bit number and then its members in order, little-endian; a string or a list is a 32-bit count and then
// its elements; an enumeration is 32 bits, a truth 8. A message is a struct that says both of itself:
//
//     struct Forget {
//         static constexpr std::uint32_t kNumber = 7;
//         std::uint32_t memory { 0 };
//         static void members(auto& m, auto&& f) { f(m.memory); }
//     };
//
// and `static constexpr std::size_t kHandles`, or `std::size_t handles() const`, where handles travel beside it.
export module openhal.wire;

import std;

export namespace openhal::wire {

inline constexpr std::size_t kMaxMessage = 4096, kMostHandles = 8;    // of one message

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
    // A list of names and values.
    void put(const std::map<std::string, std::string>& v) {
        put(static_cast<std::uint32_t>(v.size()));
        for (const auto& [name, value] : v) put(name), put(value);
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
    void get(std::map<std::string, std::string>& v) {
        const auto n = count();
        v.clear();
        for (std::size_t i = 0; i < n && good; ++i) {
            std::string name;
            get(name), get(v[name]);
        }
    }
    template <class T> void get(std::vector<T>& v) {
        const auto n = count();
        v.clear();
        for (std::size_t i = 0; i < n && good; ++i) get(v.emplace_back());
    }
    // A list of these says what there is to choose from: one that is not known is none for whoever reads it.
    template <class E> requires requires { Range<E>::last; } void get(std::vector<E>& v) {
        const auto n = count();
        v.clear();
        for (std::size_t i = 0; i < n && good; ++i)
            if (const auto one = number(4); one >= static_cast<std::uint32_t>(Range<E>::first) && one <= static_cast<std::uint32_t>(Range<E>::last)) v.push_back(static_cast<E>(one));
    }

private:
    // Every element takes at least one byte, so a count beyond what is left is not a count.
    std::size_t count() {
        const auto n = static_cast<std::size_t>(number(4));
        if (n > in.size()) { good = false; return 0; }
        return n;
    }
};

// The messages of several variants in one: what a connection carries that several classes of devices share.
template <class... Variants> struct Joined;
template <class... M> struct Joined<std::variant<M...>> { using type = std::variant<M...>; };
template <class... A, class... B, class... Rest>
struct Joined<std::variant<A...>, std::variant<B...>, Rest...> : Joined<std::variant<A..., B...>, Rest...> {};
template <class... Variants> using Join = typename Joined<Variants...>::type;

// No two messages of a variant have one number.
template <class... M>
consteval bool distinct(std::type_identity<std::variant<M...>>) {
    std::array numbers{M::kNumber...};
    std::ranges::sort(numbers);
    return std::ranges::adjacent_find(numbers) == numbers.end();
}

template <class Message>
std::uint32_t number_of(const Message& message) {
    return std::visit([]<class M>(const M&) { return M::kNumber; }, message);
}

// How many handles travel beside a message.
template <class Message>
std::size_t handles_of(const Message& message) {
    return std::visit([]<class M>(const M& m) -> std::size_t {
        if constexpr (requires { m.handles(); }) return m.handles();
        else if constexpr (requires { M::kHandles; }) return M::kHandles;
        else return 0;
    }, message);
}

template <class Message>
std::vector<std::byte> encode(const Message& message) {
    Writer writer;
    std::visit([&]<class M>(const M& m) {
        writer.put(M::kNumber);
        M::members(m, [&](const auto&... each) { (writer.put(each), ...); });
    }, message);
    return std::move(writer.out);
}

// The error says why the bytes are not a message; nothing in them is trusted.
template <class Message>
std::expected<Message, std::string> decode(std::span<const std::byte> bytes) {
    static_assert(distinct(std::type_identity<Message>{}));
    Reader        reader {bytes};
    std::uint32_t number = 0;
    reader.get(number);
    std::optional<Message> message;
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        ((number == std::variant_alternative_t<I, Message>::kNumber ? void(message.emplace(std::in_place_index<I>)) : void()), ...);
    }(std::make_index_sequence<std::variant_size_v<Message>>{});
    if (!reader.good || !message) return std::unexpected(std::format("a message of an unknown kind ({})", number));
    std::visit([&]<class M>(M& m) { M::members(m, [&](auto&... each) { (reader.get(each), ...); }); }, *message);
    if (!reader.good || !reader.in.empty()) return std::unexpected(std::format("a malformed message of kind {}", number));
    return *std::move(message);
}

}  // namespace openhal::wire
