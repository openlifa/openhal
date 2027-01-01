// openhal.disk.sectors: a disk as its sectors, and what its user decides by (SPEC.md §9.15). By itself, for whoever has a disk and keeps none: it
// allocates nothing and says nothing in words.
export module openhal.disk.sectors;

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
    std::uint64_t apart { 512 };           // a write at a multiple of so many bytes, and of some of them, harms nothing beside it where the power is lost
    bool operator==(const Traits&) const = default;
};

}  // namespace openhal::disk
