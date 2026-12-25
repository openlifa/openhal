// openhal.device: a virtual device of a machine (SPEC.md §9.11 to §9.19) -- what the machine gives it,
// what it is asked, and the services it is answered by: a file service a shared directory, a disk a block
// device.
export module openhal.device;

import std;
export import openhal.audio;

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
    std::uint64_t shared { 0 };                      // the bytes of addresses it places memory at (`Window`); 0 for none
};

// Addresses of the guest's, beside its memory, at which a device places memory while the machine runs (§9.10): files of
// openkal's, borrowed for the call. Both are asked from any context until the device is detached, and are carried out in
// their order; `done` is called once with whether it was, from any context.
struct Window {
    using Done = std::function<void(bool done)>;
    std::uint64_t address { 0 }, bytes { 0 };
    std::function<void(std::uint64_t address, std::uintptr_t file, std::uint64_t bytes, Done done)> place;
    std::function<void(std::uint64_t address, Done done)>                                           withdraw;
};

// One device. All calls come from one thread at a time (§9.11).
class Device {
public:
    virtual ~Device() = default;
    virtual Description describe() const = 0;
    // Before the machine starts, once; first `window`, where the description asks for addresses.
    virtual void window(Window) {}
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

// What a block device asks of its disk (§9.15): bytes at an offset, both whole sectors of 512 bytes and
// within the disk's size.
struct Transfer {
    enum class Kind { read, write, flush, discard };
    Kind          kind { Kind::read };
    std::uint64_t offset { 0 };
    std::uint64_t length { 0 };
    // `length` bytes to be filled (read) or kept (write), the device's own; empty otherwise.
    std::span<std::byte> data;
};
// How a block device asks: the transfer, its bytes kept until `moved`, which is called once with whether it
// was done, from any context: from within the submission too.
using Moved = std::function<void(bool done)>;
using Move = std::function<void(const Transfer& transfer, Moved moved)>;

// A disk that answers where it is asked, and may be called from several threads. A read or a write moves
// all of `bytes` or says it did not; `flush` keeps what was written before it; `discard` says that the
// content is no longer needed, and may do nothing.
template <class D>
concept Disk = requires(D& d, std::uint64_t at, std::uint64_t length, MutableBytes into, Bytes from) {
    { d.size() } -> std::same_as<std::uint64_t>;
    { d.read(at, into) } -> std::same_as<bool>;
    { d.write(at, from) } -> std::same_as<bool>;
    { d.flush() } -> std::same_as<bool>;
    { d.discard(at, length) } -> std::same_as<bool>;
};

// Where a network device's frames from the guest go (§9.16): an Ethernet frame without its checksum, the
// function's to read until it returns.
using SendFrame = std::function<void(Bytes frame)>;

// One event of an input device (§9.17), as Linux's input layer and virtio-input have it: a type (a key, an
// absolute axis, a wheel), which one, and its value.
struct InputEvent {
    std::uint16_t type { 0 };
    std::uint16_t code { 0 };
    std::int32_t  value { 0 };
};
// What the absolute axes of a pointer and of a touch screen run to, from 0, whatever the size of a display.
inline constexpr std::int32_t kAxisMost = 32767;

// A rectangle of a picture, in pixels from its top left.
struct Area {
    std::uint32_t x { 0 }, y { 0 }, width { 0 }, height { 0 };
};
// A picture of a display device (§9.18): `height` rows of `width` pixels, four bytes each, blue, green, red
// and alpha, a row `stride` bytes after the one before it. Empty where nothing is shown.
struct Picture {
    std::uint32_t width { 0 }, height { 0 }, stride { 0 };
    Bytes         pixels;
};
// Where a display device's screen goes: the whole picture and what of it changed, the function's to read
// until it returns.
using Show = std::function<void(const Picture& screen, const Area& changed)>;
// The pointer a guest draws over its screen: where its picture's top left is, the hot spot within it, and the
// picture; empty where none is shown.
struct Cursor {
    std::int32_t  x { 0 }, y { 0 };
    std::uint32_t hot_x { 0 }, hot_y { 0 };
    Picture       picture;
};
using Point = std::function<void(const Cursor& cursor)>;

// The samples of a sound device's two streams (§9.19), openhal.audio's: 48000 frames a second of two
// channels.
inline constexpr audio::Format kSoundFormat { .rate = 48000, .channels = 2 };
// Told when the guest starts or stops playing (output) or recording (input).
using Running = std::function<void(audio::Direction direction, bool running)>;

}  // namespace openhal::device
