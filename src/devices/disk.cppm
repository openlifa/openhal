// openhal.disk: what a disk is beyond its sectors (SPEC.md §9.15) -- its traits, and how one is made, opened, derived from
// another, put in order and looked through. How it lies in a file is the implementation's.
export module openhal.disk;

import std;
export import openhal.disk.sectors;

export namespace openhal::disk {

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
