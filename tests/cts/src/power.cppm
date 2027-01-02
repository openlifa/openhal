// openhal.conformance.power: what a provider that says how a computer runs must hold (SPEC.md §14).
//
// A harness that can have it change says so by `change()`: after it the supply, and a battery the computer runs by, are other than they were.
export module openhal.conformance.power;

import std;
import openhal.conformance;
export import openhal.conformance.provider;
import openhal.power;

export namespace openhal::conformance {

template <class H>
concept PowerHarness = ProviderHarness<H, power::Message>;

template <PowerHarness H>
Report check_power(H& h) {
    using power::Message;
    Report r;
    const auto hold  = [&](bool b, std::string_view what) { return r.hold(b, what); };
    const auto hello = meets<Message>(h, r, power::kInterface);
    if (!hello) return r;
    const auto does = [&](std::string_view part) { return std::ranges::contains(hello->parts, part); };
    const bool supply = does(power::part::supply), batteries = does(power::part::batteries);
    if (!hold(supply || batteries, "14.1 it states the supply, the batteries, or both")) return r;

    Told told;
    std::optional<power::Supply> says;
    std::map<std::uint32_t, power::Battery> each;
    bool all = !batteries, known = true, once = true, asked = true;
    // One that was told, or nothing where the message is of no battery.
    const auto hears = [&](const Message& m) {
        told.hear(m);
        if (const auto* s = std::get_if<power::Supply>(&m)) asked &= supply, says = *s;
        else if (const auto* b = std::get_if<power::Battery>(&m); b && b->device != 0) {
            const auto of = told.devices.find(b->device);
            asked &= batteries;
            known &= of != told.devices.end() && of->second.kind == Kind::Power && b->taken();
            each[b->device] = *b;
        }
    };
    while (!all || (supply && !says)) {
        const auto m = h.receive();
        if (!m) break;
        if (const auto* b = std::get_if<power::Battery>(&*m)) {
            if (b->device == 0) { once &= !all; all = true; continue; }
            once &= !each.contains(b->device) && !all;
        }
        hears(*m);
    }
    if (!hold(!supply || says, "14.2 it says what the computer runs by")) return r;
    if (!hold(all, "14.3 it says when all batteries were told")) return r;
    hold(known && told.whole(), "14.3 each is of a battery that was told of, and as full as one can be");
    hold(once, "14.3 each is said once to begin with");
    hold(std::ranges::all_of(told.devices, [&](const auto& d) { return d.second.kind != Kind::Power || each.contains(d.first) || !batteries; }), "14.3 of every battery there is, how it is");

    if constexpr (requires { h.change(); }) {
        const auto before = says;
        const auto own = std::ranges::find_if(each, [](const auto& b) { return b.second.feeds; });
        const auto was = own == each.end() ? std::nullopt : std::optional(own->second);
        h.change();
        bool quiet = true, now = !supply, its = !was;
        while (!now || !its) {
            const auto m = h.receive();
            if (!m) break;
            if (const auto* b = std::get_if<power::Battery>(&*m)) {
                quiet &= !each.contains(b->device) || b->other_than(each[b->device]);
                its |= was && b->device == was->device && b->other_than(*was);
            } else if (const auto* s = std::get_if<power::Supply>(&*m)) {
                quiet &= !says || *s != *says;
                now |= before && *s != *before;
            }
            hears(*m);
        }
        hold(now, "14.2 what the computer runs by is said again when it is other");
        hold(its, "14.3 and so is a battery");
        hold(quiet, "14.5 and neither where it is as it was");
        hold(known, "14.3 each is of a battery that was told of, and as full as one can be");
    }
    hold(asked, "14.1 nothing is said of a part that is not stated");
    h.send(power::Supply{Known::yes, Known::no});
    ends<Message>(h, r, "14.1 it is read and not written: what a user says of it ends the conversation");
    return r;
}

}  // namespace openhal::conformance
