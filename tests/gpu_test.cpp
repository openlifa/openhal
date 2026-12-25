// openhal part three, §11: the messages between a graphics cards' provider and a program, and what their check holds,
// against a pretended provider that keeps the specification and others that break it.
import std;
import boost.ut;
import openhal.conformance;
import openhal.conformance.gpu;
import openhal.gpu;

using namespace boost::ut;
using namespace openhal;

namespace {

// A provider with no card: it knows the few commands of the check. `broken` names the clause it breaks.
struct Pretended {
    struct Ring {
        std::uint32_t         memory { 0 };
        std::uint64_t         size { 0 }, messages { 0 };
        std::uint32_t         head { 0 };
        std::uint32_t         reply_memory { 0 };
        std::uint64_t         reply_at { 0 };
        std::vector<gpu::Tell> asked;
    };
    using Memory = std::shared_ptr<std::vector<std::byte>>;

    std::string                         broken;
    std::vector<Memory>                 made;
    std::map<std::uint32_t, Memory>     memories;
    std::map<std::uint64_t, Ring>       rings;
    std::deque<gpu::Message>            replies;
    bool                                ended { false };

    explicit Pretended(std::string what = "") : broken(std::move(what)) {
        gpu::Hello hello{.format = 1, .registry = 0x404165, .extensions = {1, 2, 9}};
        if (broken == "protocol") hello.protocol = 2;
        if (broken == "commands") hello.commands = "virgl";
        if (broken == "extensions") hello.extensions = {2, 1};
        if (broken == "unit") hello.memory_unit = 5000;
        if (broken != "hello") replies.push_back(hello);
    }

    std::span<std::byte> memory(std::uint64_t bytes) {
        made.push_back(std::make_shared<std::vector<std::byte>>(static_cast<std::size_t>(bytes)));
        return *made.back();
    }
    std::optional<gpu::Message> receive() {
        if (replies.empty()) return std::nullopt;
        auto m = std::move(replies.front());
        replies.pop_front();
        return m;
    }
    void send(const gpu::Message& m) {
        // Through the wire and back: what a provider would read.
        const auto read = gpu::decode(gpu::encode(m));
        if (!read || ended) return;
        if (const auto* given = std::get_if<gpu::Memory>(&*read)) memories[given->id] = made.back();
        if (const auto* gone = std::get_if<gpu::Forget>(&*read)) memories.erase(gone->id);
        if (const auto* lend = std::get_if<gpu::Lend>(&*read)) replies.push_back(gpu::Kept{lend->id, broken == "lend" ? "" : "no object"});
        if (const auto* few = std::get_if<gpu::Commands>(&*read)) {
            auto bytes = std::span<const std::byte>(few->bytes);
            while (!bytes.empty() && message_command(bytes)) {}
        }
        if (const auto* tell = std::get_if<gpu::Tell>(&*read)) rings[tell->ring].asked.push_back(*tell);
        if (const auto* fence = std::get_if<gpu::Fence>(&*read); fence && broken != "fence") replies.push_back(gpu::Signalled{fence->timeline, fence->number});
        // Rings go on as far as they can, whichever message came.
        for (auto& [number, ring] : rings) serve(number, ring);
    }

    static std::uint32_t u32(std::span<const std::byte>& in) {
        std::uint32_t v = 0;
        if (in.size() < 4) return 0;
        std::memcpy(&v, in.data(), 4);
        in = in.subspan(4);
        return v;
    }
    static std::uint64_t u64(std::span<const std::byte>& in) {
        const std::uint64_t low = u32(in);
        return low | std::uint64_t{u32(in)} << 32;
    }

    bool message_command(std::span<const std::byte>& in) {
        const auto number = u32(in);
        (void)u32(in);
        const auto ring = u64(in);
        if (number == 188) {
            for (int i = 0; i < 6; ++i) (void)u32(in);    // the pointer, the type and its chain, flags
            auto& r = rings[ring];
            r.memory = u32(in);
            for (int i = 0; i < 7; ++i) (void)u64(in);
            r.size = u64(in);
            (void)u64(in), (void)u64(in);
        }
        else if (number == 189) rings.erase(ring);
        else if (number == 190 || number == 253) (void)u64(in);    // a ring has come as far as it can when a message was read
        else if (number == 251) rings[ring].messages = u64(in);
        else return false;
        return true;
    }

    void serve(std::uint64_t number, Ring& ring) {
        const auto memory = memories.find(ring.memory);
        if (memory == memories.end()) return;
        auto& at = *memory->second;
        const auto word = [&](std::uint64_t offset) { return reinterpret_cast<std::uint32_t*>(at.data() + offset); };
        while (!ended && ring.head != *word(64)) {
            std::vector<std::byte> bytes;
            for (auto i = ring.head; i != *word(64); ++i) bytes.push_back(at[192 + i % ring.size]);
            auto in = std::span<const std::byte>(bytes);
            if (!ring_command(ring, in)) break;
            ring.head += static_cast<std::uint32_t>(bytes.size() - in.size());
            if (broken != "head") *word(0) = ring.head;
        }
        if (broken != "sleeps") *word(128) = 1;
        std::erase_if(ring.asked, [&](const gpu::Tell& tell) {
            if (ended || !gpu::reached(ring.head, tell.position)) return false;
            if (broken != "tell") replies.push_back(gpu::Reached{number, tell.position});
            return true;
        });
    }

    bool ring_command(Ring& ring, std::span<const std::byte>& in) {
        const auto number = u32(in);
        (void)u32(in);
        if (number == 252) return u64(in) <= ring.messages || broken == "order";
        if (number == 178) {
            (void)u64(in);
            ring.reply_memory = u32(in);
            ring.reply_at = u64(in) + (broken == "offset" ? 4 : 0);
            (void)u64(in);
            return true;
        }
        if (number == 137) {
            (void)u64(in);
            const std::array<std::uint32_t, 5> answer{137, 0, 1, 0, 1u << 22};
            if (const auto to = memories.find(ring.reply_memory); to != memories.end())
                std::memcpy(to->second->data() + ring.reply_at, answer.data(), sizeof answer);
            return true;
        }
        if (broken == "silent") return true;
        ended = true;
        replies.push_back(gpu::Ended{broken == "reason" ? "" : "no command"});
        return false;
    }
};
static_assert(conformance::GpuHarness<Pretended>);

std::vector<gpu::Message> every_message() {
    return {gpu::Hello{.format = 1, .registry = 4, .extensions = {3, 70, 385}, .memory_unit = 65536}, gpu::Refused{{"one", "two"}},
            gpu::Memory{5, 1u << 20}, gpu::Forget{5}, gpu::Commands{{std::byte{1}, std::byte{2}}}, gpu::Tell{1, 2}, gpu::Reached{1, 2},
            gpu::Ended{"why"}, gpu::Lend{77, 5}, gpu::Lent{5, 1u << 20}, gpu::Kept{5, "why"}, gpu::Fence{3, 7}, gpu::Signalled{3, 7}};
}

}  // namespace

int main() {
    "every message of the gpu survives the wire"_test = [] {
        const auto all = every_message();
        expect(eq(all.size(), std::variant_size_v<gpu::Message>));
        for (std::size_t i = 0; i < all.size(); ++i) {
            const auto bytes = gpu::encode(all[i]);
            expect(eq(std::to_integer<std::size_t>(bytes[0]), i + 1));
            const auto back = gpu::decode(bytes);
            expect(back.has_value() >> fatal);
            expect(eq(back->index(), i));
            expect(gpu::encode(*back) == bytes);
            expect(!gpu::decode(std::span(bytes).first(bytes.size() - 1)).has_value());
        }
        expect(eq(gpu::handles_of(gpu::Memory{}), 1u) and eq(gpu::handles_of(gpu::Hello{}), 0u));
    };

    "any bytes get an answer from the gpu's reader"_test = [] {
        std::mt19937_64 random{20261225};
        const auto all = every_message();
        for (int round = 0; round < 50'000; ++round) {
            auto bytes = gpu::encode(all[random() % all.size()]);
            for (auto n = random() % 5; n > 0; --n) bytes[random() % bytes.size()] = static_cast<std::byte>(random());
            bytes.resize(random() % (bytes.size() + 1));
            const auto read = gpu::decode(bytes);
            expect(read.has_value() || !read.error().empty());
        }
    };

    "a position is reached across the end of 32 bits"_test = [] {
        expect(gpu::reached(5, 5) and gpu::reached(6, 5) and not gpu::reached(4, 5));
        expect(gpu::reached(3, 0xffff'fff0u) and not gpu::reached(0xffff'fff0u, 3));
    };

    "a provider that keeps §11 passes"_test = [] {
        Pretended provider;
        const auto report = conformance::check_gpu(provider);
        expect(report.ok()) << (report.failed.empty() ? "" : report.failed.front());
        expect(ge(report.held, 11));
    };

    "one that breaks a clause of §11 is told which"_test = [] {
        for (const auto& [what, clause] : std::initializer_list<std::pair<const char*, std::string_view>>{
                 {"hello", "11.3"}, {"protocol", "11.3"}, {"commands", "11.3"}, {"extensions", "11.3"}, {"unit", "11.4"},
                 {"head", "11.5"}, {"tell", "11.5"}, {"offset", "11.5"}, {"order", "11.5"}, {"lend", "11.4"}, {"fence", "11.6"}, {"silent", "11.7"}, {"reason", "11.7"}}) {
            Pretended provider{what};
            const auto report = conformance::check_gpu(provider);
            expect(!report.ok()) << what;
            expect(std::ranges::any_of(report.failed, [&](const std::string& f) { return f.starts_with(clause); })) << what;
        }
    };
}
