// openhal.conformance.machine: what every virtual device must hold (SPEC.md §9.11 to §9.13).
//
// The guest writes anything, anywhere: the check writes a device's registers at random, with a fixed
// seed, over a memory with guards on both sides.
export module openhal.conformance.machine;

import std;
import openhal.conformance;
import openhal.machine;

export namespace openhal::conformance {

// `rounds` random accesses; the same seed gives the same ones.
Report check_device(machine::Device& device, std::uint32_t rounds = 20000, std::uint64_t seed = 20261223);

}  // namespace openhal::conformance

module :private;

namespace openhal::conformance {

namespace {

constexpr std::size_t kGuard = 4096, kGuarded = 1u << 20;

std::uint64_t read_number(machine::Device& device, std::uint64_t offset, std::size_t size) {
    std::array<std::byte, 8> bytes{};
    device.read(offset, std::span(bytes).first(size));
    std::uint64_t value = 0;
    for (std::size_t i = size; i > 0; --i) value = value << 8 | std::to_integer<std::uint64_t>(bytes[i - 1]);
    return value;
}

void write_number(machine::Device& device, std::uint64_t offset, std::size_t size, std::uint64_t value) {
    std::array<std::byte, 8> bytes{};
    for (std::size_t i = 0; i < 8; ++i) bytes[i] = static_cast<std::byte>(value >> (8 * i));
    device.write(offset, std::span(bytes).first(size));
}

}  // namespace

Report check_device(machine::Device& device, std::uint32_t rounds, std::uint64_t seed) {
    Report r;
    const auto hold = [&](bool b, std::string_view what) {
        if (b) ++r.held;
        else r.failed.emplace_back(what);
    };
    const auto description = device.describe();
    hold(!description.name.empty() && !description.hardware_id.empty(), "9.11 a device says what it is");
    hold(description.window >= 0x100 && description.window % 0x1000 == 0, "9.11 its registers fill whole pages");

    std::vector<std::byte> bytes(kGuard + kGuarded + kGuard, std::byte{0xa5});
    const auto guest = std::span(bytes).subspan(kGuard, kGuarded);
    std::ranges::fill(guest, std::byte{0});
    std::atomic<std::uint32_t> status{0};
    std::atomic<std::uint32_t> raised{0};
    device.attach(machine::Memory(guest), machine::Line{&status, [&raised] { ++raised; }});

    if (description.hardware_id == "LNRO0005") {    // virtio-mmio
        hold(read_number(device, 0x000, 4) == 0x74726976, "8.6 virtio-mmio: the magic value");
        hold(read_number(device, 0x004, 4) == 2, "8.6 virtio-mmio: version 2");
        hold(read_number(device, 0x008, 4) != 0, "8.6 virtio-mmio: a device kind");
        write_number(device, 0x014, 4, 1);
        hold((read_number(device, 0x010, 4) & 1) != 0, "8.6 virtio-mmio: offers VERSION_1");
        hold(description.notify == 0x50 && description.interrupt_status == 0x60 && description.interrupt_ack == 0x64,
             "9.11 virtio-mmio: where its notify and interrupt registers are");
    }

    std::mt19937_64 random{seed};
    // `scribble`: whether the guest's memory changes under the device as it is driven.
    const auto drive = [&](std::uint32_t times, bool scribble) {
        for (std::uint32_t round = 0; round < times; ++round) {
            const auto offset = random() % 4 ? (random() % 0x140) & ~std::uint64_t{3} : random() % description.window;
            const std::size_t size = std::size_t{1} << random() % 3;
            // Small numbers, the guest's addresses, and anything.
            const auto value = random() % 3 == 0 ? random() % 16 : random() % 2 ? random() % (kGuarded + 64) : random();
            if (random() % 8 == 0) device.notify();
            else if (random() % 3 == 0) read_number(device, offset, size);
            else write_number(device, offset, size, value);
            if (scribble && random() % 64 == 0) guest[random() % guest.size()] = static_cast<std::byte>(random());
        }
    };
    drive(rounds, true);

    device.detach();
    const std::vector<std::byte> as_it_was(guest.begin(), guest.end());
    const auto raised_then = raised.load();
    status.store(0);
    drive(std::min(rounds, 2000u), false);
    hold(std::ranges::equal(guest, as_it_was) && raised.load() == raised_then && status.load() == 0,
         "9.11 a device that is detached uses neither the memory nor the line");
    const auto untouched = [](std::span<const std::byte> guard) {
        return std::ranges::all_of(guard, [](std::byte b) { return b == std::byte{0xa5}; });
    };
    hold(untouched(std::span(bytes).first(kGuard)) && untouched(std::span(bytes).last(kGuard)),
         "9.12 nothing outside the guest's memory is written");
    return r;
}

}  // namespace openhal::conformance
