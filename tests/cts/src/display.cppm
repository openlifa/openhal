// openhal.conformance.display: what a provider of displays and input must hold (SPEC.md §6).
//
// The harness stands for the user, a person and their eyes: it makes the memory, carries the messages, and where it can it
// sees what a display shows, types and closes.
export module openhal.conformance.display;

import std;
import openhal.conformance;
export import openhal.conformance.provider;
import openhal.display;

export namespace openhal::conformance {

struct Sight {
    std::uint32_t              width { 0 }, height { 0 };
    std::vector<std::uint32_t> pixels;    // 0xOORRGGBB, row by row
    std::uint32_t at(std::uint32_t x, std::uint32_t y) const { return x < width && y < height ? pixels[y * width + x] & 0xffffff : 0xffffffff; }
};

template <class H>
concept DisplayHarness = ProviderHarness<H, display::Message> && requires(H& h, std::uint32_t id, std::vector<input::Event> events) {
    // What the display shows now, or nothing where the harness cannot see it.
    { h.sees(id) } -> std::same_as<std::optional<Sight>>;
    // A person: keys (§6.2) at a display, a position on it (0 to 32767), another size, closing it. False where the harness has none.
    { h.types(id, events) } -> std::same_as<bool>;
    { h.points(id, id, id) } -> std::same_as<bool>;
    { h.resizes(id, id, id) } -> std::same_as<bool>;
    { h.closes(id) } -> std::same_as<bool>;
};

// A person who has the system read the screen to them. A harness that has nobody of this kind leaves it out.
template <class H>
concept Read = requires(H& h, bool on) {
    { h.protocol() } -> std::same_as<std::string>;    // one that the provider knows
    { h.reads(on) } -> std::same_as<bool>;            // they begin to, or end it: false where that cannot be had
    { h.reading() } -> std::same_as<bool>;            // whether the connection that came last is there still
};

// Who asks the system whose a window is (§6.23). A harness that cannot leaves it out.
template <class H>
concept Lists = requires(H& h, std::uint32_t id) {
    { h.belongs_to(id) } -> std::same_as<std::string>;    // the program's name, as the system has it
};

template <DisplayHarness H>
Report check_display(H& h) {
    using namespace display;
    using namespace provider;
    using input::Event;
    namespace ev = input::ev;
    Report r;
    const auto hold  = [&](bool b, std::string_view what) { return r.hold(b, what); };
    const auto hello = meets<Message>(h, r, kInterface);
    if (!hello) return r;
    const auto unit = hello->memory_unit;
    const auto does = [&](std::string_view p) { return std::ranges::contains(hello->parts, p); };
    hold(!does(input::part::input) || std::ranges::contains(hello->interfaces, input::kInterface), "3.6 a connection that carries input as well names it");

    Told                                       told;
    std::map<std::uint32_t, Display>             displays;
    std::map<std::uint32_t, input::Capabilities> devices;
    bool                                         told_first = true;
    // Reads until one is of the kind asked and `is` it; what there is, is kept on the way.
    const auto until = [&]<class M>(std::type_identity<M>, auto is) -> std::optional<M> {
        for (int n = 0; n < 10000; ++n) {
            auto m = h.receive();
            if (!m) return std::nullopt;
            told.hear(*m);
            if (const auto* d = std::get_if<Display>(&*m)) {
                displays[d->display] = *d;
                told_first &= told.devices.contains(d->display) && told.devices[d->display].kind == openhal::Kind::Display;
            }
            if (const auto* d = std::get_if<input::Capabilities>(&*m)) {
                devices[d->device] = *d;
                told_first &= told.devices.contains(d->device) && told.devices[d->device].kind == openhal::Kind::Input;
            }
            if (const auto* f = std::get_if<M>(&*m); f && is(*f)) return *f;
            if (std::holds_alternative<Ended>(*m)) return std::nullopt;
        }
        return std::nullopt;
    };
    const auto any = [](const auto&) { return true; };

    std::uint32_t id = 0;
    if (does(part::hosted)) {
        h.send(Open{.display = kAskedFor + 1, .title = "openhal", .width = 640, .height = 400});
        const auto d = until(std::type_identity<Display>{}, [](const Display& x) { return x.display == kAskedFor + 1; });
        if (!hold(d && d->origin == Origin::hosted, "6.7 a display that is asked for comes")) return r;
        id = d->display;
    } else {
        const auto d = until(std::type_identity<Display>{}, any);
        if (!hold(d && d->origin != Origin::hosted && !d->modes.empty() && std::ranges::contains(d->modes, d->mode), "6.4 a display says its modes, and which one it is in")) return r;
        id = d->display;
        h.send(Take{id, 0});
    }
    hold(displays[id].density >= 60 && displays[id].density <= 600 && displays[id].turned % 90 == 0, "6.4 its density is told");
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
    // What a card or a guest draws says nothing of opacity, or whatever was there.
    fill(two, {0, 0, 32, 32}, kBlue & 0xffffff);
    hold(frame(two, 24) && sees({{5, 5, kBlue}, {w - 5, t - 5, kRed}}), "6.5 a picture within the system's frame, or upon a whole display, is opaque");
    if (does(part::ahead)) {
        // `one` differs from what is shown in two places, and the frame ahead from `one` in a third, which is all it names.
        auto three = canvas(5, mode.width, mode.height);
        std::ranges::copy(one.bytes, three.bytes.begin());
        fill(three, {10, 40, 20, 20}, kBlue);
        h.send(Frame{id, 25, one.id, 0, one.stride, one.width, one.height, packed(std::vector<Rect>{{0, 0, 32, 32}, {40, 40, 20, 20}})});
        hold(frame(three, 26, {{10, 40, 20, 20}}) && sees({{5, 5, kGreen}, {50, 50, kRed}, {20, 50, kBlue}, {w - 5, t - 5, kRed}}),
             "6.26 a frame ahead takes the place of the one before it, with all that has changed since a person saw one");
        hold(frame(one, 27).has_value() && frame(three, 28).has_value(), "6.26 and after it they follow one another as before");
        h.send(Forget{5});
    }
    if (does(part::returns)) {
        const bool answered = frame(one, 29).has_value();
        fill(one, {0, 0, w, t}, kBlue);
        hold(answered && sees({{5, 5, kGreen}, {50, 50, kRed}, {w - 5, t - 5, kRed}}), "6.27 what is drawn in a memory after its `shown` is not seen before it is a frame");
        fill(one, {0, 0, w, t}, kRed);
        fill(one, {0, 0, 32, 32}, kGreen);
    }
    fill(two, {0, 0, 32, 32}, kGreen);

    // The pointer, in the ways there are.
    auto arrow = canvas(3, 24, 24);
    if (!arrow.bytes.empty()) fill(arrow, {0, 0, 24, 24}, 0xffffffff);
    h.send(Pointer{.display = id, .memory = 3, .width = 24, .height = 24, .hot_x = 1, .hot_y = 1});
    h.send(Point{id, 10, 10});
    h.send(Pointer{.display = id});
    if (does(part::pointers)) h.send(Pointer{.display = id, .name = "text"});
    hold(frame(one, 30).has_value(), "6.6 a pointer is given, and needs no frame");

    if (does(input::part::input)) {
        const std::vector<Event> down{{ev::key, 30, 1}}, up{{ev::key, 30, 0}};
        const auto key = [&](std::int32_t value) {
            return until(std::type_identity<input::Report>{}, [&](const input::Report& p) {
                return std::ranges::contains(p.events, Event{ev::key, 30, value}.packed());
            });
        };
        if (h.types(id, down)) {
            const auto pressed = key(1);
            hold(pressed && pressed->when != 0 && devices.contains(pressed->device) && devices[pressed->device].kinds & input::kind::keyboard, "6.10 a key is reported by a keyboard, by its place, and when");
            h.types(id, up);
            hold(key(0).has_value(), "6.10 and that it is let go");
        }
        if (h.points(id, 16384, 8192)) {
            std::int32_t x = -1, y = -1;
            std::uint32_t by = 0;
            until(std::type_identity<input::Report>{}, [&](const input::Report& p) {
                for (const auto e : p.events | std::views::transform(Event::of)) {
                    if (e.type == ev::abs && e.code == ev::abs_x) x = e.value, by = p.device;
                    if (e.type == ev::abs && e.code == ev::abs_y) y = e.value, by = p.device;
                }
                return std::abs(x - 16384) < 200 && std::abs(y - 8192) < 200;
            });
            const auto& axes = devices[by].axes;
            hold(std::abs(x - 16384) < 200 && std::abs(y - 8192) < 200 && axes.size() % 3 == 0 && axes.size() >= 6, "6.10 a position is told across the display, by a device that has the axes");
            // Of a kind nobody hears nothing is reported. What was said before a frame is done once that is shown.
            if (does(input::part::listens)) h.send(input::Listens{input::kind::heard & ~input::kind::keyboard});
            if (does(input::part::listens) && frame(two, 31) && h.types(id, down) && h.types(id, up) && h.points(id, 8192, 24576)) {
                bool quiet = true;
                const auto moved = until(std::type_identity<input::Report>{}, [&](const input::Report& p) {
                    const auto of = p.events | std::views::transform(Event::of);
                    quiet &= std::ranges::none_of(of, [](const Event& e) { return e.type == ev::key && e.code == 30; });
                    return std::ranges::any_of(of, [](const Event& e) { return e.type == ev::abs && e.code == ev::abs_y && std::abs(e.value - 24576) < 200; });
                });
                hold(moved && quiet, "6.24 [INPUT-LISTENS] a kind nobody hears is not reported, and the others are");
                h.send(input::Listens{});
                // Where the device is another computer's, that one hears of it a little later: somebody goes on typing.
                bool types = true;
                for (int i = 0; i < 20 && types; ++i) types = h.types(id, down) && h.types(id, up), std::this_thread::sleep_for(std::chrono::milliseconds{10});
                hold(types && key(1) && key(0), "6.24 [INPUT-LISTENS] and is again once it is heard");
            }
        }
    }

    if (does(part::hosted)) {
        if (h.resizes(id, 800, 500)) {
            const auto now = until(std::type_identity<Display>{}, [&](const Display& d) { return d.display == id && Mode::of(d.mode).width != mode.width; });
            hold(now && Mode::of(now->mode).width == 800 && Mode::of(now->mode).height == 500, "6.7 a display a person makes larger says its size");
            hold(frame(two, 34) && sees({{5, 5, kGreen}, {750, 450, 0}}), "6.5 a frame of another size lies at the top left, and beside it it is black");
            auto large = canvas(4, 800, 500);
            if (!large.bytes.empty()) fill(large, {0, 0, 800, 500}, kBlue);
            hold(frame(large, 35) && sees({{750, 450, kBlue}}), "6.5 and one of its size fills it");
        }
        h.send(Set{.display = id, .title = "another title", .least_width = 200, .least_height = 100});
        // A menu beside it, over its edge.
        h.send(Open{.display = kAskedFor + 2, .title = {}, .width = 120, .height = 160, .framed = false, .as = As::menu, .of = id, .x = 20, .y = 30});
        const auto menu = until(std::type_identity<Display>{}, [](const Display& d) { return d.display == kAskedFor + 2; });
        hold(menu.has_value(), "6.7 a display beside another comes");
        h.send(Shut{kAskedFor + 2});
        hold(until(std::type_identity<Gone>{}, [](const Gone& g) { return g.number == kAskedFor + 2; }).has_value(), "6.7 one that is shut is gone");
        if (h.closes(id)) {
            hold(until(std::type_identity<Asked>{}, [&](const Asked& a) { return a.display == id; }).has_value(), "6.7 a person who closes it asks");
            hold(frame(one, 36).has_value(), "6.7 and it is there until its user shuts it");
        }
    }
    h.send(Forget{3});
    hold(frame(one, 40).has_value(), "6.5 memory is forgotten, and the rest goes on");
    // Beyond the memory that was given.
    h.send(Frame{id, 41, 1, one.bytes.size() - 16, one.stride, one.width, one.height, {}});
    ends<Message>(h, r, "3.12 what reaches outside of the memory ends the conversation, with its reason");
    hold(told.whole() && told_first, "3.7 a device is told of, with its id and its name, before what it does");
    return r;
}

// What a picture means (§6.19 to §6.22), in a conversation of its own. Whatever the system's reader then hears is for the
// provider's own tests: this knows neither the protocol nor the system's words.
template <DisplayHarness H>
Report check_subject(H& h) {
    using namespace display;
    Report r;
    const auto hello = meets<Message>(h, r, kInterface);
    if (!hello || !std::ranges::contains(hello->parts, part::subject)) return r;
    r.hold(!std::ranges::contains(hello->parts, provider::kFar), "6.22 [DISPLAY-SUBJECT] over a stream there is none");
    if (!r.hold(std::ranges::contains(hello->parts, part::hosted), "6.19 [DISPLAY-SUBJECT] the displays that have a meaning are those the system lends")) return r;
    if constexpr (Read<H>) {
        const auto next = [&]<class M>(std::type_identity<M>) -> std::optional<M> {
            for (auto m = h.receive(); m && !std::holds_alternative<provider::Ended>(*m); m = h.receive())
                if (const auto* f = std::get_if<M>(&*m)) return *f;
            return std::nullopt;
        };
        constexpr auto reader = std::type_identity<Reader>{};
        const auto id = kAskedFor + 1;
        h.send(Open{.display = id, .title = "openhal", .width = 320, .height = 200});
        if (!r.hold(next(std::type_identity<Display>{}).has_value(), "6.7 a display that is asked for comes")) return r;
        if (!h.reads(true)) {
            r.hold(true, "6.20 [DISPLAY-SUBJECT] not examined: nobody can be had to read");
            return r;
        }
        r.hold(!next(reader), "6.20 [DISPLAY-SUBJECT] nobody is brought to a user that said nothing");
        h.send(Speaks{id, "openhal.unheard-of@9.9", ""});
        r.hold(!next(reader), "6.20 [DISPLAY-SUBJECT] nor to one whose protocol the provider does not know");
        const auto protocol = h.protocol();
        h.send(Speaks{id, protocol, ""});
        const auto first = next(reader);
        if (!r.hold(first && first->protocol == protocol && h.reading(), "6.20 [DISPLAY-SUBJECT] who reads comes with a connection, and speaks what the user does")) return r;
        h.reads(false);
        r.hold(!next(reader) && !h.reading(), "6.20 [DISPLAY-SUBJECT] the connection ends when nobody reads any more");
        h.reads(true);
        r.hold(next(reader).has_value() && h.reading(), "6.20 [DISPLAY-SUBJECT] and who reads after that has another");
        h.send(Speaks{id, "", ""});
        r.hold(!next(reader) && !h.reading(), "6.20 [DISPLAY-SUBJECT] it ends with the subject too");
    } else r.hold(true, "6.20 [DISPLAY-SUBJECT] not examined: the harness has nobody who reads");
    return r;
}

// Whose a window is (§6.23), in a conversation of its own.
template <DisplayHarness H>
Report check_program(H& h) {
    using namespace display;
    Report r;
    const auto hello = meets<Message>(h, r, kInterface);
    if (!hello || !std::ranges::contains(hello->parts, part::program)) return r;
    if (!r.hold(std::ranges::contains(hello->parts, part::hosted), "6.23 [DISPLAY-PROGRAM] the displays that are a program's are those the system lends")) return r;
    if constexpr (Lists<H>) {
        const auto opened = [&](std::uint32_t id) {
            h.send(Open{.display = id, .title = "openhal", .width = 320, .height = 200});
            for (auto m = h.receive(); m && !std::holds_alternative<provider::Ended>(*m); m = h.receive())
                if (const auto* d = std::get_if<Display>(&*m); d && d->display == id) return true;
            return false;
        };
        const auto first = kAskedFor + 1, second = kAskedFor + 2, third = kAskedFor + 3;
        h.send(Program{"org.openhal.one"});
        r.hold(opened(first) && h.belongs_to(first) == "org.openhal.one", "6.23 [DISPLAY-PROGRAM] a window is the program's that was named before it");
        h.send(Program{"org.openhal.another"});
        r.hold(opened(second) && h.belongs_to(second) == "org.openhal.another" && h.belongs_to(first) == "org.openhal.one", "6.23 [DISPLAY-PROGRAM] another name is of the windows after it");
        h.send(Program{""});
        r.hold(opened(third) && h.belongs_to(third) != "org.openhal.another", "6.23 [DISPLAY-PROGRAM] and without one they are the provider's own");
    } else r.hold(true, "6.23 [DISPLAY-PROGRAM] not examined: the harness does not ask the system");
    return r;
}

}  // namespace openhal::conformance
