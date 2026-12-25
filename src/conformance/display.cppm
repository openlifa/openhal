// openhal.conformance.display: what a provider of displays and input must hold (SPEC.md §6).
//
// The harness stands for the user, a person and their eyes: it makes the memory, carries the messages, and where it can it
// sees what a display shows, types and closes.
export module openhal.conformance.display;

import std;
import openhal.conformance;
import openhal.display;

export namespace openhal::conformance {

struct Sight {
    std::uint32_t              width { 0 }, height { 0 };
    std::vector<std::uint32_t> pixels;    // 0xOORRGGBB, row by row
    std::uint32_t at(std::uint32_t x, std::uint32_t y) const { return x < width && y < height ? pixels[y * width + x] & 0xffffff : 0xffffffff; }
};

template <class H>
concept DisplayHarness = requires(H& h, const display::Message& m, std::uint64_t bytes, std::uint32_t id, std::vector<display::Event> events) {
    // New shared memory of so many bytes, zero, which the next Memory carries; the harness keeps every one mapped.
    { h.memory(bytes) } -> std::same_as<std::span<std::byte>>;
    h.send(m);
    // The provider's next message; nothing when it is gone or has been silent for some seconds.
    { h.receive() } -> std::same_as<std::optional<display::Message>>;
    // What the display shows now, or nothing where the harness cannot see it.
    { h.sees(id) } -> std::same_as<std::optional<Sight>>;
    // A person: keys (§6.2) at a display, a position on it (0 to 32767), another size, closing it. False where the harness has none.
    { h.types(id, events) } -> std::same_as<bool>;
    { h.points(id, id, id) } -> std::same_as<bool>;
    { h.resizes(id, id, id) } -> std::same_as<bool>;
    { h.closes(id) } -> std::same_as<bool>;
};

template <DisplayHarness H>
Report check_display(H& h) {
    using namespace display;
    Report r;
    const auto hold = [&](bool b, std::string_view what) {
        if (b) ++r.held;
        else r.failed.emplace_back(what);
        return b;
    };
    const auto first = h.receive();
    const auto* hello = first ? std::get_if<Hello>(&*first) : nullptr;
    if (!hold(hello && hello->protocol == kProtocol && !hello->parts.empty(), "6.4 a provider says first what it does")) return r;
    const auto parts = hello->parts;
    const auto unit  = hello->memory_unit;
    const auto does  = [&](std::string_view p) { return std::ranges::contains(parts, p); };
    if (!hold(std::has_single_bit(unit) && unit >= 4096 && unit <= 1u << 20, "6.5 memory is given in units of a page or some")) return r;

    std::map<std::uint32_t, Display> displays;
    std::map<std::uint32_t, Device>  devices;
    std::map<std::uint32_t, State>   states;
    // Reads until one is of the kind asked and `is` it; what there is, is kept on the way.
    const auto until = [&]<class M>(std::type_identity<M>, auto is) -> std::optional<M> {
        for (int n = 0; n < 10000; ++n) {
            auto m = h.receive();
            if (!m) return std::nullopt;
            if (const auto* d = std::get_if<Display>(&*m)) displays[d->id] = *d;
            if (const auto* d = std::get_if<Device>(&*m)) devices[d->id] = *d;
            if (const auto* s = std::get_if<State>(&*m)) states[s->display] = *s;
            if (const auto* f = std::get_if<M>(&*m); f && is(*f)) return *f;
            if (std::holds_alternative<display::Ended>(*m)) return std::nullopt;
        }
        return std::nullopt;
    };
    const auto any = [](const auto&) { return true; };

    std::uint32_t id = 0;
    if (does(part::hosted)) {
        h.send(Open{.display = kAskedFor + 1, .title = "openhal", .width = 640, .height = 400});
        const auto d = until(std::type_identity<Display>{}, [](const Display& x) { return x.id == kAskedFor + 1; });
        if (!hold(d && d->kind == Kind::hosted, "6.9 a display that is asked for comes")) return r;
        id = d->id;
    } else {
        const auto d = until(std::type_identity<Display>{}, any);
        if (!hold(d && d->kind != Kind::hosted && !d->modes.empty() && std::ranges::contains(d->modes, d->mode), "6.4 a display says its modes, and which one it is in")) return r;
        id = d->id;
        h.send(Take{id, 0});
    }
    hold(displays[id].density >= 60 && displays[id].density <= 600 && displays[id].turned % 90 == 0 && !displays[id].name.empty(), "6.4 its density and its name are told");
    auto mode = Mode::of(displays[id].mode);
    if (!hold(mode.width >= 64 && mode.height >= 64, "6.4 its size is told")) return r;

    // Two memories, for a picture each.
    struct Canvas { std::span<std::byte> bytes; std::uint32_t id, stride, width, height; };
    const auto canvas = [&](std::uint32_t number, std::uint32_t width, std::uint32_t height) {
        const auto stride = width * 4;
        const auto bytes  = (std::uint64_t{stride} * height + unit - 1) / unit * unit;
        Canvas c{h.memory(bytes), number, stride, width, height};
        if (c.bytes.size() == bytes) h.send(Memory{number, bytes});
        return c;
    };
    const auto fill = [](Canvas& c, Rect a, std::uint32_t colour) {
        for (auto y = a.y; y < a.y + a.height; ++y)
            for (auto x = a.x; x < a.x + a.width; ++x) std::memcpy(c.bytes.data() + static_cast<std::size_t>(y) * c.stride + static_cast<std::size_t>(x) * 4, &colour, 4);
    };
    const auto frame = [&](const Canvas& c, std::uint64_t number, std::vector<Rect> changed = {}) {
        h.send(Frame{id, number, c.id, 0, c.stride, c.width, c.height, packed(changed)});
        return until(std::type_identity<Shown>{}, [&](const Shown& s) { return s.display == id && s.number == number; });
    };
    auto one = canvas(1, mode.width, mode.height), two = canvas(2, mode.width, mode.height);
    if (!hold(!one.bytes.empty() && !two.bytes.empty(), "the harness makes the memory")) return r;
    const auto w = static_cast<std::int32_t>(mode.width), t = static_cast<std::int32_t>(mode.height);
    constexpr std::uint32_t kRed = 0xffff0000, kGreen = 0xff00ff00, kBlue = 0xff0000ff;
    fill(one, {0, 0, w, t}, kRed);
    fill(one, {0, 0, 32, 32}, kGreen);
    const auto shown = frame(one, 1);
    if (!hold(shown && shown->when != 0, "6.5 a frame is shown, and when is told")) return r;
    const auto sees = [&](std::initializer_list<std::tuple<std::int32_t, std::int32_t, std::uint32_t>> what) {
        const auto s = h.sees(id);
        return !s || std::ranges::all_of(what, [&](const auto& p) {
            const auto [x, y, colour] = p;
            return s->at(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y)) == (colour & 0xffffff);
        });
    };
    hold(sees({{5, 5, kGreen}, {w - 5, 5, kRed}, {5, t - 5, kRed}, {w - 5, t - 5, kRed}}), "6.5 a person sees what was drawn, where it was drawn");
    std::ranges::copy(one.bytes, two.bytes.begin());
    fill(two, {40, 40, 20, 20}, kBlue);
    hold(frame(two, 2, {{40, 40, 20, 20}}) && sees({{50, 50, kBlue}, {5, 5, kGreen}, {w - 5, t - 5, kRed}}), "6.5 where a part has changed the rest stays");
    bool goes_on = true;
    for (std::uint64_t n = 3; n < 23 && goes_on; ++n) goes_on = frame(n % 2 ? one : two, n).has_value();
    hold(goes_on, "6.5 frames follow one another from two memories");

    // The pointer, in the ways there are.
    auto arrow = canvas(3, 24, 24);
    if (!arrow.bytes.empty()) fill(arrow, {0, 0, 24, 24}, 0xffffffff);
    h.send(Pointer{.display = id, .memory = 3, .width = 24, .height = 24, .hot_x = 1, .hot_y = 1});
    h.send(Point{id, 10, 10});
    h.send(Pointer{.display = id});
    if (does(part::pointers)) h.send(Pointer{.display = id, .name = "text"});
    hold(frame(one, 30).has_value(), "6.6 a pointer is given, and needs no frame");

    if (does(part::input)) {
        const std::vector<Event> down{{ev::key, 30, 1}}, up{{ev::key, 30, 0}};
        const auto key = [&](std::int32_t value) {
            return until(std::type_identity<display::Report>{}, [&](const display::Report& p) {
                return std::ranges::contains(p.events, Event{ev::key, 30, value}.packed());
            });
        };
        if (h.types(id, down)) {
            const auto pressed = key(1);
            hold(pressed && pressed->when != 0 && devices.contains(pressed->device) && devices[pressed->device].kinds & kind::keyboard, "6.7 a key is reported by a keyboard, by its place, and when");
            h.types(id, up);
            hold(key(0).has_value(), "6.7 and that it is let go");
        }
        if (h.points(id, 16384, 8192)) {
            std::int32_t x = -1, y = -1;
            std::uint32_t by = 0;
            until(std::type_identity<display::Report>{}, [&](const display::Report& p) {
                for (const auto e : p.events | std::views::transform(Event::of)) {
                    if (e.type == ev::abs && e.code == ev::abs_x) x = e.value, by = p.device;
                    if (e.type == ev::abs && e.code == ev::abs_y) y = e.value, by = p.device;
                }
                return std::abs(x - 16384) < 200 && std::abs(y - 8192) < 200;
            });
            const auto& axes = devices[by].axes;
            hold(std::abs(x - 16384) < 200 && std::abs(y - 8192) < 200 && axes.size() % 3 == 0 && axes.size() >= 6, "6.7 a position is told across the display, by a device that has the axes");
        }
    }

    if (does(part::hosted)) {
        if (h.resizes(id, 800, 500)) {
            const auto now = until(std::type_identity<Display>{}, [&](const Display& d) { return d.id == id && Mode::of(d.mode).width != mode.width; });
            hold(now && Mode::of(now->mode).width == 800 && Mode::of(now->mode).height == 500, "6.9 a display a person makes larger says its size");
            hold(frame(two, 31) && sees({{5, 5, kGreen}, {750, 450, 0}}), "6.5 a frame of another size lies at the top left, and beside it it is black");
            auto large = canvas(4, 800, 500);
            if (!large.bytes.empty()) fill(large, {0, 0, 800, 500}, kBlue);
            hold(frame(large, 32) && sees({{750, 450, kBlue}}), "6.5 and one of its size fills it");
        }
        h.send(Set{.display = id, .title = "another title", .least_width = 200, .least_height = 100});
        // A menu beside it, over its edge.
        h.send(Open{.display = kAskedFor + 2, .title = {}, .width = 120, .height = 160, .framed = false, .beside = id, .x = 20, .y = 30});
        const auto menu = until(std::type_identity<Display>{}, [](const Display& d) { return d.id == kAskedFor + 2; });
        hold(menu.has_value(), "6.9 a display beside another comes");
        h.send(Shut{kAskedFor + 2});
        hold(until(std::type_identity<Gone>{}, [](const Gone& g) { return g.id == kAskedFor + 2; }).has_value(), "6.9 one that is shut is gone");
        if (h.closes(id)) {
            hold(until(std::type_identity<Asked>{}, [&](const Asked& a) { return a.display == id; }).has_value(), "6.9 a person who closes it asks");
            hold(frame(one, 33).has_value(), "6.9 and it is there until its user shuts it");
        }
    }
    h.send(Forget{3});
    hold(frame(one, 40).has_value(), "6.5 memory is forgotten, and the rest goes on");
    // Beyond the memory that was given.
    h.send(Frame{id, 41, 1, one.bytes.size() - 16, one.stride, one.width, one.height, {}});
    bool ended = false;
    while (auto m = h.receive())
        if (const auto* e = std::get_if<display::Ended>(&*m)) { ended = !e->reason.empty(); break; }
    hold(ended && !h.receive(), "6.11 what reaches outside of the memory ends the conversation, with its reason");
    return r;
}

}  // namespace openhal::conformance
