// openhal: the terminal check holds a pretended provider, and refuses each that breaks a clause.
import std;
import boost.ut;
import openhal.conformance;
import openhal.conformance.terminal;
import openhal.terminal;

using namespace boost::ut;
namespace terminal = openhal::terminal;

namespace {

enum class Fault { none, forgets, keeps_viewers, two_at_once, any_program, keeps_the_old_size };

// Terminals whose one program is the check's, played here: it answers each line as it is typed.
class Pretended : public terminal::Provider {
public:
    explicit Pretended(Fault fault = Fault::none) : fault_(fault) {}

    std::expected<std::uint32_t, std::string> open(terminal::Size size) override {
        terminals_[++made_].size = size;
        return made_;
    }
    std::expected<void, std::string> resize(std::uint32_t number, terminal::Size size) override {
        auto* t = find(number);
        if (!t) return std::unexpected("no such terminal");
        if (fault_ != Fault::keeps_the_old_size) t->size = size;
        return {};
    }
    std::expected<void, std::string> start(std::uint32_t number, const terminal::Program& program) override {
        auto* t = find(number);
        if (!t) return std::unexpected("no such terminal");
        if (program.argv.empty()) return std::unexpected("no program is named");
        if (program.argv[0] != "session" && fault_ != Fault::any_program) return std::unexpected("there is no such program");
        if (t->running && fault_ != Fault::two_at_once) return std::unexpected("a program runs");
        t->running = true;
        t->ended.reset();
        say(*t, "ready\r\n");
        return {};
    }
    std::expected<terminal::Description, std::string> describe(std::uint32_t number) override {
        auto* t = find(number);
        if (!t) return std::unexpected("no such terminal");
        return terminal::Description{number, terminal::Kind::virtual_terminal, t->size, t->running, t->ended};
    }
    std::expected<void, std::string> join(std::uint32_t number, terminal::Viewer& viewer) override {
        auto* t = find(number);
        if (!t) return std::unexpected("no such terminal");
        if (fault_ != Fault::forgets) viewer.output(std::as_bytes(std::span(t->kept)));
        if (t->ended) viewer.ended(*t->ended);
        t->viewers.push_back(&viewer);
        return {};
    }
    void leave(std::uint32_t number, terminal::Viewer& viewer) override {
        if (auto* t = find(number); t && fault_ != Fault::keeps_viewers) std::erase(t->viewers, &viewer);
    }
    std::expected<void, std::string> type(std::uint32_t number, std::span<const std::byte> typed) override {
        auto* t = find(number);
        if (!t || !t->running) return std::unexpected("nothing reads it");
        std::string line(reinterpret_cast<const char*>(typed.data()), typed.size());
        line.pop_back();
        if (line == "quit") end(*t, {3, false});
        else if (line == "tty") say(*t, "controlling\r\n");
        else if (line == "size") say(*t, std::format("{} {}\r\n", t->size.rows, t->size.cols));
        else say(*t, "got " + line + "\r\n");
        return {};
    }
    std::expected<void, std::string> close(std::uint32_t number) override {
        auto* t = find(number);
        if (!t) return std::unexpected("no such terminal");
        if (t->running) end(*t, {1, true});
        terminals_.erase(number);
        return {};
    }

private:
    struct Terminal {
        terminal::Size                  size;
        bool                            running { false };
        std::optional<terminal::Status> ended;
        std::string                     kept;
        std::vector<terminal::Viewer*>  viewers;
    };
    Terminal* find(std::uint32_t number) {
        const auto found = terminals_.find(number);
        return found == terminals_.end() ? nullptr : &found->second;
    }
    static void say(Terminal& t, std::string_view text) {
        t.kept += text;
        for (auto* v : t.viewers) v->output(std::as_bytes(std::span(text)));
    }
    static void end(Terminal& t, terminal::Status status) {
        t.running = false;
        t.ended = status;
        for (auto* v : t.viewers) v->ended(status);
    }
    Fault                             fault_;
    std::uint32_t                     made_ { 0 };
    std::map<std::uint32_t, Terminal> terminals_;
};

openhal::conformance::Report checked(Fault fault) {
    Pretended provider{fault};
    openhal::conformance::TerminalHarness harness{provider, {.argv = {"session"}, .env = {}, .cwd = {}}, std::chrono::milliseconds(20)};
    return openhal::conformance::check_terminal(harness);
}

}  // namespace

int main() {
    "a provider that keeps §10 holds the check"_test = [] {
        const auto r = checked(Fault::none);
        expect(r.ok()) << std::ranges::to<std::string>(std::views::join_with(r.failed, std::string_view("; ")));
        expect(r.held >= 25_i);
    };
    "each fault is found"_test = [] {
        const std::array<std::pair<Fault, std::string_view>, 5> faults {{
            {Fault::forgets, "10.6 whoever joins again"},
            {Fault::keeps_viewers, "10.6 whoever left"},
            {Fault::two_at_once, "10.6 one program at a time"},
            {Fault::any_program, "10.3 a program that is not there"},
            {Fault::keeps_the_old_size, "10.3 the program sees the new size"},
        }};
        for (const auto& [fault, clause] : faults) {
            const auto r = checked(fault);
            expect(std::ranges::any_of(r.failed, [&](const std::string& f) { return f.starts_with(clause); })) << clause;
        }
    };
}
