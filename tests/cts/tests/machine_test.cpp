// What the checks of processors and of a machine's devices hold (§9), against a pretended provider and device that keep the
// specification and others that break it.
import std;
import boost.ut;
import openhal.conformance;
import openhal.conformance.cpu;
import openhal.conformance.machine;
import openhal.cpu;
import openhal.machine;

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
struct Header : machine::Device {
    bool bad_magic { false };
    machine::Description describe() const override {
        return {.name = "random", .hardware_id = "LNRO0005", .notify = 0x50, .interrupt_status = 0x60, .interrupt_ack = 0x64};
    }
    void attach(machine::Memory, machine::Line) override {}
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
    machine::Memory memory;
    void attach(machine::Memory given, machine::Line) override { memory = given; }
    void notify() override {
        if (const auto first = memory.at(0, 1)) (*first)[0] = static_cast<std::byte>(std::to_integer<int>((*first)[0]) + 1);
    }
};

}  // namespace

int main() {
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
}
