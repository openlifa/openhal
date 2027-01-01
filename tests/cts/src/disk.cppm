// openhal.conformance.disk: what whoever keeps disks must hold (SPEC.md §9.15).
export module openhal.conformance.disk;

import std;
import openhal.conformance;
import openhal.disk;

export namespace openhal::conformance {

// New places for disks, as many as are asked for; whoever checks lets a disk go before it opens its place again.
template <class H>
concept DiskHarness = disk::Store<typename H::Store> && requires(H& h) {
    { h.store() } -> std::convertible_to<const typename H::Store&>;
    { h.file() } -> std::same_as<typename H::Store::File>;
    // Whether this store derives; one that does not answers `derive` with a reason.
    { h.derives() } -> std::same_as<bool>;
};

template <DiskHarness H>
Report check_disk(H& h) {
    Report r;
    const auto hold = [&](bool b, std::string_view what) { return r.hold(b, what); };
    constexpr std::uint64_t kSize = 16u << 20, kFar = 12u << 20;
    using Bytes = std::vector<std::byte>;
    const auto filled = [](std::size_t n, int with) { return Bytes(n, static_cast<std::byte>(with)); };
    const auto has = [&](auto& d, std::uint64_t at, std::size_t n, int with) {
        Bytes got(n, std::byte{0x5a});
        return d.read(at, got) && got == filled(n, with);
    };
    const auto& store = h.store();
    const auto place = h.file();
    auto made = store.make(place, kSize);
    if (!hold(made && *made && (*made)->size() == kSize, "9.15 a disk is made at a size")) return r;
    auto one = *std::move(made);
    const auto unit = one->traits().unit;
    hold(std::has_single_bit(unit) && unit >= 512 && !one->traits().read_only, "9.15 a disk says in which pieces it takes room, and that it is written");
    const auto apart = one->traits().apart;
    hold(std::has_single_bit(apart) && apart >= 512 && apart <= 1u << 16, "9.15 a disk says at which size a write is kept apart");
    hold(has(*one, 0, 4096, 0) && has(*one, kSize - 512, 512, 0), "9.15 a new disk holds zeroes, to its end");
    hold(one->write(512, filled(1024, 1)) && one->write(kFar - 512, filled(4096, 2)) && has(*one, 512, 1024, 1) && has(*one, kFar - 512, 4096, 2)
             && has(*one, 0, 512, 0) && has(*one, 1536, 512, 0) && has(*one, kFar + 3584, 512, 0),
         "9.15 what was written is read, and what lies beside it is as it was");
    Bytes over(1024);
    hold(!one->read(kSize - 512, over) && !one->write(kSize, filled(512, 9)), "9.15 what reaches beyond the end is refused");
    const auto ranges = one->extents();
    const auto within = [&](std::uint64_t at, std::uint64_t n) {
        return ranges && std::ranges::any_of(*ranges, [&](const disk::Extent& e) { return e.offset <= at && at + n <= e.offset + e.length; });
    };
    hold(ranges && within(512, 1024) && within(kFar, 512)
             && std::ranges::adjacent_find(*ranges, [](const auto& a, const auto& b) { return a.offset + a.length > b.offset; }) == ranges->end()
             && (ranges->empty() || ranges->back().offset + ranges->back().length <= kSize),
         "9.15 the ranges it holds are told in order, and what was written is among them");
    hold(one->discard(512, 512) && has(*one, 1024, 512, 1) && has(*one, kFar, 512, 2), "9.15 a discard changes nothing beside it");
    one->write(512, filled(512, 1));
    hold(one->flush(), "9.15 a disk is flushed");
    one.reset();
    const auto wrong = store.check(place);
    hold(wrong && wrong->empty(), "9.15 there is nothing wrong with it");
    auto again = store.open(place, false, nullptr);
    if (!hold(again && (*again)->size() == kSize && has(**again, 512, 1024, 1) && has(**again, kFar, 512, 2), "9.15 opened again it holds what it held")) return r;
    hold((*again)->traits().read_only && !(*again)->write(0, filled(512, 3)) && has(**again, 0, 512, 0), "9.15 one that is only read is not written");

    const auto other = h.file();
    if (!h.derives()) {
        const auto refused = store.derive(*again, other);
        hold(!refused && !refused.error().empty(), "9.15 one that derives no disk says why");
        return r;
    }
    auto derived = store.derive(*again, other);
    if (!hold(derived && (*derived)->size() == kSize && has(**derived, 512, 1024, 1) && has(**derived, 0, 512, 0), "9.15 a derived disk reads as the one beneath")) return r;
    auto two = *std::move(derived);
    const auto none = two->extents();
    hold(none && none->empty(), "9.15 and holds nothing itself");
    hold(two->write(1024, filled(512, 4)) && has(*two, 512, 512, 1) && has(*two, 1024, 512, 4) && has(*two, 1536, 512, 0) && has(**again, 1024, 512, 1),
         "9.15 what is written to it is its own, and the one beneath is as it was");
    const auto own = two->extents();
    hold(own && !own->empty() && std::ranges::all_of(*own, [&](const auto& e) { return e.offset + e.length <= kFar - 512; }), "9.15 its ranges are those written since, and none of the one beneath");
    // Nothing reads as zeroes there because nobody wrote it: what was given back stays given back.
    hold(two->write(kFar, filled(512, 0)) && has(*two, kFar, 512, 0) && has(**again, kFar, 512, 2), "9.15 zeroes that were written hide what lies beneath");
    hold(two->flush(), "9.15 a derived disk is flushed");
    two.reset();
    hold(!store.open(other, true, nullptr), "9.15 a derived disk is not opened without the one beneath");
    const auto third = h.file();
    if (auto stranger = store.make(third, kSize)) hold(!store.open(other, true, *stranger), "9.15 nor with another one beneath");
    auto back = store.open(other, true, *again);
    if (!hold(back && has(**back, 1024, 512, 4) && has(**back, 512, 512, 1), "9.15 with the one beneath it is what it was")) return r;
    const auto packed = h.file();
    hold(store.compact(**back, packed).has_value(), "9.15 a disk is compacted into another");
    if (auto small = store.open(packed, false, nullptr); hold(small.has_value(), "9.15 which needs none beneath"))
        hold(has(**small, 512, 512, 1) && has(**small, 1024, 512, 4) && has(**small, kFar, 512, 0) && has(**small, kFar + 512, 512, 2), "9.15 and holds the same");
    hold(store.detach(**back).has_value() && has(**back, 512, 512, 1) && has(**back, kFar + 512, 512, 2), "9.15 a disk is detached and holds what it held");
    back->reset();
    auto alone = store.open(other, false, nullptr);
    hold(alone && has(**alone, 512, 512, 1) && has(**alone, 1024, 512, 4) && has(**alone, kFar + 512, 512, 2), "9.15 and is opened without the one that was beneath");
    return r;
}

}  // namespace openhal::conformance
