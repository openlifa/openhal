// openhal.disk: what a disk is beyond its sectors (SPEC.md §9.15) -- its traits, and how one is made, opened, derived from
// another, put in order and looked through. How it lies in a file is the implementation's.
export module openhal.disk;

import std;

export namespace openhal::disk {

// A disk that answers where it is asked, in whole sectors of 512 bytes, and may be called from several threads. A read or a
// write moves all of `bytes` or says it did not; `flush` keeps what was written before it; `discard` says that the content is
// no longer needed, and may do nothing.
template <class D>
concept Disk = requires(D& d, std::uint64_t at, std::uint64_t length, std::span<std::byte> into, std::span<const std::byte> from) {
    { d.size() } -> std::same_as<std::uint64_t>;
    { d.read(at, into) } -> std::same_as<bool>;
    { d.write(at, from) } -> std::same_as<bool>;
    { d.flush() } -> std::same_as<bool>;
    { d.discard(at, length) } -> std::same_as<bool>;
};

// What its user decides by, in place of a name of an implementation.
struct Traits {
    bool          read_only { false };
    bool          gives_back { false };    // what is discarded is given back to whoever keeps the disk
    bool          resizable { false };
    std::uint64_t unit { 512 };            // it takes room in pieces of so many bytes
    bool operator==(const Traits&) const = default;
};

struct Extent {
    std::uint64_t offset { 0 }, length { 0 };
    bool operator==(const Extent&) const = default;
};

template <class T> using Result = std::expected<T, std::string>;    // or why not, in words for a person

// A disk that says what it is, and which ranges it holds itself: in order, none twice, and every one written since it was derived.
template <class D>
concept Described = Disk<D> && requires(const D& d) {
    { d.traits() } -> std::same_as<Traits>;
    { d.extents() } -> std::same_as<Result<std::vector<Extent>>>;
};

// Who keeps disks in one way. `S::File` is where one lies, given by the caller and no name; `S::Disk` is one that is open. The
// disk beneath another is given by whoever opens that one, and is refused where it is not the one it was derived from.
template <class S>
concept Store = Described<typename S::Disk>
    && requires(const S& s, typename S::File file, std::uint64_t size, bool writes, std::shared_ptr<typename S::Disk> disk) {
           { s.name() } -> std::convertible_to<std::string_view>;
           { s.make(file, size) } -> std::same_as<Result<std::shared_ptr<typename S::Disk>>>;             // holding zeroes
           { s.open(file, writes, disk) } -> std::same_as<Result<std::shared_ptr<typename S::Disk>>>;     // `disk`: the one beneath, or none
           { s.derive(disk, file) } -> std::same_as<Result<std::shared_ptr<typename S::Disk>>>;
           { s.detach(*disk) } -> std::same_as<Result<void>>;
           { s.compact(*disk, file) } -> std::same_as<Result<void>>;                                      // into another
           { s.check(file) } -> std::same_as<Result<std::vector<std::string>>>;                           // what is wrong with it
       };

}  // namespace openhal::disk
