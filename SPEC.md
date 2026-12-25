# openhal Specification, version 0.6 (parts two and three: draft)

## 1. Scope

openhal describes devices: which GPUs, displays, audio endpoints and input
devices a machine has, and what each can do. It is the hardware's view: a
program asks *which* device, and several are there at once. Version 0.1
defines enumeration; 0.2 adds audio streams; 0.3 makes displays, input and
clipboards devices on a bus -- a window, a virtual display and a physical one
alike (§6). 0.4 adds part two (§8, §9, draft): the profile of a machine a guest
kernel boots on, and the interface a hypervisor back end implements. 0.5 states the
two views the parts are (§1.1) and adds part three (§10 to §12, draft): terminals
and GPUs as devices, and giving a device to a program or an environment. 0.6
rewrites part two: boot conventions as a table, ACPI and device trees, virtio-fs,
the first processor's initial state, the execution context over a connection, and
virtual devices; and settles how a GPU is used across a boundary (§11).

### 1.1 Two views

openhal is written from two sides of one device, and the parts follow them.

| View | Who uses the device | How | Part |
|---|---|---|---|
| **HAL** | a program, in user space: a desktop, a player, a terminal emulator, an ok image | a versioned interface on the bus (`device/<kind>/<n>`), served by a provider; the program loads no driver | one, three |
| **kernel** | a kernel: a guest's, or the one an environment's programs reach directly | a device of a machine (virtio, part two), or a device node an environment is given | two, three (§12) |

The HAL view is the position a hardware abstraction layer has above a kernel in
a phone's system: the program speaks a stable interface and the provider speaks
the driver. One kind of device has a shape in each view:

| Kind | HAL view | Kernel view |
|---|---|---|
| display, input | `openhal.display`, `openhal.input` (§6) | virtio-gpu's scanout, virtio-input |
| audio | `openhal.audio` (§5) | virtio-snd |
| terminal | `openhal.terminal` (§10) | the machine's console (virtio-console, §8.5) |
| gpu | `openhal.gpu` (§11) | virtio-gpu with a 3D context (§8.6); a device node given to an environment (§12) |

A program written against openkal (the kernel ABI: streams, files, processes and
sessions, a terminal's mode) reaches devices through the HAL view; openkal does
not name a device.

## 2. Form of the contract

2.1 Several implementations live in one program -- one per platform, a fake in
a test, a remote machine's -- so the contract is a C++ concept, `openhal::Source`.

2.2 The specification holds the declarations and the conformance check. It
holds no implementation and depends on nothing but the standard library.

## 3. Enumeration

3.1 A source lists the devices of one kind: `gpu`, `display`, `audio-output`,
`audio-input`, `input`, `terminal` (0.5).

3.2 It answers with the devices (possibly none), or with *could not read* and
its reason. A failure to read is never an empty list.

3.3 A device has a kind, an id, a name for a person, a vendor (possibly
empty) and traits: what it can do, as named values.

3.4 Traits this version names: `resolution` (`<w>x<h>`, a display), `builtin`
(`1`, a display or audio endpoint inside the machine), `driver` (a GPU's
driver interface: `drm`, `nvidia`, `dxg`, `metal`, `dxgi`), `default` (`1`,
the system's default audio endpoint). 0.5: `terminal-kind` (`console`, `virtual`,
`remote`; a terminal); `driver-version` (a GPU's kernel driver version, which a
user-space driver given with it must match, §12.4); `api` (a GPU's interfaces,
comma-separated: `vulkan`, `gl`, `metal`, `d3d12`).

## 4. Conformance

`openhal::conformance::check(source)` compiles only for a type that satisfies
the concept, and when run, holds that:

4.1 the source names itself;

4.2 a kind it cannot read comes with a reason;

4.3 it lists only devices of the kind asked;

4.4 every device has an id and a name;

4.5 ids are unique within a kind;

4.6 the same devices listed twice have the same ids.

## 5. Audio (0.2)

5.1 A stream carries sound one way between a program and an endpoint: out to
an `audio-output`, in from an `audio-input`, the default one unless named.

5.2 Its samples are signed 16-bit little-endian, the channels interleaved, at
the stream's rate; a message holds whole frames.

5.3 A stream is opened (its number, direction, format, endpoint), carries
samples, may be given a volume (0 to 1, muted or not), and is closed. The
side that cannot open it, or ends it, says so with its reason.

5.4 The values cross a boundary as messages: a kind, a length (4 bytes, big
endian), a payload (`openhal.audio`); a side skips a kind it does not know.
What plays or records them -- a host's audio system, a system's sound server
-- is the implementation's.

## 6. Displays, input and clipboards on a bus (0.3)

6.1 A display is a device a desktop draws on: a machine's monitor
(`physical`), a window that shows a desktop (`window`), memory that keeps the
picture and is seen by nobody (`virtual`), another machine's display
(`remote`). A desktop does not care which.

6.2 On openbus a display is a stream endpoint at `device/display/<n>`
(interface `openhal.display@0.3`), its properties `display-kind`, `mode`
(`<w>x<h>@<scale>`, §6.4), `refresh` (frames a second), `input` (`1`: it gives
input), `system` (the system it shows, when it shows one) and `name`.
Opening it is attaching to it; the stream carries opensal.wire both ways --
frames to it, input and events from it -- and the opening's body names the
role asked (§6.3). Closing it is detaching; arriving and leaving is said on
the bus as offers and withdrawals (hotplug).

6.3 A role is `primary` (the desktop takes its size and density), `mirror <n>`
(it shows display `n`'s picture at its own size), or `extend <n>
<left|right|above|below>` (another output, beside display `n`).

6.4 A mode is `<width>x<height>@<scale>` in device pixels and device pixels a
logical pixel (`1920x1080@1.25`); `<width>x<height>` is scale 1.

6.5 Beside it, `device/display/<n>/control` (interface
`openhal.display-control@0.3`) answers one JSON request: `{"op": "describe"}`
(its kind, mode, role, frames shown, when it last showed one); `{"op":
"capture"}` (the picture as PNG, codec raw); `{"op": "record", "frames": N}`
(the next N frames as PNG, one reply each, their times in a header line);
`{"op": "mode", "mode": "<w>x<h>@<scale>"}` (a virtual display's own size);
`{"op": "input", "events": [...]}` (§6.6, a display that gives input).

6.6 Input is a device too, `device/input/<n>` (interface `openhal.input@0.3`):
pointers, keys, text and wheels as steps -- `{"move": [x, y]}`, `{"button":
"left|middle|right", "down": true|false}`, `{"click": [x, y], "button": B,
"count": N}`, `{"wheel": [dx, dy]}`, `{"key": "<chord>"}` (`Super+s`,
`Ctrl+Shift+v`, `Return`), `{"keydown": K}`, `{"keyup": K}`, `{"text": "..."}`
(typed as a window types it: a keyboard's characters as its keys, Shift
around a shifted one, the rest as an input method's text), in logical pixels
of the display they go to. A virtual display's input is
this; a person's and an agent's input reach a desktop the same way.

6.7 A clipboard is a service of its region (luban.clipboard@1, Luban OS
design 2026-10-24 §8): read, write, changed. openhal names it; a platform's
clipboard is one implementation, a desktop's another.

## 7. Matters this version does not settle

Device events of devices that are not on a bus, and any other operation on a
device than those stated. Giving a device to a program or an environment is part
three (0.5, §12).

# Part two: machines (0.6, draft)

Part one describes the devices a machine has. Part two describes a machine
itself: what a guest kernel finds when it boots on one (§8, the machine
profile), and the interface the processors are given through, so that one
portable implementation of everything else runs on every host (§9, the
execution context). Its C++ modules are `openhal.cpu`, `openhal.device` and
their conformance, `openhal.conformance.cpu` and
`openhal.conformance.device`. Each clause names its conformance case in
brackets.

Three parties make a machine. A **processors' provider** holds the host's
virtualisation interface and nothing else. The **machine** holds the guest's
memory, places the kernel and answers the devices. A **device** is what the
guest drives.

## 8. The machine profile

8.1 **Processors and memory.** A machine gives the guest one or more processors
and memory, a multiple of 64 KiB, whose amount is chosen by whoever starts it.
The guest reads both from the boot information. Memory begins at address zero,
and on x86_64 and arm64 what does not fit below 3 GiB continues at 4 GiB.
[MACHINE-PROFILE-BOOT]

8.2 **Boot.** The kernel is placed into memory and started directly, with no
firmware and no disk image. How is a **boot convention**, a row of this table;
rows are added as machines learn them, and a machine refuses, before anything
starts, a kernel whose convention it does not have. [MACHINE-PROFILE-BOOT]

| Convention | Recognised by | First processor starts | Told about the machine by |
|---|---|---|---|
| `linux-x86_64` | `HdrS` at 0x202, a 64-bit entry | long mode, paging that maps the first 4 GiB to itself, at the load address plus 0x200, `rsi` = the zero page | the zero page (command line, e820 map, initial files, ACPI's root pointer) and ACPI |
| `multiboot` | a multiboot 1 header with load addresses in the first 8 KiB | 32-bit protected mode, paging off, at the header's entry, `eax` = 0x2badb002, `ebx` = the information structure | the multiboot information (memory sizes, command line) |
| `linux-arm64` | the arm64 image header (`ARM\x64` at 56) | EL1, MMU off, interrupts masked, at the image's first byte, `x0` = the device tree's address | a flattened device tree (command line, initial files, memory, processors, devices) |

A `linux-arm64` image is placed at a multiple of 2 MiB plus its `text_offset`.
One whose `image_size` is 0 (Linux before 3.17) is refused, and so is a
compressed image.

8.3 **The description of the machine.** A kernel finds processors, the
interrupt controller and every device in the architecture's own description:
**ACPI on x86_64** (hardware-reduced: an RSDP, XSDT, FADT, MADT and DSDT), **a
device tree on arm64**. Nothing is found by a command line. A `virtio,mmio`
device is `LNRO0005` in the DSDT, with its window and its edge-triggered
interrupt. On arm64 the device tree names memory, the processors
(`enable-method` `psci`), `arm,psci-1.0` by `hvc`, `arm,armv8-timer`,
`arm,gic-v3`, each `virtio,mmio` with its edge-triggered shared interrupt, and
the machine's registers (§8.5). [MACHINE-PROFILE-BOOT]

8.4 **Interrupts and timers.** The architecture's standard interrupt
controller and timer, provided by the processors' provider; the guest needs no
driver written for this machine. What is where on x86_64:

- a local APIC for each processor, at 0xfee00000;
- an I/O APIC at 0xfec00000 with 24 lines, line n its pin n, which a device's
  interrupt raises;
- an 8254 at ports 0x40 to 0x43, whose channel 0 raises line 0 and whose
  channel 2 has its gate and its output in port 0x61, by which a kernel
  calibrates its clock;
- the pair of 8259's ports, at which a kernel masks them; no interrupt is
  promised through them;
- a PC's clock at ports 0x70 and 0x71: the date in UTC, BCD, 24 hours, the
  century in register 0x32, read only, with no alarm and no interrupt; the DSDT
  names it `PNP0B00` with its ports, and the FADT does not say there is none.
  Without it a kernel has the date from one hypervisor's own clock alone.

A device's interrupt line is 9 or above on x86_64: a kernel without PNP takes
line 8 for that clock and shares it with nothing.

What is where on arm64:

- a GICv3 whose distributor is at 0xff000000 and whose redistributors are from
  0xfd000000, 128 KiB for each processor, at most 128 processors;
- line n is shared peripheral interrupt n (interrupt 32 + n), n below 64; a
  device raises it as an edge;
- the architected timer, whose virtual timer is interrupt 27;
- PSCI 1.0 or later by `hvc`: it starts the other processors (CPU_ON), powers
  the machine off (SYSTEM_OFF) and resets it (SYSTEM_RESET), which the provider
  says as `ended`;
- processor n's affinity (MPIDR_EL1) is Aff1 = n / 16, Aff0 = n % 16.

[MACHINE-PROFILE-BOOT]

8.5 **Required devices**, each driven as virtio over mmio: a console; a random
source; the root, read-only, and one writable directory, both shared as
virtio-fs (§8.7); a control channel, a byte stream (a virtio console port named
`org.openhal.control`). On x86_64 there is also a
serial port at I/O port 0x3f8 (a 16550's transmit and receive registers, with no
interrupt). It is for early output, one byte at a time: what a kernel says before
it has drivers. A machine gives a virtio console for everything after.
On arm64 the machine's own registers are in memory, each in a page of its own:
the serial port (a 16550's registers a byte apart, `ns16550a`, no interrupt) at
0xd0100000, `pvpanic` (`qemu,pvpanic-mmio`) at 0xd0101000 and a clock (an ARM
PL031, `arm,pl031`: seconds since 1970 in UTC, read only, no interrupt) at
0xd0102000. The virtio devices are at 0xd0000000 + n * 0x1000, at most 64.
[MACHINE-PROFILE-DEVICES]

8.6 **Optional devices:** network (§9.16), block (§9.15), input (§9.17), display
(§9.18), sound (§9.19), graphics card (§9.20: virtio-gpu with 3D contexts, whose
programs' commands are Venus', which §11 carries in the HAL view). Each is a named
capability.

8.7 **Sharing directories** uses virtio-fs, which every Linux kernel built for
a machine has; a share's tag is at most 36 bytes. Its requests are FUSE's,
answered by a file service (§9.14). A share that does not change while the
machine runs may be said so, and the guest then keeps what it read. The service
opens every name relative to the directory it was given, so a name the guest
sends cannot leave it (opensubos 15.8). [MACHINE-PATH-CONFINED]

8.8 **Ending.** How a machine ended is one of: **powered off** (ACPI's sleep
control register), **reboot** (ACPI's reset register, or the keyboard
controller's reset at port 0x64), **crashed** (a fault the processor cannot
take further, or the guest saying that its kernel panicked through `pvpanic`),
**stopped** (by the host side), **fault** (the machine or its provider failed).
[MACHINE-FAILURE-CODES]

**Powering off** on x86_64 is one register for every kernel: ACPI's sleep control
register (hardware-reduced) is the byte at I/O port 0x605, and S5 is sleep type
0. A kernel that reads the tables writes 0x20 there; the port is fixed, so that a
kernel that reads no ACPI writes the same byte. A write of several bytes to the
ports puts each at the port after the one before, so the word 0x2000 written to
port 0x604 powers off too.

On arm64 a kernel powers off and reboots by PSCI (§8.4).

**A panic** is told apart from a reboot only by a kernel that says it, through
`pvpanic` (`QEMU0001`: the port 0x505 on x86_64, a memory register on arm64).
A kernel that wants it told apart drives that device; Linux does with
`CONFIG_PVPANIC=y` and `CONFIG_PVPANIC_MMIO=y`, on both architectures.

8.9 **Not specified:** how a device is implemented on the host side, which
hypervisor is used, which kernel runs in the guest.

Devices are driven as virtio rather than by a protocol of this specification's
own because every kernel has the drivers, and another implementation that
stands on this profile later writes them once.

## 9. The execution context

9.1 **Verbs.** A provider has these; the hypervisor interfaces of Linux, macOS
and Windows each map onto them. [EXEC-CONTEXT-CAPS]

| Verb | What it does |
|---|---|
| create | a machine: processors, memory, the first processor's initial state |
| notify | a guest's write to an address becomes an event; the guest does not wait |
| interrupt | an event becomes an interrupt on a line |
| register | a 32-bit register is answered from shared memory: read, or cleared by writing ones |
| run | start, or go on after a pause |
| pause, stop | no processor runs guest code when the answer comes |
| access | every other access to an address or a port that is not memory: what, where, and the value; the processor waits for the answer |
| ended | the machine ended (§8.8), with the reason |

9.2 **The first processor's initial state** is a mode, an instruction pointer,
a stack pointer, two arguments, and in long mode a page table and a descriptor
table. The other processors wait until the guest starts them, the
architecture's way (on x86_64 an INIT and a start-up through the local APIC, on
arm64 PSCI's CPU_ON), and each knows its number, from 0 in the order of
creation (on x86_64 the local APIC's, which CPUID tells; on arm64 its affinity,
§8.4). [EXEC-CONTEXT-CAPS]

| Mode | Instruction, stack | Argument 0, 1 | Segments |
|---|---|---|---|
| `x86_64-long` | `rip`, `rsp` | `rsi`, `rdi` | 64-bit code, flat data; `cr3` and the GDT are given |
| `x86-protected` | `eip`, `esp` | `eax`, `ebx` | flat 32-bit, paging off |
| `arm64-el1` | `pc`, `sp` (SP_EL1) | `x0`, `x1` | MMU off, interrupts masked |

| Clause | Text | Case |
|---|---|---|
| 9.3 | Only integers, byte strings and handles cross the interface; no type of the host system appears on it | `EXEC-CONTEXT-CAPS` |
| 9.4 | A provider says first what it can give (backend, processor and memory limits, modes, whether the guest runs on the hardware); what it cannot do is refused at `create`, naming every reason, never midway through a run | `EXEC-CONTEXT-CAPS` |
| 9.5 | `pause` and `stop` reach a processor that is running guest code and one that is waiting for an interrupt | `EXEC-CONTEXT-CAPS` |
| 9.6 | Apart from 8.4's interrupt controller and timer, a provider does not interpret devices: an access that is not memory, a notify or a shared register comes back as `access` | `EXEC-CONTEXT-CAPS` |
| 9.7 | Emulation is a provider that says it is not `hardware`; it passes the same cases | `EXEC-CONTEXT-CAPS` |

9.8 **Providers are rows of a table** (`kvm`, `hvf`, `whp`, and emulation).
Which row is a host's default is decided by its conformance and performance on
that host, not by this specification.

### Over a connection

9.9 A provider is a program of its own, and the machine speaks to it over one
message connection (openkal.conn, with handles). One provider holds one
machine. Two things do not cross the connection while the machine runs, so
that neither side waits for the other: a guest's write to a notify address is
an event the device side reads, and a device's interrupt is an event the
provider turns into the interrupt. The interrupt's status and acknowledge
registers are 32-bit words in memory both share, which the provider reads and
clears itself. `access` crosses the connection, and in a machine of §8 does so
only while the guest sets its devices up, and for the serial port and ending.
A provider that can give no machine where it runs says `refused` in place of
`hello`, and ends. `hello` says how often a second the guest's time stamp
counter counts, where the provider knows it, and 0 where it does not or where a
guest reads it from its own registers (arm64's `CNTFRQ_EL0`). A guest that
cannot measure it, because a read of a timer chip leaves the guest and takes
too long, is told it by whoever starts it. [EXEC-CONTEXT-CAPS]

9.10 **Memory** is one file with no name, made by the machine and given with
`create`: the guest's memory (the part below 3 GiB, then the rest), followed
by 64 KiB of registers the guest does not see. The `offset` of `register`
counts from the start of those registers. `place` adds the memory of another file
at an address that is none of the guest's memory yet, and `withdraw` takes it away
again, both while the machine runs as well: what a device of the machine shows it,
such as the memory of a graphics card (§11.9). **Events** are made by the provider
and travel with its answers: a stream the machine reads eight bytes from
(notify), or writes eight bytes to (interrupt). A receiver reads however many
signals had gathered as one. [EXEC-CONTEXT-CAPS]

**Messages.** One message of the connection is a 32-bit number and then the
fields, little-endian, in the order given; a string or a list is a 32-bit count
and then its elements; an enumeration is 32 bits, a truth 8. A message is at
most 4096 bytes. A receiver ends the conversation at a message it cannot read.

| No. | Message | From | Fields | Answered by |
|---|---|---|---|---|
| 1 | hello | provider, first and unasked | protocol u32 (1), backend string, processors u32, memory u64, modes list, hardware, counter frequency u64 (in hertz) | — |
| 2 | create (+ memory file) | machine | processors u32, memory u64, mode, instruction, stack, argument0, argument1, page table, descriptor table u64, descriptor limit u32 | created (3) or refused (4) |
| 3 | created | provider | — | — |
| 4 | refused | provider | reasons list of strings | — |
| 5 | notify | machine | address u64, size u32 | event (8) or refused |
| 6 | interrupt | machine | line u32 | event or refused |
| 7 | register | machine | address u64, kind (1 read, 2 write ones to clear), offset u32 | done (9) or refused |
| 8 | event (+ stream) | provider | — | — |
| 9 | done | provider | — | — |
| 10 | run | machine | — | — |
| 11 | pause | machine | — | paused (12) |
| 12 | paused | provider | — | — |
| 13 | stop | machine | — | ended (16), stopped |
| 14 | access | provider | processor u32, space (1 memory, 2 port), address u64, size u32, write, value u64 | answer (15) |
| 15 | answer | machine | processor u32, value u64 | — |
| 16 | ended | provider | how (1 powered off, 2 reboot, 3 crashed, 4 stopped, 5 fault), reason string | — |
| 17 | place (+ memory file) | machine | address u64, bytes u64 | done or refused |
| 18 | withdraw | machine | address u64 | done or refused |

A provider answers in the order it was asked, and may send `access` and `ended`
at any time after `run`. Each processor has at most one access unanswered.
While a machine is paused, accesses made before the pause may still be
answered. No `access` follows `ended`. An `answer` that no access waits for is
a fault of the conversation, which ends the machine: kept, it would answer the
processor's next access.

### A virtual device

9.11 A device says what it is (a name, ACPI's hardware id, the size of its
register window, and where in it the notify, interrupt status and acknowledge
registers are), is given the guest's memory and its interrupt line once, before
the machine starts, and then answers reads and writes of its registers and is
told of notifications. All of them come from one thread at a time; the device
may raise its line from any context. One that places memory beside the guest's says
how many bytes of addresses it needs, and is given them before the machine starts
with a way to place and to withdraw (§9.10). Before the guest's memory goes it is
detached, and from then on uses neither the memory nor the line nor the addresses.
[MACHINE-DEVICE]

9.12 **What the guest writes is untrusted.** A device checks every address,
length, index and chain against the guest's memory before using it, bounds
every walk, and on a queue it cannot follow sets `DEVICE_NEEDS_RESET` and
serves it no more. No sequence of register writes and memory contents makes it
reach outside the guest's memory, fail, or work without end. [MACHINE-DEVICE]

9.13 A device that interrupts sets bits of its status word, in shared memory,
and raises the line; the guest clears them by the acknowledge register.
[MACHINE-DEVICE]

9.14 **A shared directory** is a virtio-fs device over a file service:

```cpp
std::size_t answer(std::span<const std::span<const std::byte>> request,
                   std::span<const std::span<std::byte>> reply);
```

The bytes are FUSE's. It returns the reply's length, zero for a request with
none, and may be called from several threads. A file service knows no machine,
and the device knows no file. [MACHINE-PATH-CONFINED]

The device does not call the service where it takes a request. It **submits** the
request with room for the reply and is told of the completion, from any context,
the submission's own included; whoever runs the machine calls the service on
contexts of its own, so that a slow request holds back neither the other devices
nor the machine. What is submitted is the device's own copy: a service never
touches the guest's memory. A device that was reset or detached meanwhile, or whose
queue the guest took down, writes nothing of the reply. [MACHINE-DEVICE]

9.15 **A block device** (virtio-blk) is a disk of a size in sectors of 512
bytes, read-only where it is so given. The guest reads, writes, flushes,
discards and writes zeroes, and reads a name of at most 20 bytes. What reaches
beyond the end, is not whole sectors or writes a read-only disk is answered as
an I/O error, and reaches no disk. The device asks its disk as §9.14 does its
file service, submitted and answered from any context:

```cpp
struct Transfer { Kind kind;  /* read, write, flush, discard */
                  std::uint64_t offset, length; std::span<std::byte> data; };
void move(const Transfer&, std::function<void(bool done)> moved);
```

The bytes are the device's own. Writing zeroes is a write of zeroes; a discard
says only that the content is no longer needed. A flush keeps what was answered
before it was submitted. [MACHINE-DEVICE]

9.16 **A network device** (virtio-net) has one pair of queues, a MAC address
and an MTU, and offers no offload. A frame the guest sends is given to the
function its owner gives, whole, without virtio's header and as a copy of the
device's own; one shorter than an Ethernet header or longer than the MTU with
its header is dropped. A frame for the guest is given by a call that says
whether the guest had room for it, and its owner is told when a guest that had
none gives some. Neither call waits. [MACHINE-DEVICE]

9.17 **An input device** (virtio-input) is a keyboard, an absolute pointer or a
touch screen, and says which in its configuration space: a name, the events it
can give and the range of each absolute axis. Its events are those of Linux's
input layer. A keyboard gives keys, and the guest repeats one that is held. A
pointer gives a position on two axes from 0 to 32767, three buttons and two more,
and wheels. A touch screen gives contacts in ten slots, each with a position on
the same axes. Its owner gives the events of one report by a call that gives all
of them or none, and ends the report itself; the call says when the guest had no
room for the report, and the owner is told when it has. A report longer than the
guest can ever hold is dropped. Neither waits. What the
guest says to the device, the lights of a keyboard, is taken and dropped.
[MACHINE-DEVICE]

9.18 **A display device** (virtio-gpu, two dimensions) has one screen of a size
its owner gives and may change; the guest is told of a change and asks the size
again, by the display's information and its EDID. The guest keeps pictures, fills
them from its memory, names one as the screen's and says which part of it is to
be shown. Its owner is given the screen, rows of pixels of four bytes, blue
first, and the rectangle that changed; where nothing is shown, a picture of no
size. The pointer the guest draws is given apart from the screen: a picture, its
hot spot and where that is. The device holds no more for a guest than it bounds,
and answers with an error what names no picture, reaches outside one or is more
than it holds. [MACHINE-DEVICE]

9.19 **A sound device** (virtio-snd) has one output and one input, each of
openhal.audio's samples (§5.2): 48000 frames a second of two channels. The
guest's buffers are held until the owner takes their frames to be played, or
fills them with frames recorded, and are then given back: the guest keeps time by
that, so the owner takes and gives at the rate of its clock. Neither call waits.
An owner that asks for more than the guest has queued is given less, and frames
recorded for a guest that is not recording are dropped. The owner is told when a
stream starts and stops. [MACHINE-DEVICE]

9.20 **A graphics card** (virtio-gpu with 3D contexts, and no screen) carries the
commands of the guest's programs to providers of §11: a guest's program has a context,
and a context a conversation of its own, which ends with it. The capability set is
`venus`, filled in from what a provider's `hello` says; an extension that hands out
files or handles of the system's is left out, since a guest could do nothing with
them. A resource is memory by its number: what the guest makes of no object is a file
of the machine's, given with `memory` to the context that makes it and to every one it
is attached to, and what it makes of an object the context's provider is asked to
`lend`. The device answers when that provider has it: a program names memory in a
ring, which has no order with the conversation. What a guest maps is
placed at the device's addresses, as ordinary memory. The guest's commands are carried
out in their order; one that asks for a fence is answered when the fence of its
timeline is signalled, and holds back no other. A context whose provider has gone
answers with an error, and so does what names nothing, reaches outside the addresses
or is more than the device holds. [MACHINE-DEVICE]

# Part three: devices given (0.5, 0.6, draft)

Parts one and two say which devices there are and what a machine gives a kernel.
Part three says how a device reaches whoever uses it: a terminal a program runs
on (§10), a GPU a program draws with across a boundary (§11), and a device given
to a program or to an environment (§12). Design:
`.agents/docs/2026-12-11-openkal-layered-architecture-design.md` §4.2 (D28, D30).

## 10. Terminals

10.1 A terminal is a device a program reads what is typed from and writes text to,
of the kind `terminal`: a machine's console (`console`), one a provider makes for a
program and relays (`virtual`, a pseudo-terminal), another machine's (`remote`).
The program on it does not care which.

10.2 On the bus a terminal is a stream endpoint at `device/terminal/<n>`
(interface `openhal.terminal@0.5`), carrying bytes both ways: what the program
writes, out; what is typed, in. Where the system draws the program's screen itself
and gives that drawing (a pseudo console), the drawing is what is written: it holds
the program's text, not byte for byte as the program wrote it, and may draw again
what it has drawn.

10.3 Beside it, `device/terminal/<n>/control` answers one JSON request:
`{"op": "open", "cols": C, "rows": R}` (a provider of virtual terminals makes one
and answers its number); `{"op": "resize", "cols": C, "rows": R}`;
`{"op": "start", "argv": [...], "env": {...}, "cwd": "..."}` (a program started on
the terminal: it is the program's controlling terminal and its three streams);
`{"op": "describe"}`; `{"op": "close"}`. A program's end is an event on the
control stream, with its status. [TERMINAL-START]

10.4 **Starting a program on a terminal is the provider's operation**, not one of
openkal's: on one system a pseudo console is attached when a program is started and
is not a stream that can be handed over afterwards, so only whoever starts the
program can put it on the terminal. openkal gives the provider what it needs of the
kernel: a session of its own and the terminal's foreground (openkal 0.26.3, clauses
7.20 and 7.21).

10.5 A machine's console in the kernel view (§8.5) is offered in the HAL view as a
`console` terminal by whoever runs the machine.

10.6 **Left and joined again.** A virtual terminal outlives whoever looks at it:
leaving does not end its program. Whoever joins again is first given what was
written last (at least 64 KiB, as the bytes that were written; one that draws them
starts from a cleared screen) and then what is written, and is told of a program
that has ended. What is kept for this holds no question to a terminal (for its
status, attributes, version, modes, window, colours, clipboard or graphics), which
whoever is given it would answer into the program's input; what is written while a
looker is there reaches it as it was written. Before what is kept, the looker is
given what holds where it begins and was set by what is no longer kept: the private
modes (the alternate screen last), the keypad's mode, the keyboard protocol's
flags, the scroll region, the character attributes, the cursor's shape and the
title. A terminal runs one program at a time, and `close` releases it, ending a
program that runs on it. [TERMINAL-JOIN]

10.7 **A program of its own.** A virtual terminal may be provided by a program that
is told the bus, the path it offers at, its size and the program on it. It offers
that one terminal (§10.2, §10.3), starts the program at once with the environment
it has itself, and says when both endpoints are offered and the program runs; `open`
and `start` are refused, the program was given. `describe` answers `kind`, `cols`,
`rows`, `running` and, once the program ended, `ended` (`status`, `signalled`).
The end is an event published at the control's path and kept there for a later
subscriber: `{"event": "ended", "status": N, "signalled": B}`, `status` the signal's
number where one ended the program. A system without signals says 2 for an end by the
terminal's interrupt, 1 for one by its closing and 9 for one that had to be ended.
A looker's stream ends after the last of the output, which the event may precede. The provider ends when the program has ended and
whoever looks has been told, or a few seconds later when nobody looks, and its
status is the program's. It outlives a router that ends: it connects and offers
again, and the program notices nothing. A looker that does not keep up holds back
neither the program nor another: past a bound its stream ends, and it may join again
(§10.6). [TERMINAL-PROGRAM]

## 11. GPUs across a boundary

11.1 A program that has the GPU's driver (a native program of the system) uses
the GPU through it; openhal does not stand between them. A program that cannot
load the driver -- an ok image, which imports no library of the system (openkal
clause 12), a guest kernel's programs -- uses a GPU across a boundary.

11.2 In the HAL view the system's GPUs are the endpoint `device/gpu` (interface
`openhal.gpu@0.6`). A provider is a program of its own that holds the system's
driver and speaks to one user over one message connection (openkal.conn, with
handles); a user is one program, and whatever it made in the driver goes when the
connection does. Which GPUs there are is what the commands answer: a provider
shows those its user was granted (§12), and what the grant leaves out is not there.
A user starts its provider with one end of the connection as the provider's input.
One that may not is given a name at which whoever granted the GPU listens, and has
a provider serve each connection made there. The variable `OPENHAL_GPU` says which:
the path of the provider, or `local:` and the path of the name. [GPU-CONNECTION]

11.3 The provider speaks first. `hello` names the format of the commands it takes,
that format's version, the version of Khronos' registry it knows, and the
extensions of it. Every provider takes `venus`: Vulkan's commands as
`VK_EXT_command_serialization` and `VK_MESA_venus_protocol` write them, which a
virtio-gpu with a 3D context carries in the kernel view (§8.6). openhal states
none of them. A provider that can serve nobody where it runs says `refused` in
place of `hello`, and ends. [GPU-PROTOCOL]

11.4 **Memory.** What both sides map is a file with no name, made by the user, a
multiple of `memory_unit` long, and given with `memory` under a number of the
user's choosing. Commands name it by that number, in the place of the format's
resources. A device's memory that a program maps is such a file too, which the
provider has the driver take as its own (Vulkan's `VK_EXT_external_memory_host`):
nothing is copied, and mapping asks nobody. The memory types a provider shows as
visible to the host are therefore those whose memory can be given to the driver,
and no others. A command that names a number nothing was given for, or memory the
provider could not map, fails as the format has it fail. `forget` ends a number:
the provider lets the memory go when no command and no object of the driver uses
it any more. A user that cannot say beforehand where such memory lies, because it
carries the commands of another (§11.9), lets `vkAllocateMemory` go without a file:
memory of a type visible to the host the provider then makes itself, and `lend` asks
for the file of an object under a number, which is the file's from then on.
[GPU-MEMORY]

11.5 **Rings.** The commands of a program lie in rings, each in shared memory,
with one writer and one reader; making one, where its words are, waking its reader
and the order between a ring, another ring and the connection are the format's
(`vkCreateRingMESA` and those that go with it). A ring's commands are carried out
in their order, and one that waits holds back no other ring. An answer is written
to memory the ring's writer names; a command that fails and was asked for no
answer ends the conversation (§11.7), since whoever waits for it later would wait
for ever. A provider that finds nothing in a ring says so in the ring's status
before it sleeps, and the writer wakes it with a message; while both are busy no
message crosses. A provider that was woken looks for as long again as the ring's
maker said (`idleTimeout`) before it sleeps: a writer may wake it once in that time.
The connection's wait for a ring (`vkWaitRingSeqnoMESA`) wakes it too. What cannot
lie in a ring, because there is none yet or because it is to wake one, goes as
`commands`. [GPU-RING]

11.6 **Waiting.** `tell` asks to be told when a ring's head has come to a
position, and `reached` says that it has, once for each `tell`: whoever is told
finds the head there. A user may read the head instead for as long as it sees fit.
What waits in the driver, for a fence or for a queue, is a command like any other:
a program whose threads wait gives each a ring of its own. A `fence` asks the same of
a timeline: 0 is the connection, whose `commands` before it have then been carried
out, and any other is the queue that was bound to that number as the format has it
(`VkDeviceQueueTimelineInfoMESA`), which has then done what it was given. `signalled`
says so once for each `fence`, those of one timeline in their order, and holds back
nothing else. While the connection's commands wait, for a ring as a ring may wait for
another, a user that goes is noticed all the same. [GPU-RING]

11.7 **What the user writes is untrusted.** A provider takes a command out of
shared memory before it looks at it, checks every length, count and number in it,
and that a number names an object of the kind the command means. What is no
command of the format ends the conversation: the provider says `ended` with the
reason, carries out nothing more, and closes the connection. A user whose provider
has gone has lost its devices (`VK_ERROR_DEVICE_LOST`) and waits for nothing more.
[GPU-UNTRUSTED]

**Messages** are written as those of §9.9. A message is at most 4096 bytes, and a
receiver ends the conversation at one it cannot read.

| No. | Message | From | Fields | Answered by |
|---|---|---|---|---|
| 1 | hello | provider, first and unasked | protocol u32 (1), commands string, format u32, registry u32 (`VK_HEADER_VERSION_COMPLETE`), extensions list of u32 (their numbers, ascending), memory unit u64 | — |
| 2 | refused | provider, in the place of hello | reasons list of strings | — |
| 3 | memory (+ memory file) | user | id u32 (not 0), bytes u64 | — |
| 4 | forget | user | id u32 | — |
| 5 | commands | user | bytes list of u8 | — |
| 6 | tell | user | ring u64, position u32 | reached (7) |
| 7 | reached | provider | ring u64, position u32 | — |
| 8 | ended | provider | reason string | — |
| 9 | lend | user | object u64, id u32 (not 0) | lent (10) or kept (11) |
| 10 | lent (+ memory file) | provider | id u32, bytes u64 | — |
| 11 | kept | provider | id u32, reason string | — |
| 12 | fence | user | timeline u32, number u64 | signalled (13) |
| 13 | signalled | provider | timeline u32, number u64 | — |

11.8 What the program draws reaches a person through a display (§6): the program
gives it frames in shared memory, or the renderer presents to it where both are on
one machine. The second is not settled in 0.6.

11.9 A machine's virtio-gpu with a 3D context (§8.6) is served by the same provider,
one for each context the guest makes: whoever runs the machine gives it the context's
commands as the format has them, gives and asks for memory by the resources' numbers,
and places what the guest maps at the device's addresses (§9.20). [GPU-PROTOCOL]

## 12. Giving a device

12.1 A grant names a device (its kind and id, §3.3), a holder -- a program, or an
environment (a SubOS's `sandbox`, `root` or `machine`, opensubos) -- and what the
holder may do with it, as named rights: `render`, `compute`, `display`, `capture`,
`input`, `exclusive`.

12.2 The answer is the grant as given, or *unavailable* with its reason. A grant is
never given in part: a right that cannot be given makes the whole grant unavailable,
naming the right. [GRANT-WHOLE]

12.3 What a grant becomes depends on the view the holder uses the device through:

| Holder | View | The grant is |
|---|---|---|
| a program on the bus | HAL | the endpoint, which the holder may open |
| `sandbox`, `root` | kernel | the device's nodes in the environment (on Linux, a GPU's render and card nodes, and what its driver reads in `/sys`), and the user-space driver the environment's runtime carries (§12.4) |
| `machine` | kernel | a device of the machine (part two, §8.6) |

12.4 A user-space driver must match the kernel driver of the device it drives
(trait `driver-version`). An environment given a GPU in the kernel view therefore
carries that driver as part of its runtime, taken from the host or from the
package index by the driver's family and version -- never copied per program.

12.5 openhal states what a grant is; carrying it out is the host door's (the
host's door for an environment, design §9.3) or the provider's (for a bus
endpoint). A grant that was carried out in part is a failure, reported with what
was not done.

