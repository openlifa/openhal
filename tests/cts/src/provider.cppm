// openhal.conformance.provider: what every provider must hold, whichever class of devices it has (SPEC.md §3.5 to §3.12).
//
// The harness stands for the user: it makes the memory and carries the messages. A class's own check asks more of it.
export module openhal.conformance.provider;

import std;
import openhal.conformance;
export import openhal.provider;

export namespace openhal::conformance {

template <class H, class Message>
concept ProviderHarness = requires(H& h, const Message& m, std::uint64_t bytes) {
    // New shared memory of so many bytes, zero, which the next `memory` carries; the harness keeps every one mapped.
    { h.memory(bytes) } -> std::same_as<std::span<std::byte>>;
    h.send(m);
    // The provider's next message; nothing when it is gone or has been silent for some seconds.
    { h.receive() } -> std::same_as<std::optional<Message>>;
};

// The provider's first words, where they are what §3.6 asks and it carries the class.
template <class Message, ProviderHarness<Message> H>
std::optional<provider::Hello> meets(H& h, Report& r, std::string_view interface) {
    const auto  first = h.receive();
    const auto* hello = first ? std::get_if<provider::Hello>(&*first) : nullptr;
    if (!r.hold(hello && hello->protocol == provider::kProtocol, "3.6 a provider speaks first, and says what it does")
        || !r.hold(std::ranges::contains(hello->interfaces, interface), "3.6 it names the classes it carries, and their version")
        || !r.hold(!hello->parts.empty(), "3.8 it states the parts it was given and has")
        || !r.hold(std::has_single_bit(hello->memory_unit) && hello->memory_unit >= 4096 && hello->memory_unit <= 1u << 20, "3.9 memory is given in units of a page or some"))
        return std::nullopt;
    return *hello;
}

// Which devices there are, as they are told of: every one by `there` before anything else is said of it.
struct Told {
    std::map<std::uint32_t, Device> devices;
    template <class Message>
    void hear(const Message& message) {
        if (const auto* there = std::get_if<provider::There>(&message)) devices[there->number] = there->device;
        else if (const auto* gone = std::get_if<provider::Gone>(&message)) devices.erase(gone->number);
    }
    // Whether each has a number, an id and a name, and no two of a kind one id.
    bool whole() const {
        std::set<std::pair<Kind, std::string>> ids;
        return std::ranges::all_of(devices, [&](const auto& d) {
            return d.first != 0 && !d.second.id.empty() && !d.second.name.empty() && ids.emplace(d.second.kind, d.second.id).second;
        });
    }
};

// After what does not fit was said: the conversation ends, with its reason, and nothing follows.
template <class Message, ProviderHarness<Message> H>
void ends(H& h, Report& r, std::string_view what) {
    bool ended = false;
    while (auto m = h.receive())
        if (const auto* e = std::get_if<provider::Ended>(&*m)) {
            ended = !e->reason.empty();
            break;
        }
    r.hold(ended && !h.receive(), what);
}

// A conversation of its own.
template <class Message, ProviderHarness<Message> H>
Report check_provider(H& h, std::string_view interface) {
    Report r;
    const auto hello = meets<Message>(h, r, interface);
    if (!hello) return r;
    for (const std::uint32_t number : {7u, 8u}) {
        if (!r.hold(h.memory(hello->memory_unit).size() == hello->memory_unit, "the harness makes the memory")) return r;
        h.send(provider::Memory{number, hello->memory_unit});
    }
    h.send(provider::Forget{7});
    if (!r.hold(h.memory(hello->memory_unit).size() == hello->memory_unit, "the harness makes the memory")) return r;
    h.send(provider::Memory{7, hello->memory_unit});    // its number is free again
    h.send(provider::Forget{9});
    ends<Message>(h, r, "3.12 what names no memory ends the conversation, with its reason");
    return r;
}

}  // namespace openhal::conformance
