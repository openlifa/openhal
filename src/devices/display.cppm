// openhal.display: displays across a boundary (SPEC.md §6) -- what a provider and whoever draws upon its displays say to each
// other. A position is upon a display, so the connection carries input as well (`openhal.input`).
//
// Pictures are not among these messages: they lie in memory both sides map.
export module openhal.display;

import std;
export import openhal.input;
export import openhal.provider;

export namespace openhal::display {

inline constexpr std::uint32_t    kAskedFor = 1u << 31;        // the first number of a display its user asks for
inline constexpr std::uint32_t    kDensity = 120;              // one device pixel a logical one
inline constexpr std::string_view kInterface = "openhal.display@0.7";

// The parts of a provider that are this class's (§6.3).
namespace part {
inline constexpr std::string_view display = "display", hosted = "hosted", pointers = "pointers", text = "text", exchange = "exchange", drop = "drop",
                                  pick = "pick", subject = "subject", program = "program";
}

// Where a display comes from (§6.1).
enum class Origin : std::uint8_t { physical, hosted, virtual_, remote };
constexpr std::string_view name_of(Origin origin) {
    switch (origin) {
        case Origin::physical: return "physical";
        case Origin::hosted:   return "hosted";
        case Origin::virtual_: return "virtual";
        case Origin::remote:   return "remote";
    }
    return "virtual";
}

// Device pixels, and thousandths of a picture a second (0: not known).
struct Mode {
    std::uint32_t width { 0 }, height { 0 }, refresh { 0 };
    bool operator==(const Mode&) const = default;
    constexpr std::uint64_t packed() const { return std::uint64_t{width & 0xffff} << 48 | std::uint64_t{height & 0xffff} << 32 | refresh; }
    static constexpr Mode of(std::uint64_t p) {
        return {static_cast<std::uint32_t>(p >> 48), static_cast<std::uint32_t>(p >> 32 & 0xffff), static_cast<std::uint32_t>(p)};
    }
};

// Pixels from the top left.
struct Rect {
    std::int32_t x { 0 }, y { 0 }, width { 0 }, height { 0 };
    bool operator==(const Rect&) const = default;
};
std::vector<std::uint32_t> packed(std::span<const Rect> rects);
// Whole rectangles only: what is left over is none.
std::vector<Rect> rects_of(std::span<const std::uint32_t> numbers);

// Provider → user, for each display after the message that says it is there, and when it is other than it was.
struct Display {
    static constexpr std::uint32_t kNumber = 32;
    std::uint32_t              display { 0 };
    Origin                     origin { Origin::physical };
    std::uint32_t              width_mm { 0 }, height_mm { 0 };
    std::uint32_t              turned { 0 };           // how the panel is mounted: 0, 90, 180, 270
    std::uint32_t              density { kDensity };   // 120ths of a device pixel for a logical one
    std::uint64_t              mode { 0 };
    std::vector<std::uint64_t> modes;
    static void members(auto& m, auto&& f) { f(m.display, m.origin, m.width_mm, m.height_mm, m.turned, m.density, m.mode, m.modes); }
};

// User → provider.
struct Take {
    static constexpr std::uint32_t kNumber = 33;
    std::uint32_t display { 0 };
    std::uint64_t mode { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.mode); }
};
struct Leave {
    static constexpr std::uint32_t kNumber = 34;
    std::uint32_t display { 0 };
    static void members(auto& m, auto&& f) { f(m.display); }
};
struct Frame {
    static constexpr std::uint32_t kNumber = 35;
    std::uint32_t              display { 0 };
    std::uint64_t              number { 0 };
    std::uint32_t              memory { 0 };
    std::uint64_t              offset { 0 };
    std::uint32_t              stride { 0 }, width { 0 }, height { 0 };
    std::vector<std::uint32_t> changed;                // `packed` rectangles; none: all of it
    static void members(auto& m, auto&& f) { f(m.display, m.number, m.memory, m.offset, m.stride, m.width, m.height, m.changed); }
};
struct Shown {                                         // provider → user
    static constexpr std::uint32_t kNumber = 36;
    std::uint32_t display { 0 };
    std::uint64_t number { 0 }, when { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.number, m.when); }
};
struct Pointer {
    static constexpr std::uint32_t kNumber = 37;
    std::uint32_t display { 0 };
    std::string   name;                                // one of the system's, or
    std::uint32_t memory { 0 };                        // a picture; neither: none is shown
    std::uint64_t offset { 0 };
    std::uint32_t width { 0 }, height { 0 }, hot_x { 0 }, hot_y { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.name, m.memory, m.offset, m.width, m.height, m.hot_x, m.hot_y); }
};
struct Point {
    static constexpr std::uint32_t kNumber = 38;
    std::uint32_t display { 0 }, x { 0 }, y { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.x, m.y); }
};

// A display of the system beneath (§6.7), and what it is to another.
enum class As : std::uint8_t { window, dialog, modal, menu, list, tip };
constexpr bool beside(As as) { return as >= As::menu; }    // it has a place upon the other, and goes when a person presses elsewhere
struct Open {
    static constexpr std::uint32_t kNumber = 39;
    std::uint32_t display { kAskedFor };
    std::string   title;
    std::uint32_t width { 0 }, height { 0 };
    bool          framed { true };
    As            as { As::window };
    std::uint32_t of { 0 }, x { 0 }, y { 0 };          // another, and where upon it, two's complement
    static void members(auto& m, auto&& f) { f(m.display, m.title, m.width, m.height, m.framed, m.as, m.of, m.x, m.y); }
};
struct Shut {
    static constexpr std::uint32_t kNumber = 40;
    std::uint32_t display { 0 };
    static void members(auto& m, auto&& f) { f(m.display); }
};
struct Asked {                                         // provider → user: a person closes it
    static constexpr std::uint32_t kNumber = 41;
    std::uint32_t display { 0 };
    static void members(auto& m, auto&& f) { f(m.display); }
};
namespace is { inline constexpr std::uint32_t typed_to = 1, seen = 2, maximised = 4, whole_screen = 8, put_away = 16, before_others = 32; }
struct State {                                         // provider → user
    static constexpr std::uint32_t kNumber = 42;
    std::uint32_t display { 0 }, flags { 0 };
    std::uint32_t room_x { 0 }, room_y { 0 }, room_width { 0 }, room_height { 0 };    // the screen, from its own top left; no size: not known
    static void members(auto& m, auto&& f) { f(m.display, m.flags, m.room_x, m.room_y, m.room_width, m.room_height); }
};
struct Set {
    static constexpr std::uint32_t kNumber = 43;
    std::uint32_t display { 0 };
    std::string   title;
    std::uint32_t flags { 0 }, least_width { 0 }, least_height { 0 }, most_width { 0 }, most_height { 0 };
    std::uint32_t width { 0 }, height { 0 };           // 0: as it is
    std::uint32_t icon { 0 };                          // a memory with a picture as high as wide, or 0: none
    std::uint64_t icon_offset { 0 };
    std::uint32_t icon_side { 0 };
    static void members(auto& m, auto&& f) {
        f(m.display, m.title, m.flags, m.least_width, m.least_height, m.most_width, m.most_height, m.width, m.height, m.icon, m.icon_offset, m.icon_side);
    }
};
namespace area { inline constexpr std::uint32_t move = 0, top_left = 1, top = 2, top_right = 3, right = 4, bottom_right = 5, bottom = 6,
                                                bottom_left = 7, left = 8, put_away = 9, maximise = 10, close = 11; }
struct Areas {
    static constexpr std::uint32_t kNumber = 44;
    std::uint32_t              display { 0 };
    std::vector<std::uint32_t> areas;                  // five each: what, and a rectangle
    static void members(auto& m, auto&& f) { f(m.display, m.areas); }
};
struct Menu {
    static constexpr std::uint32_t kNumber = 45;
    std::uint32_t display { 0 }, x { 0 }, y { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.x, m.y); }
};
struct Hold {
    static constexpr std::uint32_t kNumber = 46;
    std::uint32_t display { 0 };
    bool          pointer { false }, keys { false };
    static void members(auto& m, auto&& f) { f(m.display, m.pointer, m.keys); }
};

// What passes between the two systems (§6.8).
enum class Purpose : std::uint8_t { text, secret, number, address, lines };
struct Typing {
    static constexpr std::uint32_t kNumber = 47;
    std::uint32_t display { 0 };
    bool          wanted { false };
    std::uint32_t x { 0 }, y { 0 }, width { 0 }, height { 0 };
    Purpose       purpose { Purpose::text };
    static void members(auto& m, auto&& f) { f(m.display, m.wanted, m.x, m.y, m.width, m.height, m.purpose); }
};
struct Text {                                          // provider → user
    static constexpr std::uint32_t kNumber = 48;
    std::uint32_t display { 0 };
    bool          typed { true };
    std::string   text;
    std::uint32_t begin { 0 }, end { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.typed, m.text, m.begin, m.end); }
};
enum class Place : std::uint8_t { clipboard, over };
struct Offer {
    static constexpr std::uint32_t kNumber = 49;
    Place                    place { Place::clipboard };
    std::uint64_t            number { 0 };
    std::uint32_t            display { 0 }, x { 0 }, y { 0 };
    bool                     dropped { false };
    std::vector<std::string> types;
    static void members(auto& m, auto&& f) { f(m.place, m.number, m.display, m.x, m.y, m.dropped, m.types); }
};
struct Ask {
    static constexpr std::uint32_t kNumber = 50;
    std::uint64_t number { 0 };
    std::string   type;
    static void members(auto& m, auto&& f) { f(m.number, m.type); }
};
struct Give {                                          // + the file, where it is there
    static constexpr std::uint32_t kNumber = 51;
    std::uint64_t number { 0 };
    std::string   type;
    bool          there { false };
    std::uint64_t bytes { 0 };
    std::size_t handles() const { return there ? 1 : 0; }
    static void members(auto& m, auto&& f) { f(m.number, m.type, m.there, m.bytes); }
};
struct Files {                                         // provider → user, + a handle for each
    static constexpr std::uint32_t kNumber = 52;
    std::uint64_t            number { 0 };
    std::vector<std::string> names;
    bool                     more { false };
    std::size_t handles() const { return names.size(); }
    static void members(auto& m, auto&& f) { f(m.number, m.names, m.more); }
};
inline constexpr std::uint64_t kPicked = 1ull << 63;    // the first number of a `Pick`; an offer's is below
enum class What : std::uint8_t { file, files, directory, save };
struct Pick {
    static constexpr std::uint32_t kNumber = 53;
    std::uint64_t            number { 0 };
    std::uint32_t            display { 0 };
    What                     what { What::file };
    std::string              title, name;
    std::vector<std::string> endings;
    static void members(auto& m, auto&& f) { f(m.number, m.display, m.what, m.title, m.name, m.endings); }
};
enum class Known : std::uint8_t { unknown, no, yes };
struct Looks {                                         // provider → user
    static constexpr std::uint32_t kNumber = 54;
    Known dark { Known::unknown }, still { Known::unknown };
    static void members(auto& m, auto&& f) { f(m.dark, m.still); }
};

// Over a stream of bytes alone (§6.14, §6.15).
struct Shifted {                                       // what lay there lies elsewhere now; before the frame
    static constexpr std::uint32_t kNumber = 55;
    std::uint32_t display { 0 }, from_x { 0 }, from_y { 0 }, width { 0 }, height { 0 }, x { 0 }, y { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.from_x, m.from_y, m.width, m.height, m.x, m.y); }
};
struct File {                                          // provider → user, in the place of `files`; what it holds follows it
    static constexpr std::uint32_t kNumber = 56;
    std::uint64_t number { 0 };
    std::string   name;                                // empty: no more of them
    std::uint64_t bytes { 0 };
    static void members(auto& m, auto&& f) { f(m.number, m.name, m.bytes); }
};
// A rectangle of the frame that comes next, in another form than pixels (§6.16): its bytes follow it.
struct Coded {
    static constexpr std::uint32_t kNumber = 57;
    std::uint32_t display { 0 }, sequence { 0 };
    std::string   form;                                // `hevc`, and the others of openhal.codec; or another's, by its name and version
    bool          whole { false };                     // refers to none before it
    std::uint32_t x { 0 }, y { 0 }, width { 0 }, height { 0 }, bytes { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.sequence, m.form, m.whole, m.x, m.y, m.width, m.height, m.bytes); }
};
struct Decodes {                                       // provider → user: the forms it reads
    static constexpr std::uint32_t kNumber = 58;
    std::uint32_t            display { 0 };
    std::vector<std::string> forms;
    static void members(auto& m, auto&& f) { f(m.display, m.forms); }
};
struct Lacking {                                       // provider → user: the next of this sequence is to be whole
    static constexpr std::uint32_t kNumber = 59;
    std::uint32_t display { 0 }, sequence { 0 };
    static void members(auto& m, auto&& f) { f(m.display, m.sequence); }
};

// What a picture means, for who has the system read it to them (§6.19 to §6.22).
struct Speaks {                                        // user → provider
    static constexpr std::uint32_t kNumber = 60;
    std::uint32_t display { 0 };
    std::string   protocol;                            // "openmui.tree@0.1"; empty: none any more
    std::string   node;                                // whose picture the display is; empty: of the whole
    static void members(auto& m, auto&& f) { f(m.display, m.protocol, m.node); }
};
// The most who reads may have done: openas's effects.
enum class May : std::uint8_t { read, reversible, irreversible, external };
struct Reader {                                        // provider → user; + the user's end of the connection
    static constexpr std::uint32_t kNumber = 61;
    std::string protocol;
    May         most { May::read };
    std::size_t handles() const { return 1; }
    static void members(auto& m, auto&& f) { f(m.protocol, m.most); }
};

// ── whose a window is (§6.23) ───────────────────────────────────────

struct Program {                                       // user → provider: of the displays that are opened after it
    static constexpr std::uint32_t kNumber = 62;
    std::string name;                                  // "org.example.notes"; empty: the provider's own
    static void members(auto& m, auto&& f) { f(m.name); }
};
constexpr bool names_program(std::string_view name) {
    const auto part = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; };
    if (name.empty() || name.size() > 128) return false;
    bool begun = false;
    for (const char c : name) {
        if (c == '.' ? !begun : !part(c)) return false;
        begun = c != '.';
    }
    return begun;
}

using Own = std::variant<Display, Take, Leave, Frame, Shown, Pointer, Point, Open, Shut, Asked, State, Set, Areas, Menu, Hold, Typing, Text, Offer, Ask,
                         Give, Files, Pick, Looks, Shifted, File, Coded, Decodes, Lacking, Speaks, Reader, Program>;
using Message = wire::Join<provider::Common, Own, input::Own>;

std::vector<std::byte> encode(const Message& message);
std::expected<Message, std::string> decode(std::span<const std::byte> bytes);

// Whether a picture lies within a memory of so many bytes, and is one: a provider asks before it reads (§3.12).
bool lies_within(std::uint64_t memory, std::uint64_t offset, std::uint32_t stride, std::uint32_t width, std::uint32_t height);

}  // namespace openhal::display

module :private;

namespace openhal::display {
template <class E, E Last> struct From0 { static constexpr E first {}, last { Last }; };
}
template <> struct openhal::wire::Range<openhal::display::Origin> : openhal::display::From0<openhal::display::Origin, openhal::display::Origin::remote> {};
template <> struct openhal::wire::Range<openhal::display::As> : openhal::display::From0<openhal::display::As, openhal::display::As::tip> {};
template <> struct openhal::wire::Range<openhal::display::Purpose> : openhal::display::From0<openhal::display::Purpose, openhal::display::Purpose::lines> {};
template <> struct openhal::wire::Range<openhal::display::Place> : openhal::display::From0<openhal::display::Place, openhal::display::Place::over> {};
template <> struct openhal::wire::Range<openhal::display::What> : openhal::display::From0<openhal::display::What, openhal::display::What::save> {};
template <> struct openhal::wire::Range<openhal::display::Known> : openhal::display::From0<openhal::display::Known, openhal::display::Known::yes> {};
template <> struct openhal::wire::Range<openhal::display::May> : openhal::display::From0<openhal::display::May, openhal::display::May::external> {};

namespace openhal::display {

std::vector<std::byte> encode(const Message& message) { return wire::encode(message); }
std::expected<Message, std::string> decode(std::span<const std::byte> bytes) { return wire::decode<Message>(bytes); }

std::vector<std::uint32_t> packed(std::span<const Rect> rects) {
    std::vector<std::uint32_t> out;
    out.reserve(rects.size() * 4);
    for (const auto& r : rects)
        for (const auto v : {r.x, r.y, r.width, r.height}) out.push_back(static_cast<std::uint32_t>(v));
    return out;
}

std::vector<Rect> rects_of(std::span<const std::uint32_t> numbers) {
    std::vector<Rect> out;
    for (std::size_t i = 0; i + 4 <= numbers.size(); i += 4) {
        const auto at = [&](std::size_t k) { return static_cast<std::int32_t>(numbers[i + k]); };
        out.push_back({at(0), at(1), at(2), at(3)});
    }
    return out;
}

bool lies_within(std::uint64_t memory, std::uint64_t offset, std::uint32_t stride, std::uint32_t width, std::uint32_t height) {
    if (width == 0 || height == 0 || width > 16384 || height > 16384 || stride < width * 4 || stride % 4 != 0 || offset % 4 != 0 || stride > 1u << 20) return false;
    const auto bytes = std::uint64_t{stride} * (height - 1) + width * 4;
    return offset <= memory && bytes <= memory - offset;
}

}  // namespace openhal::display
