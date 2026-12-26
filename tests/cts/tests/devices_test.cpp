// What the checks of displays, sound and disks hold (§3, §5, §6, §9.15), against pretended providers that keep the
// specification and others that break it.
import std;
import boost.ut;
import openhal.audio;
import openhal.conformance;
import openhal.conformance.audio;
import openhal.conformance.disk;
import openhal.conformance.display;
import openhal.disk;
import openhal.display;
import openhal.input;
import openhal.provider;

using namespace boost::ut;
using namespace openhal;

namespace {

using Bytes = std::shared_ptr<std::vector<std::byte>>;

// What was made, and the answers that wait to be read.
template <class Message>
struct Side {
    std::string         broken;
    std::vector<Bytes>   made;
    std::deque<Message> replies;
    bool                over { false };

    std::span<std::byte> memory(std::uint64_t bytes) { return *made.emplace_back(std::make_shared<std::vector<std::byte>>(static_cast<std::size_t>(bytes))); }
    std::optional<Message> receive() {
        if (replies.empty()) return std::nullopt;
        auto m = std::move(replies.front());
        replies.pop_front();
        return m;
    }

    std::map<std::uint32_t, Bytes> memories;
    void end(std::string why) {
        replies.push_back(provider::Ended{broken == "reason" ? "" : std::move(why)});
        over = true;
    }
    void hello(std::string_view interface, std::vector<std::string> parts) {
        provider::Hello h{.interfaces = {std::string(interface), std::string(input::kInterface)}, .parts = std::move(parts)};
        if (broken == "unit") h.memory_unit = 5000;
        if (broken == "interface") h.interfaces = {"another"};
        replies.push_back(h);
    }
    void there(std::uint32_t number, Kind kind, std::string id, std::string name) {
        if (broken != "there") replies.push_back(provider::There{number, {.kind = kind, .id = broken == "id" ? "" : std::move(id), .name = std::move(name)}});
    }
    void take(const auto&) {}
    void take(const provider::Memory& m) { memories[m.memory] = made.back(); }
    void take(const provider::Forget& f) { if (memories.erase(f.memory) == 0 && broken != "forgets") end("there is no such memory"); }
};

// A display kept in memory; with `hosted`, one that is asked for.
struct Pretended : Side<display::Message> {
    using Frame = display::Frame;
    struct Shown { std::uint32_t width { 0 }, height { 0 }; std::vector<std::uint32_t> pixels; };
    bool                           hosted;
    std::map<std::uint32_t, Shown> screens;

    explicit Pretended(bool asked_for, std::string what = "") : hosted(asked_for) {
        broken = std::move(what);
        std::vector<std::string> parts{std::string(display::part::display), std::string(input::part::input)};
        if (hosted) parts.emplace_back(display::part::hosted);
        hello(display::kInterface, parts);
        there(100, Kind::Input, "0", "keys and pointer");
        replies.push_back(input::Capabilities{.device = 100, .kinds = input::kind::keyboard | input::kind::pointer,
                                              .axes = {input::ev::abs_x, 0, 32767, input::ev::abs_y, 0, 32767}});
        if (!hosted) come(1, 320, 200);
    }
    void come(std::uint32_t id, std::uint32_t width, std::uint32_t height) {
        auto& s = screens[id];
        s.width = width;
        s.height = height;
        s.pixels.assign(std::size_t{width} * height, 0xff000000);
        const auto mode = display::Mode{width, height, 60000}.packed();
        there(id, Kind::Display, std::to_string(id), "pretended");
        replies.push_back(display::Display{.display = id, .origin = hosted ? display::Origin::hosted : display::Origin::virtual_, .mode = mode,
                                           .modes = broken == "modes" ? std::vector<std::uint64_t>{} : std::vector{mode}});
    }
    void send(const display::Message& m) {
        const auto read = display::decode(display::encode(m));
        expect(read.has_value()) << (read ? "" : read.error());
        if (!read || over) return;
        std::visit([&](const auto& x) { take(x); }, *read);
    }
    using Side::take;
    void take(const display::Open& o) { come(o.display, o.width, o.height); }
    void take(const display::Shut& s) { screens.erase(s.display); if (broken != "shut") replies.push_back(provider::Gone{s.display, "shut"}); }
    void take(const Frame& f) {
        const auto m = memories.find(f.memory);
        if (m == memories.end() || !display::lies_within(m->second->size(), f.offset, f.stride, f.width, f.height)) {
            if (broken != "outside") return end("a picture outside of its memory");
            return replies.push_back(display::Shown{f.display, f.number, f.number * 1000});    // and nothing was wrong with it
        }
        auto& s = screens[f.display];
        const auto all = display::Rect{0, 0, static_cast<std::int32_t>(f.width), static_cast<std::int32_t>(f.height)};
        auto rects = f.changed.empty() ? std::vector{all} : display::rects_of(f.changed);
        if (broken == "part") rects = {{0, 0, 8, 8}};
        for (const auto& r : rects)
            for (auto y = r.y; y < std::min<std::int32_t>(r.y + r.height, static_cast<std::int32_t>(s.height)); ++y)
                for (auto x = r.x; x < std::min<std::int32_t>(r.x + r.width, static_cast<std::int32_t>(s.width)); ++x)
                    if (y < all.height && x < all.width)
                        std::memcpy(&s.pixels[static_cast<std::size_t>(y) * s.width + static_cast<std::size_t>(x)],
                                    m->second->data() + f.offset + static_cast<std::size_t>(y) * f.stride + static_cast<std::size_t>(x) * 4, 4);
        if (broken != "shown") replies.push_back(display::Shown{f.display, f.number, broken == "when" ? 0u : f.number * 1000});
    }
    std::optional<conformance::Sight> sees(std::uint32_t id) {
        const auto& s = screens[id];
        return conformance::Sight{s.width, s.height, s.pixels};
    }
    bool types(std::uint32_t, const std::vector<input::Event>& events) {
        input::Report r{.device = broken == "device" ? 7u : 100u, .when = 5};
        for (const auto& e : events) r.events.push_back(e.packed());
        replies.push_back(r);
        return true;
    }
    bool points(std::uint32_t, std::uint32_t x, std::uint32_t y) {
        const auto at = [](std::uint16_t code, std::uint32_t v) { return input::Event{input::ev::abs, code, static_cast<std::int32_t>(v)}.packed(); };
        replies.push_back(input::Report{.device = 100, .when = 6, .events = {at(0, broken == "axis" ? x / 2 : x), at(1, y)}});
        return true;
    }
    bool resizes(std::uint32_t id, std::uint32_t w, std::uint32_t h) { come(id, w, h); return true; }
    bool closes(std::uint32_t id) { if (broken != "asked") replies.push_back(display::Asked{id}); return true; }
};

// A player with no loudspeaker, that hears whatever is asked about at once.
struct Player : Side<audio::Message> {
    struct Stream { Bytes memory; audio::Ring ring; bool runs { false }; };
    std::map<std::uint32_t, Stream> streams;

    explicit Player(std::string what = "") {
        broken = std::move(what);
        hello(audio::kInterface, {std::string(audio::part::play)});
        there(1, Kind::AudioOutput, "0", broken == "name" ? "" : "nobody's");
        replies.push_back(audio::Endpoint{.device = 1, .is_default = true, .rate = 48000, .channels = 2});
    }
    void send(const audio::Message& m) {
        const auto read = audio::decode(audio::encode(m));
        expect(read.has_value()) << (read ? "" : read.error());
        if (read && !over) std::visit([&](const auto& x) { take(x); }, *read);
    }
    using Side::take;
    void take(const audio::Open& o) {
        const auto bad = !o.format.taken() || !audio::holds(o.frames) || o.direction == audio::Direction::input;
        if (bad && broken != "takes anything") return replies.push_back(audio::Closed{o.stream, broken == "silent" ? "" : "no such stream"});
        const auto m = memories.find(o.memory);
        if ((m == memories.end() || m->second->size() < audio::ring_bytes(o.format, o.frames)) && broken != "outside") return end("a ring outside of its memory");
        streams[o.stream] = {m->second, audio::Ring{*m->second, o.format, std::max(o.frames, 1u)}};
    }
    void take(const audio::Start& s) { streams[s.stream].runs = true; }
    void take(const audio::Close& s) { streams.erase(s.stream); }
    void take(const audio::Tell& t) {
        auto& s = streams[t.stream];
        std::vector<std::byte> heard(64 * 8);
        while (s.ring.there() != 0) s.ring.take(heard);
        if (broken != "counted") s.ring.lack(480);
        s.ring.stands(960, 12345);
        replies.push_back(audio::Reached{t.stream, broken == "position" ? t.position + 1 : t.position});
    }
};

// Disks as maps of the sectors that were written.
struct Disks {
    struct Kept {
        std::uint64_t                                         size { 0 };
        std::map<std::uint64_t, std::array<std::byte, 512>>   sectors;
        std::uint64_t                                         id { 0 }, beneath { 0 };
    };
    struct Disk {
        std::shared_ptr<Kept> kept;
        std::shared_ptr<Disk> beneath;
        bool                  writes { true };
        std::string           broken;

        std::uint64_t size() const { return kept->size; }
        disk::Traits traits() const { return {.read_only = !writes, .unit = broken == "unit" ? 700u : 512u}; }
        disk::Result<std::vector<disk::Extent>> extents() const {
            std::vector<disk::Extent> out;
            for (const auto& [at, bytes] : kept->sectors) {
                if (!out.empty() && out.back().offset + out.back().length == at) out.back().length += 512;
                else out.push_back({at, 512});
            }
            if (broken == "extents") out.clear();
            return out;
        }
        bool read(std::uint64_t at, std::span<std::byte> into) {
            if (at + into.size() > size() || at % 512 != 0) return false;
            for (std::size_t i = 0; i < into.size(); i += 512) {
                const auto one = into.subspan(i, 512);
                if (const auto s = kept->sectors.find(at + i); s != kept->sectors.end()) std::ranges::copy(s->second, one.begin());
                else if (beneath) beneath->read(at + i, one);
                else std::ranges::fill(one, std::byte{0});
            }
            return true;
        }
        bool write(std::uint64_t at, std::span<const std::byte> from) {
            if (!writes || at + from.size() > size()) return broken == "end";
            auto& into = broken == "beneath" && beneath ? beneath->kept->sectors : kept->sectors;
            for (std::size_t i = 0; i < from.size(); i += 512) std::ranges::copy(from.subspan(i, 512), into[at + i].begin());
            return true;
        }
        bool flush() { return true; }
        bool discard(std::uint64_t, std::uint64_t) { return true; }
    };
    struct Store {
        using File = std::shared_ptr<Kept>;
        using Disk = Disks::Disk;
        using Opened = disk::Result<std::shared_ptr<Disk>>;
        std::string broken;
        std::string_view name() const { return "map"; }
        Opened make(File f, std::uint64_t size) const { static std::uint64_t ids = 0; *f = {size, {}, ++ids, 0}; return std::make_shared<Disk>(f, nullptr, true, broken); }
        Opened open(File f, bool writes, std::shared_ptr<Disk> beneath) const {
            const auto given = beneath ? beneath->kept->id : 0;
            if (f->beneath != given && broken != "any beneath") return std::unexpected("it lies upon another disk");
            return std::make_shared<Disk>(f, beneath, writes, broken);
        }
        Opened derive(std::shared_ptr<Disk> beneath, File f) const {
            auto made = make(f, beneath->size());
            f->beneath = beneath->kept->id;
            (*made)->beneath = beneath;
            return made;
        }
        disk::Result<void> detach(Disk& d) const {
            std::array<std::byte, 512> s;
            for (std::uint64_t at = 0; at < d.size(); at += 512)
                if (!d.kept->sectors.contains(at) && d.read(at, s) && std::ranges::any_of(s, [](auto b) { return b != std::byte{0}; })) d.kept->sectors[at] = s;
            d.kept->beneath = 0;
            d.beneath = nullptr;
            return {};
        }
        disk::Result<void> compact(Disk& d, File f) const {
            auto other = make(f, d.size());
            std::array<std::byte, 512> s;
            for (std::uint64_t at = 0; at < d.size(); at += 512)
                if (d.read(at, s) && std::ranges::any_of(s, [](auto b) { return b != std::byte{0}; })) (*other)->write(at, s);
            return {};
        }
        disk::Result<std::vector<std::string>> check(File) const { return {}; }
    };
    Store all;
    const Store& store() const { return all; }
    std::shared_ptr<Kept> file() const { return std::make_shared<Kept>(); }
    bool derives() const { return true; }
};

std::string all(const conformance::Report& r) { return r.failed | std::views::join_with(std::string("; ")) | std::ranges::to<std::string>(); }

}  // namespace

int main() {
    using namespace std::string_literals;

    for (const bool hosted : {false, true}) {
        const auto which = hosted ? "one that is asked for: "s : "a display: "s;
        test(which + "it keeps the specification") = [=] {
            Pretended p{hosted};
            const auto r = conformance::check_display(p);
            expect(r.ok()) << all(r);
            expect(ge(r.held, hosted ? 23 : 16)) << r.held;
        };
        for (const auto* broken : {"unit", "interface", "there", "id", "modes", "shown", "when", "part", "outside", "reason", "device", "axis", "shut", "asked"}) {
            if (!hosted && (broken == "shut"s || broken == "asked"s)) continue;
            if (hosted && broken == "modes"s) continue;
            test(which + "it breaks it: " + broken) = [=] { Pretended p{hosted, broken}; expect(!conformance::check_display(p).ok()); };
        }
    }

    "a player keeps the specification"_test = [] {
        Player p;
        const auto r = conformance::check_audio(p);
        expect(r.ok()) << all(r);
        expect(ge(r.held, 18)) << r.held;
    };
    for (const auto* broken : {"name", "takes anything", "silent", "position", "counted"})
        test("a player breaks it: "s + broken) = [=] { Player p{broken}; expect(!conformance::check_audio(p).ok()); };

    "what every provider holds"_test = [] {
        Player p;
        const auto r = conformance::check_provider<audio::Message>(p, audio::kInterface);
        expect(r.ok()) << all(r);
        for (const auto* broken : {"unit", "interface", "reason", "forgets"}) {
            Player wrong{broken};
            expect(!conformance::check_provider<audio::Message>(wrong, audio::kInterface).ok()) << broken;
        }
    };

    "disks keep the specification"_test = [] {
        Disks d;
        const auto r = conformance::check_disk(d);
        expect(r.ok()) << all(r);
        expect(ge(r.held, 24)) << r.held;
    };
    for (const auto* broken : {"unit", "extents", "end", "beneath", "any beneath"})
        test("disks break it: "s + broken) = [=] { Disks d{{broken}}; expect(!conformance::check_disk(d).ok()); };
}
