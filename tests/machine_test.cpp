// openhal part two: the messages of the execution context and what the checks of processors and devices
// hold, against a pretended provider and device that keep the specification and others that break it.
import std;
import boost.ut;
import openhal.conformance;
import openhal.conformance.cpu;
import openhal.conformance.device;
import openhal.cpu;
import openhal.device;

using namespace boost::ut;
using namespace openhal;

namespace {

// A provider with no processor behind it; `broken` names the clause it breaks.
struct Pretended {
    std::string                  broken;
    std::vector<std::byte>       mapped, started;    // the last memory made, and the one the machine began with
    std::deque<cpu::Message>     replies;
    bool                         made { false };
    std::set<std::uint64_t>      placed;

    Pretended(std::string what = "") : broken(std::move(what)) {
        if (broken != "hello") replies.push_back(cpu::Hello{.backend = "none", .processors = 2, .memory_bytes = 1ull << 30,
                                                            .modes = {broken == "arm64" ? cpu::Mode::arm64_el1 : cpu::Mode::x86_32_protected},
                                                            .counter_hz = broken == "counter" ? 1000u : broken == "counts" ? 2'500'000'000u : 0u});
    }
    std::span<std::byte> memory(std::uint64_t bytes) {
        if (bytes) mapped.assign(static_cast<std::size_t>(bytes), std::byte{0});
        return mapped;
    }
    void send(const cpu::Message& m) {
        // Through the wire and back: what a provider would read.
        const auto read = cpu::decode(cpu::encode(m));
        if (!read) return;
        if (const auto* create = std::get_if<cpu::Create>(&*read)) {
            if (create->processors > 2 && broken != "refuse") return replies.push_back(cpu::Refused{{"too many processors"}});
            started = mapped;
            return replies.push_back(cpu::Created{});
        }
        if (std::holds_alternative<cpu::Notify>(*read) || std::holds_alternative<cpu::Interrupt>(*read))
            return replies.push_back(cpu::Event{});
        if (const auto* shared = std::get_if<cpu::Register>(&*read)) {
            if (shared->offset >= cpu::kRegisterBytes && broken != "outside") return replies.push_back(cpu::Refused{{"outside"}});
            return replies.push_back(cpu::Done{});
        }
        const auto answer = [&](bool well) { replies.push_back(well ? cpu::Message{cpu::Done{}} : cpu::Message{cpu::Refused{{"no"}}}); };
        if (const auto* place = std::get_if<cpu::Place>(&*read)) answer(broken == "over" || (place->address >= 1u << 21 && placed.insert(place->address).second));
        if (const auto* gone = std::get_if<cpu::Withdraw>(&*read)) answer(placed.erase(gone->address) || broken == "withdraw");
        if (std::holds_alternative<cpu::Pause>(*read) && broken != "pause") replies.push_back(cpu::Paused{});
        if (std::holds_alternative<cpu::Stop>(*read)) replies.push_back(cpu::Ended{broken == "stop" ? cpu::End::fault : cpu::End::stopped, ""});
    }
    std::optional<cpu::Message> receive() {
        if (replies.empty()) return std::nullopt;
        auto m = std::move(replies.front());
        replies.pop_front();
        return m;
    }
    bool wait(std::size_t) { return false; }
    bool signal(std::size_t) { return true; }
};
static_assert(conformance::MachineHarness<Pretended>);

// A device that is a virtio-mmio header and nothing behind it.
struct Header : device::Device {
    bool bad_magic { false };
    device::Description describe() const override {
        return {.name = "random", .hardware_id = "LNRO0005", .notify = 0x50, .interrupt_status = 0x60, .interrupt_ack = 0x64};
    }
    void attach(device::Memory, device::Line) override {}
    void read(std::uint64_t offset, std::span<std::byte> into) override {
        const std::uint32_t value = offset == 0 ? (bad_magic ? 0u : 0x74726976u) : offset == 4 ? 2 : offset == 8 ? 4 : offset == 0x10 ? 1 : 0;
        for (std::size_t i = 0; i < into.size(); ++i) into[i] = static_cast<std::byte>(i < 4 ? value >> (8 * i) : 0);
    }
    void write(std::uint64_t, std::span<const std::byte>) override {}
    void notify() override {}
    void detach() override {}
};

// One that goes on writing the memory it was given after it is detached.
struct Stubborn : Header {
    device::Memory memory;
    void attach(device::Memory given, device::Line) override { memory = given; }
    void notify() override {
        if (const auto first = memory.at(0, 1)) (*first)[0] = static_cast<std::byte>(std::to_integer<int>((*first)[0]) + 1);
    }
};

std::vector<cpu::Message> every_message() {
    return {cpu::Hello{.backend = "kvm", .processors = 8, .memory_bytes = 1ull << 40,
                       .modes = {cpu::Mode::x86_64_long, cpu::Mode::x86_32_protected}, .hardware = true, .counter_hz = 2'500'000'000},
            cpu::Create{.processors = 3, .memory_bytes = 1 << 20, .start = {.instruction = 7, .stack = 8, .argument1 = 9, .descriptor_limit = 31}},
            cpu::Created{}, cpu::Refused{{"one", "two"}}, cpu::Notify{0xd0000050, 4}, cpu::Interrupt{5},
            cpu::Register{0x60, cpu::RegisterKind::write_clears, 4}, cpu::Event{}, cpu::Done{}, cpu::Run{}, cpu::Pause{},
            cpu::Paused{}, cpu::Stop{}, cpu::Access{.processor = 1, .space = cpu::Space::port, .address = 0x3f8, .size = 1, .write = true, .value = 65},
            cpu::Answer{1, 42}, cpu::Ended{cpu::End::reboot, "why"}, cpu::Place{1ull << 40, 65536}, cpu::Withdraw{1ull << 40}};
}

}  // namespace

int main() {
    "every message survives the wire"_test = [] {
        const auto all = every_message();
        expect(eq(all.size(), std::variant_size_v<cpu::Message>));
        for (std::size_t i = 0; i < all.size(); ++i) {
            const auto bytes = cpu::encode(all[i]);
            expect(eq(std::to_integer<std::size_t>(bytes[0]), i + 1));
            const auto back = cpu::decode(bytes);
            expect(back.has_value() >> fatal);
            expect(eq(back->index(), i));
            expect(cpu::encode(*back) == bytes);
            // Cut short, or with more behind it, it is not a message.
            expect(!cpu::decode(std::span(bytes).first(bytes.size() - 1)).has_value());
            auto longer = bytes;
            longer.push_back(std::byte{0});
            expect(!cpu::decode(longer).has_value());
        }
    };

    "any bytes get an answer"_test = [] {
        std::mt19937_64 random{20261223};
        const auto all = every_message();
        for (int round = 0; round < 50'000; ++round) {
            auto bytes = cpu::encode(all[random() % all.size()]);
            for (auto n = random() % 5; n > 0; --n) bytes[random() % bytes.size()] = static_cast<std::byte>(random());
            bytes.resize(random() % (bytes.size() + 1));
            const auto read = cpu::decode(bytes);
            expect(read.has_value() || !read.error().empty());
        }
        std::vector<std::string> many(2000, "a reason");
        expect(cpu::encode(cpu::Refused{many}).size() <= cpu::kMaxMessage);
    };

    "a provider that keeps the conversation passes"_test = [] {
        Pretended provider;
        const auto report = conformance::check_processors(provider);
        expect(report.ok()) << (report.failed.empty() ? "" : report.failed.front());
        expect(gt(report.held, 8));
    };

    "the conversation is the same for an arm64 provider"_test = [] {
        Pretended provider{"arm64"};
        const auto report = conformance::check_processors(provider);
        expect(report.ok()) << (report.failed.empty() ? "" : report.failed.front());
        expect(provider.started[0x1000] == std::byte{0xdf}) << "the arm64 program is the one placed";
    };

    "a provider that knows how fast its counter counts passes too"_test = [] {
        Pretended provider{"counts"};
        const auto report = conformance::check_processors(provider);
        expect(report.ok()) << (report.failed.empty() ? "" : report.failed.front());
    };

    "each clause has a provider that breaks it"_test = [] {
        const auto failed = [](std::string broken) {
            Pretended provider{broken};
            const auto report = conformance::check_processors(provider);
            return report.failed.empty() ? std::string("held") : report.failed.front().substr(0, report.failed.front().find(' '));
        };
        expect(eq(failed("hello"), std::string("9.4")));
        expect(eq(failed("refuse"), std::string("9.4")));
        expect(eq(failed("outside"), std::string("9.9")));
        expect(eq(failed("over"), std::string("9.10")));
        expect(eq(failed("withdraw"), std::string("9.10")));
        expect(eq(failed("counter"), std::string("9.9")));
        expect(eq(failed("pause"), std::string("9.5")));
        expect(eq(failed("stop"), std::string("9.5")));
        Pretended runs_nothing;
        expect(!conformance::check_guest(runs_nothing).ok());
        Pretended starts_nothing;
        expect(!conformance::check_start(starts_nothing).ok());
    };

    "a device is checked"_test = [] {
        Header good;
        const auto report = conformance::check_device(good, 2000);
        expect(report.ok()) << (report.failed.empty() ? "" : report.failed.front());
        Header bad;
        bad.bad_magic = true;
        expect(!conformance::check_device(bad, 10).ok());
        Stubborn stubborn;
        const auto held = conformance::check_device(stubborn, 2000);
        expect(eq(held.failed.size(), 1u) && held.failed.front().starts_with("9.11"));
    };

    "the guest's memory gives only what is inside it"_test = [] {
        std::vector<std::byte> low(0x1000), high(0x2000);
        const device::Memory memory(low, high, 1ull << 32);
        expect(memory.at(0, 0x1000).has_value());
        expect(memory.at(0x1000, 0).has_value());
        expect(memory.at(1ull << 32, 0x2000).has_value());
        for (const auto [at, length] : {std::pair{0ull, 0x1001ull}, {0x1001, 0}, {~0ull, 2}, {8, ~0ull}, {0x1000, 1},
                                        {(1ull << 32) - 1, 2}, {(1ull << 32) + 0x2000, 1}, {(1ull << 32) + 1, ~0ull}})
            expect(!memory.at(at, length).has_value()) << at << length;
    };
}
