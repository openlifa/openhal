// The conversation over a stream of bytes (SPEC.md §3.13): what would be in memory comes after its message, in whatever pieces it
// arrives, and nothing that comes is believed.
import std;
import boost.ut;
import openhal.audio;
import openhal.display;
import openhal.stream;

using namespace boost::ut;
using namespace openhal;

namespace {

std::vector<std::byte> noise(std::size_t n, unsigned seed) {
    std::mt19937           any{seed};
    std::vector<std::byte> out(n);
    for (auto& b : out) b = static_cast<std::byte>(any() >> 11);
    return out;
}

}  // namespace

int main() {
    "a stream carries what would be in memory, in whatever pieces it comes"_test = [] {
        const std::vector<std::pair<std::vector<std::byte>, std::uint64_t>> said{
            {display::encode(display::Frame{.display = 1, .number = 1, .width = 40, .height = 30}), 4800},
            {display::encode(display::Frame{.display = 1, .number = 2, .width = 40, .height = 30, .changed = {1, 2, 3, 4, 30, 20, 10, 10}}), 48 + 400},
            {display::encode(display::Shifted{1, 0, 10, 40, 20, 0, 0}), 0},
            {display::encode(display::Pointer{.display = 1, .memory = 1, .width = 8, .height = 8}), 256},
            {display::encode(display::Pointer{.display = 1, .name = "text", .width = 8, .height = 8}), 0},
            {display::encode(display::Set{.display = 1, .icon = 1, .icon_side = 16}), 1024},
            {display::encode(display::Give{.number = 7, .type = "text/plain", .there = true, .bytes = 5000}), 5000},
            {display::encode(display::File{9, "one.txt", 77}), 77},
            {display::encode(display::Coded{1, 1, "hevc", true, 0, 0, 64, 64, 333}), 333},
            {display::encode(display::Frame{.display = 1, .number = 3, .width = 40, .height = 30, .changed = {0, 0, 0, 0}}), 0},
            {display::encode(input::Report{1, 2, {3, 4}}), 0},
            {audio::encode(audio::Sound{1, 0xffff'fff0u, 1920}), 1920},
            {audio::encode(audio::Heard{1, 9, 2, 480}), 0},
            {audio::encode(provider::Hello{.interfaces = {"openhal.audio@0.7"}, .parts = {"play", "far"}}), 0}};
        for (const bool runs : {true, false}) {
            std::vector<std::byte>       line;
            std::vector<stream::Carried> sent;
            for (const auto& [message, size] : said) {
                expect(eq(stream::content_of(message).value_or(~0ull), size));
                stream::Carried c{message, runs ? std::vector<std::byte>(static_cast<std::size_t>(size), std::byte{7}) : noise(static_cast<std::size_t>(size), 5)};
                const auto      packed = stream::pack(c);
                expect(fatal(packed.has_value()));
                line.append_range(*packed);
                sent.push_back(std::move(c));
            }
            if (runs) expect(line.size() < 2500_ul) << "what is all the same takes little: " << line.size();
            for (const std::size_t piece : {1uz, 7uz, 4096uz, line.size()}) {
                stream::Reader reader;
                std::size_t    n = 0;
                for (std::size_t at = 0; at < line.size(); at += piece) {
                    reader.feed(std::span(line).subspan(at, std::min(piece, line.size() - at)));
                    for (auto one = reader.next(); one && *one; one = reader.next(), ++n) {
                        const bool same = n < sent.size() && (*one)->message == sent[n].message && (*one)->content == sent[n].content;
                        expect(same) << n << "in pieces of" << piece;
                    }
                }
                expect(eq(n, sent.size()));
            }
        }
    };

    "what a stream does not carry, or is not what it says, ends it"_test = [] {
        for (const auto& message : {display::encode(provider::Memory{1, 4096}), display::encode(provider::Forget{1}), display::encode(display::Files{}), display::encode(display::Reader{}), audio::encode(audio::Tell{1, 2}),
                                    audio::encode(audio::Reached{1, 2}), display::encode(display::Frame{.width = 20000, .height = 1}),
                                    display::encode(display::Frame{.width = 8, .height = 8, .changed = {4, 4, 5, 1}}), display::encode(display::File{1, "much", 1ull << 40})}) {
            expect(!stream::content_of(message));
            wire::Writer out;
            out.put(static_cast<std::uint32_t>(message.size()));
            out.out.append_range(message);
            stream::Reader reader;
            reader.feed(out.out);
            expect(!reader.next());
        }
        const auto frame = display::encode(display::Frame{.width = 64, .height = 64});
        expect(!stream::pack({frame, std::vector<std::byte>(3)}));
        for (unsigned seed = 0; seed < 4000; ++seed) {
            // What follows is changed somewhere, or cut: it is refused, or it is as long as was said.
            auto line = *stream::pack({frame, std::vector<std::byte>(64 * 64 * 4, std::byte{1})});
            std::mt19937 any{seed};
            for (int i = 0; i < 3; ++i) line[any() % line.size()] = static_cast<std::byte>(any());
            stream::Reader reader;
            reader.feed(line);
            if (const auto one = reader.next(); one && *one) expect(eq((*one)->content.size(), stream::content_of((*one)->message).value_or(~0ull)));
        }
    };
}
