// openhal.device: a virtual device of a machine (SPEC.md §9.11 to §9.14) -- what the machine gives it,
// what it is asked, and the file service a shared directory is answered by.
export module openhal.device;

import std;

export namespace openhal::device {

// The guest's memory as a device sees it. Everything the guest writes is untrusted: every address and
// length is looked up here, and what is not wholly inside is not given.
class Memory {
public:
    Memory() = default;
    // `low` begins at address zero, `high` at `high_address`.
    Memory(std::span<std::byte> low, std::span<std::byte> high = {}, std::uint64_t high_address = 0)
        : low_(low), high_(high), high_address_(high_address) {}

    std::optional<std::span<std::byte>> at(std::uint64_t address, std::uint64_t length) const {
        if (address <= low_.size() && length <= low_.size() - address)
            return low_.subspan(static_cast<std::size_t>(address), static_cast<std::size_t>(length));
        if (address < high_address_ || address - high_address_ > high_.size() || length > high_.size() - (address - high_address_))
            return std::nullopt;
        return high_.subspan(static_cast<std::size_t>(address - high_address_), static_cast<std::size_t>(length));
    }

private:
    std::span<std::byte> low_, high_;
    std::uint64_t        high_address_ { 0 };
};

// How a device reaches the guest: the word its interrupt status is read from, and the interrupt.
// The word lies where the provider reads it without asking (§9.9); a device sets bits in it and raises,
// from any context.
struct Line {
    std::atomic<std::uint32_t>* status { nullptr };
    std::function<void()>       raise;
};

// What the machine needs to know to place a device and to say in its tables that it is there.
struct Description {
    std::string   name;            // openhal's name for the kind: `console`, `random`, `share`, `control`
    std::string   hardware_id;     // ACPI's: `LNRO0005` for virtio-mmio
    std::uint64_t window { 0x1000 };                 // the bytes of its registers
    std::optional<std::uint64_t> notify;             // a write here is "there is work"
    std::optional<std::uint64_t> interrupt_status;   // a read gives the line's status word
    std::optional<std::uint64_t> interrupt_ack;      // ones written here are cleared in it
};

// One device. All calls come from one thread at a time (§9.11).
class Device {
public:
    virtual ~Device() = default;
    virtual Description describe() const = 0;
    // Before the machine starts, once.
    virtual void attach(Memory memory, Line line) = 0;
    virtual void read(std::uint64_t offset, std::span<std::byte> into) = 0;
    virtual void write(std::uint64_t offset, std::span<const std::byte> from) = 0;
    // The guest wrote the notify register; where no event carries that, `write` there does the same.
    virtual void notify() = 0;
    // The guest's memory is going: from the return of this the device uses neither it nor the line, also
    // for what is still being answered.
    virtual void detach() = 0;
};

using Bytes = std::span<const std::byte>;
using MutableBytes = std::span<std::byte>;

// What answers a shared directory (§9.14): FUSE requests in, FUSE replies out, as bytes. `answer`
// returns the reply's length, zero for a request that has none, and may be called from several threads.
template <class S>
concept FileService = requires(S& s, std::span<const Bytes> request, std::span<const MutableBytes> reply) {
    { s.answer(request, reply) } -> std::same_as<std::size_t>;
};

// How a shared directory asks for an answer (§9.14): the request and the room for the reply, both the
// device's own and kept until `done`, which is called once with the reply's length, from any context: from
// within the submission too.
using Done = std::function<void(std::size_t length)>;
using Submit = std::function<void(std::span<const Bytes> request, std::span<const MutableBytes> reply, Done done)>;

}  // namespace openhal::device
