// openhal.terminal: a provider of terminals (SPEC.md §10) -- what is asked of it, and what whoever looks at a
// terminal is told. The bus endpoints of §10.2 and §10.3 are offered over this.
export module openhal.terminal;

import std;

export namespace openhal::terminal {

enum class Kind : std::uint8_t { console, virtual_terminal, remote };
std::string_view name_of(Kind kind);

struct Size {
    std::uint16_t cols { 80 };
    std::uint16_t rows { 24 };
    bool operator==(const Size&) const = default;
};

struct Program {
    std::vector<std::string>                         argv;
    std::vector<std::pair<std::string, std::string>> env;    // over the provider's own
    std::string                                      cwd;    // the provider's own when empty
};

// How a program on a terminal ended: its status, or the number of what ended it.
struct Status {
    int  code { 0 };
    bool signalled { false };
};

struct Description {
    std::uint32_t         number { 0 };
    Kind                  kind { Kind::virtual_terminal };
    Size                  size;
    bool                  running { false };
    std::optional<Status> ended;    // the last program's
};

// Whoever looks at a terminal. It is told one thing at a time and does not call the provider from within.
class Viewer {
public:
    virtual ~Viewer() = default;
    virtual void output(std::span<const std::byte> written) = 0;
    virtual void ended(Status status) = 0;
};

// The least of what was written last that whoever joins is given (§10.6).
inline constexpr std::size_t kKept = 64 * 1024;

// Every call may come from any thread.
class Provider {
public:
    virtual ~Provider() = default;
    virtual std::expected<std::uint32_t, std::string> open(Size size) = 0;
    virtual std::expected<void, std::string> resize(std::uint32_t number, Size size) = 0;
    virtual std::expected<void, std::string> start(std::uint32_t number, const Program& program) = 0;
    virtual std::expected<Description, std::string> describe(std::uint32_t number) = 0;
    // `viewer` is given what is kept, then what is written, until it leaves; it stays the caller's.
    virtual std::expected<void, std::string> join(std::uint32_t number, Viewer& viewer) = 0;
    virtual void leave(std::uint32_t number, Viewer& viewer) = 0;
    // What is typed, for the program that runs.
    virtual std::expected<void, std::string> type(std::uint32_t number, std::span<const std::byte> typed) = 0;
    // Releases the terminal; a program that runs on it is ended.
    virtual std::expected<void, std::string> close(std::uint32_t number) = 0;
};

}  // namespace openhal::terminal

module :private;

namespace openhal::terminal {

std::string_view name_of(Kind kind) {
    switch (kind) {
        case Kind::console:          return "console";
        case Kind::virtual_terminal: return "virtual";
        case Kind::remote:           return "remote";
    }
    return "unknown";
}

}  // namespace openhal::terminal
