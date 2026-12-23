// openhal.conformance.terminal: what a provider of virtual terminals must hold (SPEC.md §10).
//
// The check starts a program on a terminal, types to it as a terminal does (a line is ended by a carriage
// return), leaves and joins again. The program is the harness's, in the words of its system, and does this:
// it writes `ready` once, then answers each line it reads -- `tty`: `controlling`, written to its
// controlling terminal, when its three streams are a terminal; `size`: the terminal's rows and columns, as
// `30 100`; `quit`: it ends with the status 3; any other line L: `got L`.
export module openhal.conformance.terminal;

import std;
import openhal.conformance;
import openhal.terminal;

export namespace openhal::conformance {

struct TerminalHarness {
    terminal::Provider&       provider;
    terminal::Program         program;
    std::chrono::milliseconds patience { 10'000 };    // for each thing the program is waited to say
};

Report check_terminal(TerminalHarness& harness);

}  // namespace openhal::conformance

module :private;

namespace openhal::conformance {

namespace {

class Looker : public terminal::Viewer {
public:
    void output(std::span<const std::byte> written) override {
        const std::scoped_lock held{lock_};
        for (const auto b : written) text_ += static_cast<char>(b);
        told_.notify_all();
    }
    void ended(terminal::Status status) override {
        const std::scoped_lock held{lock_};
        status_ = status;
        told_.notify_all();
    }
    bool says(std::string_view what, std::chrono::milliseconds patience) {
        std::unique_lock held{lock_};
        return told_.wait_for(held, patience, [&] { return text_.contains(what); });
    }
    std::optional<terminal::Status> end(std::chrono::milliseconds patience) {
        std::unique_lock held{lock_};
        told_.wait_for(held, patience, [&] { return status_.has_value(); });
        return status_;
    }
    std::string text() {
        const std::scoped_lock held{lock_};
        return text_;
    }

private:
    std::mutex                      lock_;
    std::condition_variable         told_;
    std::string                     text_;
    std::optional<terminal::Status> status_;
};

}  // namespace

Report check_terminal(TerminalHarness& harness) {
    Report r;
    const auto hold = [&](bool b, std::string what) {
        if (b) ++r.held;
        else r.failed.push_back(std::move(what));
        return b;
    };
    auto& provider = harness.provider;
    const auto patience = harness.patience;
    const auto type = [&](std::uint32_t number, std::string_view line) {
        return provider.type(number, std::as_bytes(std::span(line))).has_value();
    };
    const auto refused = [](const auto& answer) { return !answer && !answer.error().empty(); };

    // Looked on by these until the terminals are closed.
    Looker first, second, third, other;
    const auto opened = provider.open({80, 24});
    if (!hold(opened.has_value(), "10.3 a virtual terminal is made" + (opened ? std::string() : ": " + opened.error()))) return r;
    const auto n = *opened;
    const auto another = provider.open({80, 24});
    hold(another && *another != n, "10.3 each terminal has a number of its own");

    auto is = provider.describe(n);
    hold(is && is->number == n && is->kind == terminal::Kind::virtual_terminal && is->size == terminal::Size{80, 24} && !is->running
             && !is->ended, "10.3 describe says what it is");
    const std::uint32_t none = 0xfffffff0;
    hold(refused(provider.describe(none)) && refused(provider.resize(none, {80, 24})) && refused(provider.start(none, harness.program))
             && refused(provider.join(none, first)) && refused(provider.close(none)), "10.3 what is asked of no terminal is refused");
    hold(refused(provider.start(n, {})), "10.3 a program is named");
    hold(refused(provider.start(n, {.argv = {"/no/such/program"}, .env = {}, .cwd = {}})), "10.3 a program that is not there is refused");

    const auto started = provider.start(n, harness.program);
    if (!hold(started.has_value(), "10.4 a program is started on the terminal" + (started ? std::string() : ": " + started.error()))) return r;
    is = provider.describe(n);
    hold(is && is->running, "10.3 describe says that it runs");
    hold(refused(provider.start(n, harness.program)), "10.6 one program at a time");

    hold(provider.join(n, first).has_value(), "10.6 a viewer joins");
    hold(first.says("ready", patience), "10.2 what the program writes is given");
    hold(type(n, "one\r") && first.says("got one", patience), "10.2 what is typed reaches it");
    hold(type(n, "tty\r") && first.says("controlling", patience), "10.4 it is the program's controlling terminal and its three streams");

    provider.leave(n, first);
    const std::string before = first.text();
    hold(type(n, "two\r"), "10.6 leaving does not end the program");
    hold(provider.resize(n, {100, 30}).has_value(), "10.3 it is resized");
    hold(provider.join(n, second).has_value() && second.says("ready", patience) && second.says("got two", patience),
         "10.6 whoever joins again is given what was written, and what is written");
    hold(first.text() == before, "10.6 whoever left is told nothing more");
    hold(type(n, "size\r") && second.says("30 100", patience), "10.3 the program sees the new size");

    hold(type(n, "quit\r"), "10.2 what is typed reaches it");
    const auto ended = second.end(patience);
    hold(ended && ended->code == 3 && !ended->signalled, "10.3 a program's end is told with its status");
    is = provider.describe(n);
    hold(is && !is->running && is->ended && is->ended->code == 3, "10.3 describe says how it ended");
    hold(provider.join(n, third).has_value() && third.says("got two", patience) && third.end(patience).has_value(),
         "10.6 whoever joins after the end is given what was written and told of the end");

    // Again on the same terminal, and ended by closing it.
    hold(provider.start(n, harness.program).has_value(), "10.6 another program may be started when one has ended");
    hold(provider.join(*another, other).has_value() && provider.start(*another, harness.program).has_value()
             && other.says("ready", patience), "10.3 terminals are apart");
    hold(provider.close(*another).has_value() && other.end(patience).has_value(), "10.6 closing a terminal ends its program");
    hold(refused(provider.describe(*another)), "10.6 a closed terminal is gone");
    hold(provider.close(n).has_value(), "10.6 a terminal is closed");
    return r;
}

}  // namespace openhal::conformance
