// The messages of every conversation: how they are written, that nothing else is read as one, and the memory they speak of.
import std;
import boost.ut;
import openhal.audio;
import openhal.codec;
import openhal.cpu;
import openhal.display;
import openhal.gpu;
import openhal.input;
import openhal.machine;
import openhal.power;
import openhal.provider;

using namespace boost::ut;
using namespace openhal;

namespace {

// Those a class adds to, and then its own.
template <class Message>
std::vector<Message> with_common(std::vector<Message> own) {
    using namespace provider;
    std::vector<Message> all{Hello{.interfaces = {"a", "b"}, .parts = {"display"}}, Refused{{"why"}}, Ended{"why"},
                             There{1, {.kind = Kind::Terminal, .id = "0", .name = "one", .traits = {{"api", ""}, {"default", "1"}}}}, Gone{1, "away"}, Memory{1, 4096}, Forget{1}};
    all.append_range(own);
    return all;
}

const auto kDisplay = [] {
    using namespace display;
    using namespace input;
    return with_common(std::vector<display::Message>{Display{.display = 1, .modes = {1, 2}}, Take{1, 2}, Leave{1}, Frame{1, 2, 3, 4, 5, 6, 7, {1, 2, 3, 4}}, Shown{1, 2, 3},
                                                     Pointer{.display = 1, .name = "text"}, Point{1, 2, 3}, Capabilities{1, 1, 0, {0, 0, 9}}, Report{1, 2, {3}}, Effect{1, 2, 3, 4, 5},
                                                     Layout{"us", true, {1}}, Listens{kind::heard | kind::gamepad}, Open{.title = "a"}, Shut{1}, Asked{1}, State{1, 3}, Set{1, "b"}, Areas{1, {0, 1, 2, 3, 4}}, Menu{1, 2, 3},
                                                     Hold{1, true, false}, Typing{.display = 1, .wanted = true, .purpose = Purpose::lines}, Text{1, false, "ni", 0, 2},
                                                     Offer{.number = 4, .types = {"text/plain"}}, Ask{4, "text/plain"}, Give{4, "text/plain", true, 9}, Files{4, {"a", "b"}, true},
                                                     Pick{.number = kPicked + 5, .what = What::save, .endings = {"txt"}}, Looks{Known::yes, Known::no}, Shifted{1, 2, 3, 4, 5, 6, 7}, File{4, "a", 9},
                                                     Coded{1, 2, "hevc", true, 3, 4, 5, 6, 7}, Decodes{1, {"hevc", "mrender@1"}}, Lacking{1, 2},
                                                     Speaks{1, "openmui.tree@0.1", "main"}, Reader{"openmui.tree@0.1", May::reversible}, Program{"org.example.notes"}});
}();
const auto kAudio = [] {
    using namespace audio;
    return with_common(std::vector<Message>{Endpoint{1, true, 48000, 2}, Open{.format = {.sample = Sample::float32}, .memory = 1}, Start{1}, Stop{1}, Volume{1, 65536, true}, Close{1},
                                            Tell{1, 2}, Reached{1, 2}, Closed{1, "why"}, Sound{1, 2, 3}, Heard{1, 2, 3, 4}});
}();
const auto kGpu = with_common(std::vector<gpu::Message>{gpu::Takes{.format = 1, .registry = 4, .extensions = {3, 70, 385}}, gpu::Commands{{std::byte{1}, std::byte{2}}}, gpu::Tell{1, 2}, gpu::Reached{1, 2},
                                                        gpu::Lend{77, 5}, gpu::Lent{5, 1u << 20}, gpu::Kept{5, "why"}, gpu::Fence{3, 7}, gpu::Signalled{3, 7}});
const auto kCodec = [] {
    using namespace codec;
    return with_common(std::vector<codec::Message>{Can{1, "hevc", Way::decodes, kind::halved | kind::deep, 8192, 8192, 120, true}, codec::Open{.way = Way::decodes, .form = "av1", .width = 16, .height = 16},
                                                   Code{1, 2, true, {3, 4}, 5, {6, 7}, 8}, codec::Coded{1, 2, true, 3, "why"}, Repace{1, {120'000, 50'000'000, 80}}, Lost{1, 7}, codec::Close{1}, codec::Closed{1, "why"}, codec::Read{1, 2}});
}();
const auto kPower = with_common(std::vector<power::Message>{power::Supply{Known::no, Known::yes}, power::Battery{1, true, power::Does::used, 80, 7200, power::Stands::enough}});
const std::vector<cpu::Message> kCpu{cpu::Hello{.backend = "kvm", .processors = 8, .memory_bytes = 1ull << 40,
                                                .modes = {cpu::Mode::x86_64_long, cpu::Mode::x86_32_protected}, .hardware = true, .counter_hz = 2'500'000'000},
                                     cpu::Create{.processors = 3, .memory_bytes = 1 << 20, .start = {.instruction = 7, .stack = 8, .argument1 = 9, .descriptor_limit = 31}},
                                     cpu::Created{}, cpu::Refused{{"one", "two"}}, cpu::Notify{0xd0000050, 4}, cpu::Interrupt{5},
                                     cpu::Register{0x60, cpu::RegisterKind::write_clears, 4}, cpu::Event{}, cpu::Done{}, cpu::Run{}, cpu::Pause{},
                                     cpu::Paused{}, cpu::Stop{}, cpu::Access{.processor = 1, .space = cpu::Space::port, .address = 0x3f8, .size = 1, .write = true, .value = 65},
                                     cpu::Answer{1, 42}, cpu::Ended{cpu::End::reboot, "why"}, cpu::Place{1ull << 40, 65536}, cpu::Withdraw{1ull << 40}};

// Every message through the wire and back, by its bytes; `numbers`: what the specification numbers them.
template <class Message, class Encode, class Decode>
void there_and_back(const std::vector<Message>& messages, Encode encode, Decode decode, std::vector<std::uint32_t> numbers) {
    std::set<std::uint32_t> seen;
    for (const auto& m : messages) {
        const auto number = wire::number_of(m);
        seen.insert(number);
        const auto bytes = encode(m);
        const auto read  = decode(bytes);
        expect(eq(std::to_integer<std::uint32_t>(bytes[0]), number));
        const bool same = read && read->index() == m.index() && encode(*read) == bytes;
        expect(same) << number;
        // Cut short, or with something after it, it is none.
        expect(!decode(std::span(bytes).first(bytes.size() - 1))) << number;
        auto longer = bytes;
        longer.push_back(std::byte{0});
        expect(!decode(longer)) << number;
    }
    expect(std::ranges::equal(seen, numbers)) << "every message is examined, and has its number";
    // Whatever the bytes are, there is an answer.
    std::mt19937_64 random{20261226};
    for (int round = 0; round < 30'000; ++round) {
        auto bytes = encode(messages[random() % messages.size()]);
        for (auto n = random() % 5; n > 0; --n) bytes[random() % bytes.size()] = static_cast<std::byte>(random());
        bytes.resize(random() % (bytes.size() + 1));
        const auto read = decode(bytes);
        expect(read.has_value() || !read.error().empty());
    }
}

std::vector<std::uint32_t> from(std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> ranges) {
    std::vector<std::uint32_t> all;
    for (const auto [first, last] : ranges)
        for (auto n = first; n <= last; ++n) all.push_back(n);
    return all;
}

}  // namespace

int main() {
    "the messages of each conversation are written and read"_test = [] {
        there_and_back(kDisplay, [](const auto& m) { return display::encode(m); }, [](std::span<const std::byte> b) { return display::decode(b); }, from({{1, 7}, {32, 62}, {64, 68}}));
        there_and_back(kAudio, [](const auto& m) { return audio::encode(m); }, [](std::span<const std::byte> b) { return audio::decode(b); }, from({{1, 7}, {96, 106}}));
        there_and_back(kGpu, [](const auto& m) { return gpu::encode(m); }, [](std::span<const std::byte> b) { return gpu::decode(b); }, from({{1, 7}, {128, 136}}));
        there_and_back(kCodec, [](const auto& m) { return codec::encode(m); }, [](std::span<const std::byte> b) { return codec::decode(b); }, from({{1, 7}, {192, 200}}));
        there_and_back(kPower, [](const auto& m) { return power::encode(m); }, [](std::span<const std::byte> b) { return power::decode(b); }, from({{1, 7}, {224, 225}}));
        there_and_back(kCpu, [](const auto& m) { return cpu::encode(m); }, [](std::span<const std::byte> b) { return cpu::decode(b); }, from({{1, 18}}));
    };

    "a message says how many handles travel beside it"_test = [] {
        const auto of = [](const display::Message& m) { return wire::handles_of(m); };
        expect(eq(of(provider::Memory{1, 1}), 1uz) && eq(of(display::Give{1, "t", false, 0}), 0uz) && eq(of(display::Give{1, "t", true, 0}), 1uz)
               && eq(of(display::Files{1, {"a", "b"}, false}), 2uz) && eq(of(display::Reader{}), 1uz) && eq(of(provider::Hello{}), 0uz));
    };

    "a coder is of pictures there can be"_test = [] {
        const codec::Open well{.form = "hevc", .width = 1920, .height = 1080};
        const auto but = [&](auto&& change) { auto o = well; change(o); return !codec::taken(o); };
        expect(codec::taken(well));
        expect(but([](auto& o) { o.width = 1921; }) && but([](auto& o) { o.height = 8; }) && but([](auto& o) { o.width = 1u << 20; }) && but([](auto& o) { o.kind = 3; }) && but([](auto& o) { o.kind = 16; })
               && but([](auto& o) { o.kind = 0; }) && but([](auto& o) { o.pace.rate = 0; }) && but([](auto& o) { o.pace.quality = 101; }));
        expect(!but([](auto& o) { o.width = 1921; o.kind = codec::kind::full; })) << "whose colours are whole";
    };

    "what a battery says is worth saying again where it is other"_test = [] {
        const power::Battery one{1, true, power::Does::used, 80, 7200, power::Stands::enough};
        const auto other = [&](auto&& change) { auto b = one; change(b); return b.other_than(one); };
        expect(!other([](auto& b) { b.left = 7140; })) << "the time left goes on by itself";
        expect(other([](auto& b) { b.charge = 79; }) && other([](auto& b) { b.does = power::Does::charged; }) && other([](auto& b) { b.stands = power::Stands::low; }));
        expect(one.taken() && power::Battery{}.taken() && !power::Battery{.charge = 101}.taken());
        expect(!power::is_short({}) && power::is_short({Known::no, Known::unknown}) && power::is_short({Known::yes, Known::yes}));
    };

    "what is said of input is the same on a connection of its own"_test = [] {
        const input::Report r{1, 2, {3}};
        const bool same = input::encode(r) == display::encode(r) && input::decode(input::encode(r)).has_value();
        expect(same);
        expect(!input::decode(display::encode(display::Shut{1}))) << "a class that is not carried";
    };

    "a mode that is not known is none to choose"_test = [] {
        const auto read = cpu::decode(cpu::encode(cpu::Hello{.modes = {static_cast<cpu::Mode>(99), cpu::Mode::arm64_el1}, .counter_hz = 7}));
        const auto* const hello = read ? std::get_if<cpu::Hello>(&*read) : nullptr;
        const bool same = hello && hello->modes == std::vector{cpu::Mode::arm64_el1} && hello->counter_hz == 7;
        expect(same);
        expect(!cpu::decode(cpu::encode(cpu::Create{.start = {.mode = static_cast<cpu::Mode>(99)}}))) << "what is asked for is known";
    };

    "reasons too many for a message are left out from the last"_test = [] {
        expect(cpu::encode(cpu::Refused{std::vector<std::string>(2000, "a reason")}).size() <= wire::kMaxMessage);
    };

    "an event, a mode and rectangles are packed"_test = [] {
        const input::Event e{input::ev::abs, input::ev::abs_tilt_x, -90};
        expect(input::Event::of(e.packed()) == e && display::Mode::of(display::Mode{3840, 2160, 59940}.packed()) == display::Mode{3840, 2160, 59940});
        const std::vector<display::Rect> rects{{1, 2, 3, 4}, {-5, 6, 7, 8}};
        expect(display::rects_of(display::packed(rects)) == rects);
    };

    "a picture is looked at only where it lies within its memory"_test = [] {
        using display::lies_within;
        expect(lies_within(4096, 0, 128, 32, 32) && lies_within(4096 + 64, 64, 128, 32, 32));
        expect(!lies_within(4095, 0, 128, 32, 32) && !lies_within(4096, 4, 128, 32, 32) && !lies_within(4096, 0, 124, 32, 32) && !lies_within(4096, 2, 128, 8, 8));
        expect(!lies_within(4096, ~0ull - 3, 128, 32, 32) && !lies_within(~0ull, 0, 0xffff'fffc, 0x3fff'ffff, 2) && !lies_within(4096, 0, 128, 0, 32));
    };

    "a program is named from the widest to the narrowest"_test = [] {
        using display::names_program;
        for (const auto name : {"org.example.notes", "notes", "org.example.Notes_2-b"}) expect(names_program(name)) << name;
        for (const auto name : {"", ".", "org..notes", ".org", "org.", "org/notes", "org notes", "org.\xc3\xa9"}) expect(!names_program(name)) << name;
        expect(names_program(std::string(128, 'a')) && !names_program(std::string(129, 'a')));
    };
    "a ring takes what it has room for, round its end, and never more than there is"_test = [] {
        for (std::uint32_t n = 1; n <= 8; ++n) {
            const auto at = audio::positions(n);
            expect(at.size() == n && std::set(at.begin(), at.end()).size() == n && (n == 1 || (at[0] == audio::Position::left && at[1] == audio::Position::right)));
        }
        const audio::Format f{.channels = 1};
        std::vector<std::byte> memory(audio::ring_bytes(f, 8));
        audio::Ring w{memory, f, 8}, r{memory, f, 8};
        std::vector<std::byte> in(20), out(20);
        for (int i = 0; i < 20; ++i) in[static_cast<std::size_t>(i)] = static_cast<std::byte>(i);
        expect(eq(w.put(in), 8u) && eq(w.put(in), 0u) && eq(r.take(std::span(out).first(6)), 3u) && out[4] == std::byte{4});
        expect(eq(w.put(std::span(in).last(6)), 3u) && eq(r.take(out), 8u) && out[0] == std::byte{6} && out[15] == std::byte{19} && eq(r.take(out), 0u));
        // Whatever the other side says it wrote, no more is read than the ring has.
        std::uint32_t lie = 1u << 30;
        std::memcpy(memory.data(), &lie, 4);
        expect(eq(r.there(), 8u));
    };

    "a position is reached across the end of 32 bits"_test = [] {
        for (const auto reached : {+[](std::uint32_t a, std::uint32_t b) { return gpu::reached(a, b); }, +[](std::uint32_t a, std::uint32_t b) { return audio::reached(a, b); }})
            expect(reached(5, 5) && reached(6, 5) && !reached(4, 5) && reached(3, 0xffff'fff0u) && !reached(0xffff'fff0u, 3));
    };

    "the guest's memory gives only what is inside it"_test = [] {
        std::vector<std::byte> low(0x1000), high(0x2000);
        const machine::Memory memory(low, high, 1ull << 32);
        expect(memory.at(0, 0x1000).has_value());
        expect(memory.at(0x1000, 0).has_value());
        expect(memory.at(1ull << 32, 0x2000).has_value());
        for (const auto [at, length] : {std::pair{0ull, 0x1001ull}, {0x1001, 0}, {~0ull, 2}, {8, ~0ull}, {0x1000, 1},
                                        {(1ull << 32) - 1, 2}, {(1ull << 32) + 0x2000, 1}, {(1ull << 32) + 1, ~0ull}})
            expect(!memory.at(at, length).has_value()) << at << length;
    };
}
