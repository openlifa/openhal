// openhal.conformance.codec: what a provider of video must hold (SPEC.md §13).
//
// The harness stands for the program: it makes the memory and carries the messages. Of a form nothing is known here but that what an encoder
// of the provider makes of it a decoder of the same provider reads, where it has both.
export module openhal.conformance.codec;

import std;
import openhal.conformance;
export import openhal.conformance.provider;
import openhal.codec;

export namespace openhal::conformance {

template <class H>
concept CodecHarness = ProviderHarness<H, codec::Message>;

// The pictures of the checks: hills of colour that wander, or what no codec makes short.
void codec_picture(std::span<std::uint32_t> into, std::uint32_t width, std::uint32_t height, std::uint32_t number, bool noise = false);
// How far two lie apart, from 0 to 255, of a colour of a pixel in the middle of all; none where one is not opaque.
std::optional<double> codec_apart(std::span<const std::uint32_t> drawn, std::span<const std::uint32_t> made);

template <CodecHarness H>
Report check_codec(H& h) {
    using codec::Message, codec::Way;
    Report r;
    const auto hold  = [&](bool b, std::string_view what) { return r.hold(b, what); };
    const auto hello = meets<Message>(h, r, codec::kInterface);
    if (!hello) return r;
    const auto does = [&](std::string_view part) { return std::ranges::contains(hello->parts, part); };
    if (!hold(does(codec::part::encode) || does(codec::part::decode), "13.1 it states encoding, decoding, or both")) return r;

    Told told;
    std::vector<codec::Can> can;
    bool all = false, good = true;
    while (!all) {
        const auto m = h.receive();
        if (!m) break;
        told.hear(*m);
        const auto* c = std::get_if<codec::Can>(&*m);
        if (!c) { good &= std::holds_alternative<provider::There>(*m); continue; }
        if (c->form.empty()) { all = true; break; }
        const auto of = told.devices.find(c->device);
        good &= of != told.devices.end() && of->second.kind == Kind::Codec && does(c->way == Way::encodes ? codec::part::encode : codec::part::decode)
             && c->kinds != 0 && c->kinds < 16 && c->width >= 16 && c->height >= 16;
        can.push_back(*c);
    }
    if (!hold(all, "13.2 it says when all of what it does was told") || !hold(good && told.whole() && !can.empty(), "13.2 each is of a codec that was told of, one way, of some kind and size")) return r;

    // The next message but for one of a device, which may come at any time, and for what a picture that is not answered yet was read.
    std::map<std::uint32_t, std::uint64_t> last_answered, last_read;
    bool read_well = true;
    const auto next = [&]() -> std::optional<Message> {
        while (auto m = h.receive())
            if (const auto* of = std::get_if<codec::Read>(&*m)) {
                read_well &= of->number > last_answered[of->coder] && of->number > last_read[of->coder];
                last_read[of->coder] = of->number;
            } else if (const auto* a = std::get_if<codec::Coded>(&*m)) return last_answered[a->coder] = a->number, m;
            else if (!std::holds_alternative<provider::There>(*m) && !std::holds_alternative<provider::Gone>(*m) && !std::holds_alternative<codec::Can>(*m)) return m;
        return std::nullopt;
    };
    const auto closed = [&](std::uint32_t coder) {
        const auto  m = next();
        const auto* c = m ? std::get_if<codec::Closed>(&*m) : nullptr;
        return c && c->coder == coder && !c->reason.empty();
    };
    const auto answered = [&](std::uint32_t coder, std::uint64_t number) -> std::optional<codec::Coded> {
        const auto  m = next();
        const auto* c = m ? std::get_if<codec::Coded>(&*m) : nullptr;
        return c && c->coder == coder && c->number == number ? std::optional(*c) : std::nullopt;
    };
    const auto halved = std::ranges::find_if(can, [](const codec::Can& c) { return (c.kinds & codec::kind::halved) != 0; });
    if (!hold(halved != can.end(), "13.2 one takes pictures of eight bits whose colours are halved")) return r;

    // What cannot be a coder is none, and nothing else ends for it.
    constexpr std::uint32_t kWidth = 320, kHeight = 192;
    const codec::Open some{.coder = 90, .way = halved->way, .form = halved->form, .width = kWidth, .height = kHeight};
    for (auto [what, change] : {std::pair<std::string_view, void (*)(codec::Open&)>{"13.3 a form nobody knows is closed, with its reason", [](codec::Open& o) { o.form = "no form"; }},
                                {"13.3 so are two kinds at once", [](codec::Open& o) { o.kind = codec::kind::halved | codec::kind::full; }},
                                {"13.3 and a width whose colours cannot be halved", [](codec::Open& o) { o.width = kWidth + 1; }},
                                {"13.3 and a picture without a size", [](codec::Open& o) { o.height = 0; }},
                                {"13.7 and a pace nobody can keep", [](codec::Open& o) { o.pace.quality = 0; }}}) {
        auto open = some;
        change(open);
        h.send(open);
        if (!hold(closed(90), what)) return r;
    }

    // Places for pictures and for their bytes, in one memory.
    constexpr std::uint32_t kStride = kWidth * 4, kRoom = kWidth * kHeight * 4, kPlaces = 24;
    constexpr std::uint64_t kPlace = std::uint64_t{kStride} * kHeight + kRoom;
    const auto unit   = hello->memory_unit;
    const auto memory = h.memory((kPlace * kPlaces + unit - 1) / unit * unit);
    if (!hold(memory.size() >= kPlace * kPlaces, "the harness makes the memory")) return r;
    h.send(provider::Memory{1, memory.size()});
    const auto pixels = [&](std::uint32_t place) { return std::span{reinterpret_cast<std::uint32_t*>(memory.data() + place * kPlace), std::size_t{kWidth} * kHeight}; };
    const auto bytes  = [&](std::uint32_t place) { return memory.subspan(place * kPlace + std::uint64_t{kStride} * kHeight, kRoom); };
    const auto code   = [&](std::uint32_t coder, std::uint64_t number, std::uint32_t place, std::uint32_t count, bool whole = false) {
        h.send(codec::Code{coder, number, whole, {1, place * kPlace}, kStride, {1, place * kPlace + std::uint64_t{kStride} * kHeight}, count});
    };
    std::uint32_t coders = 0;
    std::set<std::string> seen;
    for (const auto& one : can) {
        if (one.way != Way::encodes || (one.kinds & codec::kind::halved) == 0 || one.width < kWidth || one.height < kHeight || !seen.insert(one.form).second) continue;
        const auto encoder = ++coders;
        h.send(codec::Open{.coder = encoder, .device = one.device, .way = Way::encodes, .form = one.form, .width = kWidth, .height = kHeight, .pace = {.quality = 90}});
        // Four before the first is answered: pictures 1 to 4, at places 0 to 3.
        for (std::uint32_t i = 0; i < 4; ++i) codec_picture(pixels(i), kWidth, kHeight, i + 1), code(encoder, i + 1, i, kRoom);
        std::map<std::uint64_t, codec::Coded> made;
        const auto makes = [&](std::uint64_t number) {
            const auto a = answered(encoder, number);
            if (!a) return false;
            made[number] = *a;
            return a->reason.empty() && a->bytes != 0 && a->bytes <= kRoom / 8;
        };
        if (!hold(makes(1) && makes(2) && makes(3) && makes(4), "13.6 four are taken before the first is answered, and answered in their order, each much shorter")) return r;
        hold(made[1].whole, "13.3 the first of a sequence refers to none");
        // Alone: nothing comes after it, and it is answered.
        codec_picture(pixels(4), kWidth, kHeight, 5), code(encoder, 5, 4, kRoom);
        if (!hold(makes(5), "13.6 a picture does not wait for the next")) return r;
        codec_picture(pixels(5), kWidth, kHeight, 6), code(encoder, 6, 5, kRoom, true);
        if (!hold(makes(6) && made[6].whole, "13.5 one that is to be whole is")) return r;
        // One that has no room is not encoded, and the sequence goes on without it.
        codec_picture(pixels(6), kWidth, kHeight, 7), code(encoder, 7, 6, 8);
        const auto none = answered(encoder, 7);
        if (!hold(none && !none->reason.empty(), "13.5 a picture whose bytes have no room is answered with its reason")) return r;
        codec_picture(pixels(7), kWidth, kHeight, 8), code(encoder, 8, 7, kRoom);
        if (!hold(makes(8), "13.5 and the sequence goes on without it")) return r;
        // Number 9 is lost on its way: 10 refers to 8, or to none.
        codec_picture(pixels(8), kWidth, kHeight, 9), code(encoder, 9, 8, kRoom);
        if (!hold(makes(9), "13.6 a picture does not wait for the next")) return r;
        h.send(codec::Lost{encoder, 8});
        codec_picture(pixels(9), kWidth, kHeight, 10), code(encoder, 10, 9, kRoom);
        if (!hold(makes(10), "13.8 after one was lost the sequence goes on")) return r;
        h.send(codec::Lost{encoder, 0});
        codec_picture(pixels(10), kWidth, kHeight, 11), code(encoder, 11, 10, kRoom);
        if (!hold(makes(11) && made[11].whole, "13.8 to who has none the next is whole")) return r;

        // What it made, read again.
        const auto reads = std::ranges::find_if(can, [&](const codec::Can& c) { return c.way == Way::decodes && c.form == one.form && (c.kinds & codec::kind::halved) != 0 && c.width >= kWidth && c.height >= kHeight; });
        if (reads != can.end()) {
            const auto decoder = ++coders;
            h.send(codec::Open{.coder = decoder, .device = reads->device, .way = Way::decodes, .form = one.form, .width = kWidth, .height = kHeight});
            std::vector<std::uint32_t> drawn(std::size_t{kWidth} * kHeight);
            std::uint64_t number = 0;
            std::uint32_t place  = 12;
            // Where picture `of` comes to lie, and whether it is the one that was drawn.
            const auto gives = [&](std::uint64_t of) {
                place = place == kPlaces - 1 ? 12 : place + 1;
                const auto from = bytes(static_cast<std::uint32_t>(of - 1)).first(made[of].bytes);
                std::ranges::copy(from, bytes(place).begin());
                std::ranges::fill(pixels(place), 0);
                code(decoder, ++number, place, made[of].bytes);
            };
            const auto is = [&](std::uint64_t of) {
                codec_picture(drawn, kWidth, kHeight, static_cast<std::uint32_t>(of));
                const auto apart = codec_apart(drawn, pixels(place));
                return apart && *apart < 6;
            };
            bool same = true;
            for (const std::uint64_t of : {1, 2, 3, 4, 5, 6}) {
                gives(of);
                const auto a = answered(decoder, number);
                same &= a && a->reason.empty() && is(of);
            }
            if (!hold(same, "13.5 what was encoded is decoded as it was drawn, and opaque")) return r;
            gives(8);
            auto a = answered(decoder, number);
            hold(a && a->reason.empty() && is(8), "13.5 none refers to one that was not encoded");
            gives(10);
            a = answered(decoder, number);
            hold(a && a->reason.empty() && is(10), "13.8 after one was lost the next refers to none that is not there");
            // No sequence, and then one that refers to what came before.
            place = place == kPlaces - 1 ? 12 : place + 1;
            std::ranges::fill(bytes(place).first(4096), std::byte{0xa5});
            code(decoder, ++number, place, 4096);
            a = answered(decoder, number);
            if (!hold(a && !a->reason.empty(), "13.9 what is no sequence makes the picture fail, with its reason")) return r;
            if (const auto upon = std::ranges::find_if(made | std::views::reverse, [](const auto& m) { return !m.second.whole; }); upon != made.rend()) {
                gives(upon->first);
                a = answered(decoder, number);
                hold(a && !a->reason.empty(), "13.5 and nothing after it is decoded");
            }
            gives(11);
            a = answered(decoder, number);
            hold(a && a->reason.empty() && is(11), "13.5 until one that is whole");
            h.send(codec::Close{decoder});
        }

        // A share for each, kept also of what is not made short by itself.
        constexpr std::uint32_t kRate = 60, kBits = 2'000'000;
        h.send(codec::Repace{encoder, {.rate = kRate * 1000, .bits = kBits, .quality = 90}});
        std::uint64_t sum = 0;
        bool each = true;
        std::string why;
        for (std::uint32_t n = 12; n < 42 && each; ++n) {
            codec_picture(pixels(0), kWidth, kHeight, n, true), code(encoder, n, 0, kRoom);
            const auto a = answered(encoder, n);
            each = a && a->reason.empty(), why = a ? a->reason : "no answer";
            if (each && n >= 22) sum += a->bytes;
        }
        hold(each && sum / 20 <= 2 * kBits / 8 / kRate, std::format("13.7 no picture takes much more than its share of the bits ({}: {} bytes where it has {}{}{})", one.form, sum / 20, kBits / 8 / kRate, why.empty() ? "" : "; ", why));
        h.send(codec::Close{encoder});
        codec_picture(pixels(0), kWidth, kHeight, 1), code(encoder, 42, 0, kRoom);    // on its way while it was closed: no fault
    }
    hold(read_well, "13.5 a picture is said to be read once, in its order, and before its answer");
    h.send(some);
    h.send(codec::Open{.coder = 91, .way = halved->way, .form = "no form", .width = kWidth, .height = kHeight});
    hold(closed(91), "13.5 what was said of a coder that is closed is no fault");
    h.send(codec::Code{90, 1, true, {1, memory.size() - 64}, kStride, {1, 0}, 64});
    ends<Message>(h, r, "3.12 a picture that reaches outside of its memory ends the conversation, with its reason");
    return r;
}

}  // namespace openhal::conformance

module :private;

namespace openhal::conformance {

void codec_picture(std::span<std::uint32_t> into, std::uint32_t width, std::uint32_t height, std::uint32_t number, bool noise) {
    std::minstd_rand random{number};
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            auto& pixel = into[std::size_t{y} * width + x];
            if (noise) { pixel = static_cast<std::uint32_t>(random()) | 0xff000000u; continue; }
            const auto hill = [&](double wide, double high, double by) {
                return static_cast<std::uint32_t>(128 + 80 * std::sin((x + by * number) * 2 * std::numbers::pi / (width * wide)) * std::cos((y + by * number) * 2 * std::numbers::pi / (height * high)));
            };
            pixel = 0xff000000u | hill(1, 2, 3) << 16 | hill(2, 1, 2) << 8 | hill(1.5, 1.5, 4);
        }
}

std::optional<double> codec_apart(std::span<const std::uint32_t> drawn, std::span<const std::uint32_t> made) {
    std::uint64_t sum = 0;
    for (const auto& [a, b] : std::views::zip(drawn, made)) {
        if (b >> 24 != 255) return std::nullopt;
        for (const int shift : {0, 8, 16}) sum += static_cast<std::uint64_t>(std::abs(static_cast<int>(a >> shift & 255) - static_cast<int>(b >> shift & 255)));
    }
    return static_cast<double>(sum) / static_cast<double>(std::max<std::size_t>(drawn.size(), 1)) / 3;
}

}  // namespace openhal::conformance
