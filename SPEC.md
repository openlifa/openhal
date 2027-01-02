# openhal Specification, version 0.8 (parts two and three: draft)

## 1. Scope

openhal describes devices: which GPUs, displays, audio endpoints and input
devices a machine has, what each can do, and how a program uses one that it
cannot reach itself. It is the hardware's view: a program asks *which* device,
and several are there at once.

It has one model for every device (§3): what a device is known by, how it is
told that one comes and goes, the conversation in which it is used, the rights
it is given with, and the memory both sides share. A **class** of devices ---
sound (§5), displays and input (§6), terminals (§10), GPUs (§11), video (§13), power (§14) --- adds what
is its own: how its data goes. What means the same for every device is said
once, in §3; what does not is said by its class.

Versions: 0.1 defines enumeration; 0.4 to 0.6 the machine a guest kernel boots
on (§8, §9, draft), terminals and how a device is given (§10, §12, draft), and
GPUs across a boundary (§11). 0.7 states the model of §3 and has every class but
terminals follow it, gives displays, input and sound across a boundary, and
states how disks are made and kept (§9.15). It takes out of displays what is no
device's. 0.8 has another computer's devices: the same conversation over a stream of
bytes (§3, *Over a stream*), sound (5.7) and pictures (6.13) upon it; video, encoded and
decoded (§13), also for the pictures that go to another computer (6.16); and the size a disk's
writes are kept apart at (§9.15). 0.8.3 has what a computer runs by (§14), and 0.8.5 by which a user says how soon (§3.18). A class keeps the
version at which what it says between two programs of one computer last changed.

What is a device and what is not is decided by one question: with the desktop taken
away and one program and the hardware left, is it still there? A monitor, a key and a
loudspeaker are. A window, the focus, the text a layout or an input method makes of
keys, and a clipboard several programs share are not: they are a desktop's, and
opensal states them in the words of this specification. Nothing here refers to it.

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
| display | `openhal.display` (§6) | virtio-gpu's scanout |
| input | `openhal.input` (§6.10) | virtio-input |
| sound | `openhal.audio` (§5) | virtio-snd |
| terminal | `openhal.terminal` (§10) | the machine's console (virtio-console, §8.5) |
| power | `openhal.power` (§14) | none in this version |
| gpu | `openhal.gpu` (§11) | virtio-gpu with a 3D context (§8.6); a device node given to an environment (§12) |

A program written against openkal (the kernel ABI: streams, files, processes and
sessions, a terminal's mode) reaches devices through the HAL view; openkal does
not name a device.

## 2. Form of the contract

2.1 Several implementations live in one program -- one per platform, a fake in
a test, a remote machine's -- so the contract is a C++ concept, `openhal::Source`.

2.2 The specification holds the declarations and the conformance check. It
holds no implementation and depends on nothing but the standard library.

## 3. The model of a device

### Which there are

3.1 A source lists the devices of one kind: `gpu`, `display`, `audio-output`,
`audio-input`, `input`, `terminal` (0.5), `codec` (0.8), `power` (0.8.3).

3.2 It answers with the devices (possibly none), or with *could not read* and
its reason. A failure to read is never an empty list.

3.3 A device has a kind, an id, a name for a person, a vendor (possibly
empty) and traits: what it can do, as named values. The id is the same for as
long as the device stays where it is, whoever asks, and is no other's of its kind:
a grant (§12) names a device by it, and so does a user that finds it again.

3.4 Traits this version names: `resolution` (`<w>x<h>`, a display), `builtin`
(`1`, a display, audio endpoint or battery inside the machine), `driver` (a GPU's
driver interface: `drm`, `nvidia`, `dxg`, `metal`, `dxgi`), `default` (`1`,
the system's default audio endpoint). 0.5: `terminal-kind` (`console`, `virtual`,
`remote`; a terminal); `driver-version` (a GPU's kernel driver version, which a
user-space driver given with it must match, §12.4); `api` (a GPU's interfaces,
comma-separated: `vulkan`, `gl`, `metal`, `d3d12`). 0.8: `at` (any device of another
computer's: what its person calls that computer).

### The conversation (0.7)

3.5 In the HAL view a device is used through a **provider**: a program of its own
that has the system's driver, and speaks to one user over one message connection
(openkal.conn, with handles). A user is one program, and what it holds goes with the
connection. It starts its provider with one end of the connection as the provider's input.
One that may not is given a name at which whoever granted the device listens, and has a
provider serve each connection made there. The variable `OPENHAL_<CLASS>` says which:
the path of the provider, or `local:` and the path of the name. [PROVIDER-REACHED]

3.6 **The provider speaks first.** `hello` names the classes the connection carries, each with
its version (`openhal.display@0.7`), and the parts of them it was given and has (3.8). One that can
serve nobody where it runs says `refused` in its place, and ends. [PROVIDER-HELLO]

3.7 A device is told of by `there`: a number, by which every message of its class names it while the
connection lasts, and what 3.3 says of it. Its class then says how it is, and again when it is
other than it was. `gone` ends the number, with the reason. What a user says of a device that went
meanwhile is no fault of its, and is answered by nothing. A class whose data says itself which devices
there are (§11) tells of none. [PROVIDER-DEVICES]

3.8 **Parts are rights.** A part is named once, for the grant that gives it (§12.1), for the
provider that states it, and for the check:

| Class | Parts |
|---|---|
| display (§6) | `display`, `hosted`, `pointers`, `text`, `exchange`, `drop`, `pick`, `subject`, `program`, `ahead`, `returns` |
| input (§6.10) | `input`, `gamepad`, `layout`, `listens` |
| audio (§5) | `play`, `record`, `latency` |
| gpu (§11) | `render`, `compute` |
| codec (§13) | `encode`, `decode` |
| power (§14) | `supply`, `batteries` |

A part is there whole or not at all. A message of one that is not stated is answered by nothing,
unless its class has an answer that says no. [PROVIDER-PARTS]

3.9 **Memory** that both sides map is a file with no name, made by the user, a multiple of
`memory unit` long, and given with `memory` under a number of the user's choosing; messages and the
class's own data name it by that number. `forget` ends the number: the provider lets the memory go when nothing
uses it any more. What is large lies there, and only what is small crosses the connection.
[PROVIDER-MEMORY]

3.10 A time is in nanoseconds of the system's monotonic clock.

3.11 **The messages.** One message of the connection is a 32-bit number and then the fields,
little-endian, in the order given; a string or a list is a 32-bit count and then its elements; an
enumeration is 32 bits, a truth 8. A message is at most 4096 bytes, with at most 8 handles. Numbers
from 1 to 31 are of every class; each class has 32 of its own, so that one connection may carry
several and a number is never two messages: display from 32, input from 64, audio from 96, gpu
from 128, terminal from 160, codec from 192, power from 224. *P* is from the provider, *U* from the user.

| No. | Message | From | Fields |
|---|---|---|---|
| 1 | hello | P, first and unasked | protocol u32 (1), interfaces list of strings, parts list of strings, memory unit u64 |
| 2 | refused | P, in the place of hello | reasons list of strings |
| 3 | ended | P | reason string: nothing more is done |
| 4 | there | P | number u32 (not 0), kind u32 (0 gpu, 1 display, 2 audio-output, 3 audio-input, 4 input, 5 terminal, 6 codec, 7 power), id string, name string, vendor string, traits list of (name string, value string) |
| 5 | gone | P | number u32, reason string |
| 6 | memory (+ file) | U | memory u32 (not 0), bytes u64 |
| 7 | forget | U | memory u32 |

3.12 **What the user writes is untrusted.** A provider checks every number, size and place against
what was given, takes what it acts upon out of shared memory before it looks at it, and ends the
conversation at what does not fit or cannot be read: `ended` says why, and nothing more is done. A
user whose provider is gone starts another and begins anew. [PROVIDER-UNTRUSTED]

### Over a stream (0.8)

3.13 Where the two sides share no memory and pass no handles --- over a network, or through a
machine's channel --- the same messages go over a stream of bytes, each preceded by its length in
32 bits. `memory`, `forget`, `files`, `reader`, `tell` and `reached` are not said there. What a message would have in memory
or in a file follows it, preceded by the length of what follows in 32 bits: the rows of a picture
without gaps, of a `frame` those of each changed rectangle in turn; or what is given. Where that is
shorter than what it stands for it is one block of LZ4; it is never longer. At most 2^28 bytes belong
to a message. Of a place in memory the message then says only whether there is one: a memory of 0 is none,
and its offset means nothing. [STREAM-CARRIED]

3.14 A provider over a stream states the part `far`, beside the parts of its classes. Each of its
devices has the trait `at`, and a display the origin `remote`. What it says of them is what their
computer says of them: a user that knows the devices of its own knows these. Numbers a user
chooses are its own, as they are in its other conversations. [STREAM-DEVICES]

3.15 **A stream that ends is a device that is unplugged.** Every device of it is gone, whatever is
held is let go, and a stream that comes after it begins anew. Whoever lends a device may end the
stream at any time, and need not say why. [STREAM-ENDS]

3.16 A time said over a stream is of the clock of the computer that says it. Two of them say what
passed between; one says nothing to the other computer. Who gives these devices on to a program of its own computer
gives each time as its own clock had it when the message came, no earlier than the one before. [STREAM-TIME]

3.17 **Who is between.** A program that uses such devices need not know the stream: one that stands at each
end, a user of the provider there and a provider to the user here, makes of memory what follows a message, and back.
It adds no right: what the one there was not given, the one here does not state. [STREAM-BETWEEN]

### How soon (0.8.5)

3.18 What passes between a user and a device lies for a while at the provider. The shorter it may lie there, the more often
somebody has to wake for it. Which of the two matters only the user knows: an instrument that is played cannot wait, and a
record is heard no better for haste. Where that is a choice, a class has the part `latency`, by which the user makes it, and a word
by which the provider says how long it is. The rules are the same for every class:

- It is a **time**, in nanoseconds: the longest that what passes is to lie at the provider. 0 asks for as little as can be
  kept up. It is not one of several modes: what a user is for is not a device's to know, and a time can be measured.
- It is a wish, and has an answer. A provider that cannot keep to it, or finds that it cannot, goes above it and says by its class's word how
  long it is. That is no fault of its, and nothing is refused for it.
- It may be said at any time, and holds until it is said again. Nothing that passes is lost or passes twice by that.
- Where several use one device, the least of what they ask for holds, for as long as that one uses it.
- Who says nothing has what the class says of it.
- It means the same whatever the device is: hardware, a guest's, one that a program makes, or another computer's (3.14). What the way to it takes
  is not the provider's to hold, and is in what the class's word says.

Sound has it in this version (5.8). A display has its own choice, by the frame (6.26), and a codec none: nothing waits there for
what comes after it (13.6). [PROVIDER-LATENCY]

## 4. Conformance

`openhal::conformance::check(source)` compiles only for a type that satisfies
the concept, and when run, holds that:

4.1 the source names itself;

4.2 a kind it cannot read comes with a reason;

4.3 it lists only devices of the kind asked;

4.4 every device has an id and a name;

4.5 ids are unique within a kind;

4.6 the same devices listed twice have the same ids.

A provider is held to §3.5 to §3.12 by `check_provider`, whichever class it has, and to its class by
that one's check; those of another computer (§3.13 to §3.17) through the two that stand between, by the same checks. The checks are a package of their own, `openhal-conformance`, which an
implementation's tests depend on and nothing else does.

## 5. Sound (0.7)

5.1 A stream carries sound one way between a program and an endpoint: out to an
`audio-output`, in from an `audio-input`, the default one unless named. The class is
`openhal.audio@0.7`; playing and recording are two parts (§3.8). [SOUND-CONNECTION]

5.2 A frame is one sample of each channel, interleaved: signed integers of 16 bits or
floats of 32, little-endian, at the stream's rate. A provider takes both, any rate from
8000 to 192000 and one to eight channels, and converts what its endpoint has otherwise.
Where each channel is heard follows from their number:

| Channels | In this order |
|---|---|
| 1, 2 | one; left, right |
| 3 | left, right, low |
| 4 | left, right, back left, back right |
| 5 | left, right, low, back left, back right |
| 6 | left, right, centre, low, back left, back right |
| 7 | left, right, centre, low, back centre, side left, side right |
| 8 | left, right, centre, low, back left, back right, side left, side right |

5.3 `endpoint` says of each whether it is the default of its direction, and its own rate and
channels, and says it again when that changes. A stream on the default endpoint moves with it,
and nothing is said of that. [SOUND-CONNECTION]

5.4 **A ring.** The user opens a stream with a place in shared memory (§3.9): a head of 64 bytes and
then room for `frames` frames, a power of two. Whoever writes the sound --- the user of
an output, the provider of an input --- writes frames and then moves `written`; whoever
reads it moves `read`. Both count frames from 0 and go on from 2^32 - 1 to 0, and a
frame's place is its number modulo the room. No message crosses for sound that keeps
flowing. An output whose reader finds nothing plays silence, and `lacked` counts the
frames it had to; an input whose writer finds no room drops frames, and counts them
there. [SOUND-RING]

| Bytes | Word | Written by |
|---|---|---|
| 0 | `written` u32 | who writes the sound |
| 4 | `read` u32 | who reads it |
| 8 | `lacked` u32: frames of silence played, or dropped | the provider |
| 12 | `delay` u32: frames between `read` (an output) or `written` (an input) and what is heard now | the provider |
| 16 | `when` u64: nanoseconds of the monotonic clock at which `delay` held | the provider |

5.5 **Waiting.** `tell` asks to be told when the provider's counter has come to a position,
and `reached` says so once for each: a program sleeps until there is room, or sound.
[SOUND-RING]

5.6 `start` and `stop` let a stream run and hold it, its ring as it is; `volume` is 0 to 1
and muted or not, the stream's own; `close` ends it. A stream that cannot be opened or
does not go on is `closed` with its reason, and the rest goes on.

| No. | Message | From | Fields |
|---|---|---|---|
| 96 | endpoint | P | device u32, default u8, rate u32, channels u32 |
| 97 | open | U | stream u32, direction u32 (0 out, 1 in), format u32 (0 integers, 1 floats), rate u32, channels u32, frames u32, memory u32, offset u64 (a multiple of 64), device u32 (0: the default) |
| 98 | start | U | stream u32 |
| 99 | stop | U | stream u32 |
| 100 | volume | U | stream u32, level u32 (0 to 65536), muted u8 |
| 101 | close | U | stream u32 |
| 102 | tell | U | stream u32, position u32 |
| 103 | reached | P | stream u32, position u32 |
| 104 | closed | P | stream u32, reason string |
| 105 | sound | U, P | stream u32, position u32, bytes u32, whole frames: over a stream of bytes alone (5.7) |
| 106 | heard | P, U | stream u32, position u32, lacked u32, delay u32: the same |
| 107 | latency | U | stream u32, most u64 (nanoseconds): of a provider that states the part `latency` (5.8) |

5.7 **Over a stream of bytes** (§3.13) each side has a ring of its own, `frames` long, and no memory is named. `sound` carries
frames, which follow it, from a position on: of an output the user says it, of an input the provider. `heard`
says to which position whoever reads has read, with `lacked` and `delay` as the ring's head has them: a provider of an
output says it while the stream runs, every 20 milliseconds at least, and the user of an input as often. Who writes says no more than
the other's ring has room for; of an input what finds no room is left out, counted in `lacked` of the next `heard`, which the
provider says of its own, and the positions go on over it. [SOUND-FAR]

5.8 **How soon it is heard** (0.8.5, §3.18). Beside what lies in the ring, which its user fills as far as it likes, a provider holds frames:
of an output those it has read and nobody has heard, of an input those that were heard and are not in the ring. `delay` counts them. Where
the part `latency` is stated, `latency` says for how long they may lie there, before `start` or while the stream runs. When it becomes less,
what is held already is played, and nothing is left out. `frames` is then the room of the ring and says nothing else.

A stream of which that was not said has it by its room: the provider holds no more beside the ring than the ring has room for. In
either case more is held once that was too little to go on without a break, and what the endpoint holds by itself is not the
provider's to choose. [SOUND-LATENCY]

## 6. Displays and input (0.7)

### What they are

6.1 A display is what a picture appears on. Its origin is one of four, and a user need not tell them apart:

| Origin | What it is |
|---|---|
| `physical` | a monitor or a panel, driven by the provider |
| `hosted` | a window of the system beneath, where this one lives on another: a display that comes when it is asked for, changes its size when a person changes it, and goes |
| `virtual` | memory that keeps the picture and is seen by nobody |
| `remote` | another machine's |

Which of several displays is the first, whether one repeats another, and where they lie beside
one another are a desktop's to decide. [DISPLAY-ORIGIN]

6.2 The class is `openhal.display@0.7`. A position is upon a display, so a connection that carries
displays carries input as well (6.10). [DISPLAY-CONNECTION]

6.3 Its parts are rights of their own (§3.8):

| Part | What the provider does |
|---|---|
| `display` | displays it has are taken and drawn upon (6.5) |
| `hosted` | displays are asked for (6.7) |
| `pointers` | a pointer is one of the system's, by its name (6.6) |
| `text`, `exchange`, `drop`, `pick` | the system beneath gives these for a hosted display (6.8) |
| `subject` | the system reads a hosted display's meaning to a person, or has it from nobody (6.19) |

### Drawing

6.4 `display` says of each what it is: its origin, its size, how it is mounted, its density, the modes
it has and the one it is in. A mode is a size in device pixels and a rate in thousandths of a picture a second. The density
is in 120ths of a device pixel for each logical one, as the display's maker or its system has
it. A user draws in the mode that was said last. [DISPLAY-MODE]

6.5 A user `take`s a display, in one of its modes; from then on what it shows is that user's.
Pictures lie in shared memory (§3.9). `frame` says where
one lies --- rows of pixels of four bytes, blue, green, red and opacity, colours multiplied by it --- and
which rectangles of it changed since the frame before, all of it where none is said. The provider
answers `shown` when a person can see it, with the time. Until then the user draws no other
frame of that display, but for one ahead (§6.26); and the memory of a frame is the user's again when a **later** one was
shown, or sooner where the provider says so (§6.27). The opacity counts where the user draws the frame around what it `open`ed itself (§6.7); any other
picture is opaque, whatever it says. A display may be of another size than the frame meanwhile, since a person changes a
hosted one: the picture then lies at its top left, and what it does not cover is black. A display
nobody can see (`state`) shows no frames, and answers none until it is seen. [DISPLAY-FRAME]

6.6 The pointer is drawn by the provider, so that moving it needs no frame: `pointer` gives a
picture and its hot spot, a name of one the system has (CSS's names, part `pointers`), or
neither for none. Upon a physical display the user says where it is (`point`); upon a
hosted one the system moves it. [DISPLAY-POINTER]

### A display another system lends

6.7 Where this system lives on another, its displays are that one's windows. `open` asks for
one under a number of the user's choosing from 2^31 on: its title, its size in device pixels at the density 120, and
whether the system draws a frame around it. One that is `of` another, and goes with it, is what it is said `as`: a
dialog of it, which may keep a person from the other until it is done with; or what reaches over the edge of it, at a
place upon it --- a menu, which is typed to; a list, which is pointed at alone; a tip, which is only looked at. These go
when a person presses elsewhere. The answer is a
`display`, or `gone` with the reason. `state` says whether it is typed to, seen, as large as the
screen, or put away; and, where the system tells, what of the screen it is on is there for others beside it. `set` says how the user would have all of this, its title, its icon, its size and those it
may have; who changes the title alone repeats what `state` said last. It is a request, and the
system may decline. A person who closes it has not closed it: `asked` says so, and
the user `shut`s it or not. Where the user draws the frame itself, `areas` say which parts of the
picture move the window, change its size, or are its buttons, so that the system does with
them what it does with its own. `hold` keeps the pointer where it is, its motion told alone,
or the keys from the system. [DISPLAY-HOSTED]

6.8 **What passes between the two systems.** The input method, the clipboard and the
file chooser of the system beneath are within reach of the provider and of nobody above it. It
carries them, and states no rule: which program is told, and when, is the user's (§1).

- `text` is what the system's input method made: typed, or being composed, which is replaced by
  the next until it is typed or dropped. `typing` says that text is wanted, where on the display it will stand, and
  what for; nothing is composed where it was not said.
- `offer` says which types there are to have, by MIME's names, with a number: from the provider
  what the system's clipboard holds, or what a person holds over a display (`drop`); from the user what the clipboard
  is to hold. `ask` names the number and one type; `give` answers with a file that has no name and holds it, or
  with none. An offer is good until the next of its place, and one of no types says that nothing is there any more.
- Files are given as files: `files` carries for each its last name and a handle upon it, a directory's or a
  file's, only to be read. Nothing says where they lie.
- `pick` has the system's chooser ask a person for files to open, a directory, or a name to
  save under, for a display; the answer is `files`, its handles as was asked for, empty where the
  person chose none. The handle of a name to save under is upon the file of that name: one that was there keeps what it
  holds until the user writes, and a user that has written sets its length. `files` answers an `ask` as well, so a user's number
  for a `pick` is from 2^63 on and an offer's is below (0.8.1); a `pick` with a smaller one is answered as before.
- `looks` says whether the person has the system light or dark, and wants less motion, where it is
  known. [DISPLAY-EXCHANGE]

6.9 A provider reads a picture's pixels as nothing but pixels. [DISPLAY-UNTRUSTED]

### Input

6.10 An input device is a keyboard, a pointer, a touch screen, a pen or a gamepad, or some of
these in one. It gives **events of Linux's input layer** (a type, a code, a value), as a
machine's input device does (§9.17): a key is the place on the keyboard and not what is
printed there. The class is `openhal.input@0.7`, carried with displays or alone. `input` reads every key of a
person's, whoever they type to, and is a desktop's; `gamepad` is a right of its own. [INPUT-EVENTS]

6.11 `capabilities` says what a device is, the display it is bound to if it is, and its axes, each with its
range. A position upon a display is `ABS_X` and `ABS_Y` from 0 to 32767 across it, whatever its size;
motion that leads nowhere is `REL_X`, `REL_Y`; a wheel turns in 120ths of a notch
(`REL_WHEEL_HI_RES`, `REL_HWHEEL_HI_RES`). Touches are in slots (`ABS_MT_*`); a pen has `ABS_PRESSURE`
and `ABS_TILT_X`, `ABS_TILT_Y`; a gamepad's buttons and sticks are by their place on it, as
Linux's gamepad document names them. A pointer that comes to a display and leaves it says
`BTN_TOOL_MOUSE` 1 and 0. While a button of a pointer is held upon a hosted display, the provider goes
on saying where the pointer is by that display, the release included, and that may be outside it: less
than 0 or more than 32767; a pointer with no button held, a touch and a pen are within. A `report`
holds what happened at one time, whole, and says when. A key that
is held repeats with the value 2. When a device goes, or the display it is bound to is no longer
typed to, whatever was held is let go by a report of its own. `effect` lights a keyboard's
lamps and shakes a gamepad. [INPUT-REPORT]

6.12 `layout` says what a person's keyboard has printed, where the system knows: for a key and
a level (0 plain, 1 with Shift, 2 with AltGr, 3 with both) a character. Text is not made here:
what a layout, a compose sequence or an input method makes of keys is the desktop's.
[INPUT-LAYOUT]

### Displays over a stream (0.8)

6.13 **Frames under way.** Over a stream of bytes (§3.13) the user need not wait for `shown` before the next frame of a
display. Each says what is other than in the one before it, whether a person saw that or not; the first of a size, and the
first after `take`, is whole. The provider shows the newest that is whole and says `shown` of that one, which is the answer for
all before it. How many are under way is for the user to judge, by how long one waits before it goes: no longer than until the next
picture of the display. What would wait longer is left out before it is said, and the next has what it had. [DISPLAY-FAR]

6.14 `shifted` says, before a frame, that what lay in a rectangle of the picture lies at another place now: what a person
scrolls. It holds for the picture before that frame, and of several each for what the one before it made. What was
there stays, where nothing lies upon it. [DISPLAY-SHIFTED]

6.15 `file` gives a file in the place of `files`: the last part of its name, and what it holds, which follows it. Directories are not
given. One without a name says that there are no more. [DISPLAY-FILE]

6.16 **Parts of a picture in another form.** A rectangle of a picture that changes as a whole again and again --- a film, a game,
what is drawn in three dimensions --- goes as `coded`: what lies there now, in a form that has a name. `decodes` says which forms the provider
reads: those of §13.1, and others by the name and the version their own specification gives them (`<who>.<form>@<version>`), as the drawing
commands of a toolkit. What it did not name is given as pixels. The form is the user's choice for every frame anew. [DISPLAY-CODED]

6.17 A `coded` comes before the frame it is of, and is a part of it: both are seen at once. What follows one
another at a place is a sequence, under a number of the user's choosing: what a `coded` of it says may refer to those before it, unless it
says that it is whole. Its picture is as large as its rectangle, whose sides are even; one of another size begins with a whole one. A
sequence the provider cannot go on with is `lacking`: the user says the next of it whole, and until then what lay there stays.
A frame that changes nothing beside says one rectangle without a size. [DISPLAY-CODED]

6.18 A picture that lost something on its way in such a form is made exact by the user once it rests, with a
frame that has those rectangles as pixels. How soon is its to judge. [DISPLAY-CODED]

### What a picture means (0.8.1)

6.19 Who cannot see a picture has the system read to them what it means, and the system asks that of whoever has the
window: the provider. Beside its pictures a user has a **subject** --- what is there, what each thing means, and what can be
done with it --- in a protocol of another specification's, named as the forms of 6.16 are, such as `openmui.tree@0.1`. `speaks` says for a
hosted display by which protocol, and of which node of the subject it is the picture. It is said again where that is another, and
without a protocol where there is none any more. It promises nothing to do: a user that is read by nobody does nothing further for this
part. [DISPLAY-SUBJECT]

6.20 `reader` gives the user one end of a new connection of openkal's that carries messages, for all its displays that have this protocol.
The provider says it once the system tells it that somebody reads, and to nobody that said nothing (6.19) or speaks a protocol it does not know. With
it goes the most the reader may do, by openas's effects: 0 read, 1 what can be taken back, 2 what cannot, 3 what reaches beyond the
user. What passes there is the protocol's. The provider ends the connection when nobody reads any more, or when no display has the protocol;
who reads after that has another. [DISPLAY-SUBJECT]

6.21 The provider says what it is told in the system's own words, places by where the display lies, and brings back what the system's reader asks
to have done. For what the system has no word it takes one that says less, and never one that says something else. What a person keeps secret the user does
not say (`typing` with the purpose 1 names such a place). What was said is kept no longer than the connection. What comes upon it is as untrusted as the
conversation (§3.12): how many nodes there are, how deep they lie and how long a text is have a bound, and what is beyond it ends the
connection alone. [DISPLAY-SUBJECT]

6.22 A provider over a stream (§3.13) passes no handles, and does not state the part `subject`; its user says no `speaks`. [DISPLAY-SUBJECT]

### Whose a window is (0.8.2)

6.23 A system groups its windows, and finds their name and their icon, by the program that has them; and that would be the provider. `program`
says whose the displays are that are `open`ed after it, until it is said again: by a name of letters of ASCII, digits, `-` and `_`, in parts
with a dot between them, from the widest to the narrowest, as `org.example.notes`, of at most 128 bytes; another does not fit (§3.12). The provider gives it to the system where the system
keeps such a name of a window. It is no right and no proof: nothing is granted by it, and one who stands between a program and the
provider says it in the program's place. Where a system knows a program by how it was started, and by nothing it says, the provider does not
state the part. [DISPLAY-PROGRAM]

### Which devices are heard (0.8.2)

6.24 **A device is read for somebody.** Where the part `listens` is stated, `listens` says which kinds of input the user hears from then
on. Until it is said these are all but gamepads, because a system may be kept awake by one that is open whether anything happens to it or not; so a
user written before this version hears of no gamepad from such a provider, and that is meant. Of a kind nobody hears the provider opens no device and
reports nothing: `there` says which there are; once one is heard, `capabilities` says what it is, and a report how its axes stand. What is held when a kind
is heard no longer is let go by a report. [INPUT-LISTENS]

6.25 Of an axis that moved again before the user was told, where it is now is enough. Each press and each letting go is told, in their order. [INPUT-LISTENS]

### A frame ahead (0.8.4)

6.26 **What a person does need not wait for the picture before it.** `shown` keeps the pace of a display, and a user that moves something draws one
frame for each. What a person does meanwhile would be seen only after the answer to the frame that is under way. Where the part `ahead` is
stated, the user may draw **one** more frame of a display while one is not answered. It takes the place of that one:

- The provider shows it as soon as the system can, and need not show the earlier one at all. What it says has changed is since the earlier one,
  whether a person saw that or not.
- `shown` of the later one is the answer to both. `shown` of the earlier one leaves the later one to be answered, and one more may be drawn then.
- `shown` is told at the moment it would have been for the earlier one: two frames within one picture of the display take the time of one.
- A third before either is answered does not fit (§3.12), as a second does not where the part is not stated.
- The memory of a frame is the user's as §6.5 says: who draws ahead has a third, or a second where §6.27 holds.

A user draws ahead for what a person did --- a press, a key, a text --- and not for what moves by itself, of which more than one in each picture
of the display is seen by nobody. Who knows nothing of this part draws by `shown`, as before. [DISPLAY-AHEAD]

### A memory that is given back (0.8.4)

6.27 **One memory for one picture.** A user that has to wait for a later frame keeps two memories, and draws in each what changed since it was last
used. Where the part `returns` is stated, the memory of a frame is the user's again with the `shown` that answers it, and the next picture is drawn
in it, no more than what is other. What was answered by the `shown` of a later frame (§6.26) is given back with that one.

- The provider says `shown` only when what shows the picture has read all of it, however long that takes.
- Where the system lost what it had --- a window that is uncovered where nothing composes the screen --- the provider may read the memory of the last
  frame once more, and takes what is there. That may be a picture half drawn, until the frame that is being drawn comes.
- The part is not stated where the memory is read for as long as it is shown, as by a monitor or by what composes the screen.

Who knows nothing of this part waits for a later frame, as before. [DISPLAY-RETURNS]

### The messages

Every number of a rectangle is its left, top, width and height.

| No. | Message | From | Fields |
|---|---|---|---|
| 32 | display | P | display u32, origin u32 (0 physical, 1 hosted, 2 virtual, 3 remote), millimetres u32 u32, turned u32 (0, 90, 180, 270), density u32, mode u64, modes list of u64 (each: width, 16 bits, height, 16 bits, thousandths of a picture a second, 32 bits, from the highest) |
| 33 | take | U | display u32, mode u64 (0: as it is) |
| 34 | leave | U | display u32 |
| 35 | frame | U | display u32, number u64, memory u32, offset u64, stride u32, width u32, height u32, changed list of u32, four a rectangle |
| 36 | shown | P | display u32, number u64, when u64 |
| 37 | pointer | U | display u32, name string, memory u32 (0: none), offset u64, width u32, height u32, hot x u32, hot y u32 |
| 38 | point | U | display u32, x u32, y u32 |
| 39 | open | U | display u32, title string, width u32, height u32, framed u8, as u32 (0 a window, 1 a dialog, 2 one that keeps from the other, 3 a menu, 4 a list, 5 a tip), of u32 (0: none), x u32, y u32 (two's complement) |
| 40 | shut | U | display u32 |
| 41 | asked | P | display u32 |
| 42 | state | P | display u32, flags u32 (1 typed to, 2 seen, 4 maximised, 8 all of the screen, 16 put away), room x u32, y u32, width u32, height u32: the screen from the display's top left, in its pixels, two's complement (without a size: not known) |
| 43 | set | U | display u32, title string, flags u32 (of 4, 8, 16; 32: before the others), least width, height u32 u32, most width, height u32 u32 (0: any), width, height u32 u32 (0: as it is), icon: memory u32 (0: none), offset u64, side u32; sizes in the display's pixels |
| 44 | areas | U | display u32, areas list of u32, five each: what (0 move, 1 to 8 the edges from the top left round, 9 put away, 10 maximise, 11 close), then a rectangle |
| 45 | menu | U | display u32, x u32, y u32: the system's own menu of the window |
| 46 | hold | U | display u32, pointer u8, keys u8 |
| 47 | typing | U | display u32, wanted u8, rectangle u32 u32 u32 u32, purpose u32 (0 text, 1 secret, 2 number, 3 address, 4 many lines) |
| 48 | text | P | display u32, typed u8, text string, begin u32, end u32: the part of what is composed that is chosen, in bytes |
| 49 | offer | P, U | place u32 (0 clipboard, 1 over a display), number u64, display u32, x u32, y u32, dropped u8, types list of strings |
| 50 | ask | P, U | number u64, type string |
| 51 | give (+ file, where there is one) | P, U | number u64, type string, there u8, bytes u64 |
| 52 | files (+ one handle each) | P | number u64, names list of strings, more u8 |
| 53 | pick | U | number u64 (from 2^63 on), display u32, what u32 (0 a file, 1 files, 2 a directory, 3 to save), title string, name string, endings list of strings |
| 54 | looks | P | dark u32, still u32 (each: 0 not known, 1 no, 2 yes) |
| 55 | shifted | U | display u32, from u32 u32 u32 u32, to x u32, y u32: over a stream alone, as the next |
| 56 | file (+ what it holds) | P | number u64, name string, bytes u64 |
| 57 | coded (+ its bytes) | U | display u32, sequence u32, form string, whole u8, x u32, y u32, width u32, height u32, bytes u32: over a stream alone, as the next two |
| 58 | decodes | P | display u32, forms list of strings |
| 59 | lacking | P | display u32, sequence u32 |
| 60 | speaks | U | display u32, protocol string (empty: none any more), node string (empty: the whole of it) |
| 61 | reader (+ a connection) | P | protocol string, most u32 (6.20) |
| 62 | program | U | name string (6.23; empty: the provider's own again) |
| 64 | capabilities | P | device u32, kinds u32 (1 keyboard, 2 pointer, 4 touch, 8 pen, 16 gamepad), display u32 (0: none), axes list of u32, three each: code, least, most |
| 65 | report | P | device u32, when u64, events list of u64 (each: type, 16 bits, code, 16 bits, value, 32 bits, from the highest) |
| 66 | effect | U | device u32, lamps u32 (1 Num, 2 Caps, 4 Scroll), strong u32, weak u32 (0 to 65535), milliseconds u32 |
| 67 | layout | P | name string, first u8, keys list of u64 (each: code, 16 bits, level, 16 bits, character, 32 bits, from the highest) |
| 68 | listens | U | kinds u32 (6.24; as of `capabilities`) |

## 7. Matters this version does not settle

Device events of devices that are not on a bus, and any other operation on a
device than those stated. Keeping a computer awake, its sleep, and which mode of
saving it is in: these are asked of a system and not of a device. Giving a device to a program or an environment is part
three (0.5, §12).

# Part two: machines (0.6, draft)

Part one describes the devices a machine has. Part two describes a machine
itself: what a guest kernel finds when it boots on one (§8, the machine
profile), and the interface the processors are given through, so that one
portable implementation of everything else runs on every host (§9, the
execution context). Its C++ modules are `openhal.cpu`, `openhal.machine` and
their conformance, `openhal.conformance.cpu` and
`openhal.conformance.machine`. Each clause names its conformance case in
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

**Messages** are written as those of §3.11; the conversation is one of its own, since processors are
where a machine runs and no device in it, and its numbers are its own. A receiver ends the
conversation at a message it cannot read. A mode of `hello` it does not know is none it can choose, and no fault.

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
discards and writes zeroes, and reads a name of at most 20 bytes and the size writes are kept
apart at, as the blocks of its medium. What reaches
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

**What a disk is beyond that** is stated in two further layers, of which an
implementation has the ones it can. `openhal.disk` has them as concepts.

*Its traits* (`DiskTraits`): whether it is only read, whether what is discarded is given
back to whoever keeps it, whether it can be made larger, the unit in which it takes room, and the size a write
is kept apart at: one that begins at a multiple of it and is as long as some of them leaves what lies beside it as
it was, also where the power is lost meanwhile. A smaller one may not, for a medium writes the whole piece anew.
A user decides by these and asks for no name of an implementation. [DISK-TRAITS]

*Its keeping* (`DiskStore`): a disk is **made** at a size, holding zeroes; **opened** as
it is, only to be read or to be written, by one writer at a time; **derived** from another, in a
time that does not depend on its size: it reads as that one, which nobody writes from then on, and holds what
is written since; **detached**, so that it no longer needs the one beneath; **compacted** into another that
holds what is in use and nothing else; **checked**, which says what is wrong with it; and its **extents**
are the ranges it holds itself, not the one beneath's: every range that was written since it was derived is
among them. What was answered for a flush is there after the power was lost, and an end at any other
moment leaves a disk that opens, each sector as it was before or after a write. [DISK-STORE]

How a disk lies in a file is not stated here. Two rules hold for whatever does: **the format is said by whoever
opens it** and not read from its content, since a machine writes the content; and **the disk beneath is given by
whoever opens it**, as a handle, and compared by its identity: no name in a file has another file opened.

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
openhal.audio's integers (§5.2): 48000 frames a second of two channels. The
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

11.2 The class is `openhal.gpu@0.7`, in the conversation of §3.5. A user is one program, and
whatever it made in the driver goes when the connection does. Which GPUs there are is what the
commands answer: a provider shows those its user was granted (§12), and what the grant leaves
out is not there. [GPU-CONNECTION]

11.3 After the hello, `takes` names the format of the commands the provider takes,
that format's version, the version of Khronos' registry it knows, and the
extensions of it. Every provider takes `venus`: Vulkan's commands as
`VK_EXT_command_serialization` and `VK_MESA_venus_protocol` write them, which a
virtio-gpu with a 3D context carries in the kernel view (§8.6). openhal states
none of them. [GPU-PROTOCOL]

11.4 **Memory.** Commands name shared memory (§3.9) by its number, in the place of the format's
resources. A device's memory that a program maps is such a file too, which the
provider has the driver take as its own (Vulkan's `VK_EXT_external_memory_host`):
nothing is copied, and mapping asks nobody. The memory types a provider shows as
visible to the host are therefore those whose memory can be given to the driver,
and no others. A command that names a number nothing was given for, or memory the
provider could not map, fails as the format has it fail. A forgotten memory goes when no
command and no object of the driver uses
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

11.7 **What the user writes is untrusted** (§3.12): every length, count and number in a command is
checked, and that a number names an object of the kind the command means. What is no
command of the format ends the conversation. A user whose provider
has gone has lost its devices (`VK_ERROR_DEVICE_LOST`) and waits for nothing more.
[GPU-UNTRUSTED]

| No. | Message | From | Fields | Answered by |
|---|---|---|---|---|
| 128 | takes | P | commands string, format u32, registry u32 (`VK_HEADER_VERSION_COMPLETE`), extensions list of u32 (their numbers, ascending) | — |
| 129 | commands | U | bytes list of u8 | — |
| 130 | tell | U | ring u64, position u32 | reached (131) |
| 131 | reached | P | ring u64, position u32 | — |
| 132 | lend | U | object u64, memory u32 (not 0) | lent (133) or kept (134) |
| 133 | lent (+ memory file) | P | memory u32, bytes u64 | — |
| 134 | kept | P | memory u32, reason string | — |
| 135 | fence | U | timeline u32, number u64 | signalled (136) |
| 136 | signalled | P | timeline u32, number u64 | — |

11.8 What the program draws reaches a person through a display (§6): the program
gives it frames in shared memory (§6.5), or the renderer presents to it where both are on
one machine. The second is not settled in 0.7.

11.9 A machine's virtio-gpu with a 3D context (§8.6) is served by the same provider,
one for each context the guest makes: whoever runs the machine gives it the context's
commands as the format has them, gives and asks for memory by the resources' numbers,
and places what the guest maps at the device's addresses (§9.20). [GPU-PROTOCOL]

## 12. Giving a device

12.1 A grant names a device (its kind and id, §3.3), a holder -- a program, or an
environment (a SubOS's `sandbox`, `root` or `machine`, opensubos) -- and what the
holder may do with it: parts of the device's class, by their names (§3.8). `capture`, what others
show or play, and `exclusive`, nobody else meanwhile, are named beside them for a grant alone.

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

## 13. Video (0.8)

13.1 A codec makes of pictures that follow one another a sequence of bytes that is much shorter, and of such a sequence pictures
again. Most are a part of a graphics card. The class is `openhal.codec@0.8`; to `encode` and to `decode` are two parts (§3.8).
What the bytes say is another's specification, its form, by these names: [CODEC-CONNECTION]

| Form | Whose, and what one picture of it is |
|---|---|
| `hevc` | ITU-T H.265: an access unit, each NAL unit after a start code (Annex B) |
| `h264` | ITU-T H.264: the same |
| `av1` | AOMedia's AV1: a temporal unit, its OBUs with their lengths |
| `vp9` | VP9: a frame, or a superframe |

What a decoder has to know of a sequence before its first picture stands within each picture that is whole.

13.2 `can` says of a codec, for each form and direction, which kinds of pictures it takes, their greatest size, how many
of these it manages in a second where that is known, and whether it is hardware: a provider may
have a program do it where there is none. All of them are told of after the hello; one without a form says that there are no more.
[CODEC-CAN]

13.3 **A coder** is one sequence, one way. A user `open`s it under a number of its choosing, on a codec or on any, which is
hardware where there is some. It says the form, the kind of its pictures, their width and height, both even where colours are
halved, and the pace. What cannot be opened is `closed`, with its reason. [CODEC-CODER]

13.4 A picture lies in shared memory as a display's does (§6.5), and its opacity is not looked at; one that was decoded
is opaque. One of ten bits has a word of 32 bits for each pixel: blue, green and red from the lowest, each ten, and two that are not
looked at. Colours are BT.709's. A sequence that is encoded says so of itself, in the narrow range, and one that is decoded is read as it says, and
as that where it says nothing.

13.5 `code` says where a picture lies, and where its bytes do: of an encoder there is room for so many, of a decoder there are
so many. `coded` answers it once: the picture is encoded, in so many bytes, or decoded; or it says why it is not. Until then
both places are the provider's. An encoder that looks at a picture no more before that says so by `read`, and the picture's place is the
user's again: of a sequence that comes quickly the next is drawn while one is encoded. Where a picture was not encoded the sequence goes on without it; where one was not decoded nothing after it is, until one
that is whole. [CODEC-PICTURE]

13.6 **Nothing waits for what comes after it.** Pictures are answered in the order they were given, each when it is ready, whether
another was given or not. So an encoder refers to none that is shown later, and looks at none ahead. A provider takes at least four before it has answered the first.
How many are under way is for the user to judge. [CODEC-ORDER]

13.7 `pace` says how many pictures come in a second, how many bits they may take together, and how good each has to be, from 1 to 100;
it holds from the next picture on. With a limit no picture takes much more than its share of it, so that none waits long for the one before, and a
picture is made worse for that; without one, each is as good as was said. [CODEC-PACE]

13.8 **What was lost.** A receiver that did not get a picture can do nothing with those that refer to it. `lost` names the last that it
has, and the next picture refers to that one or to earlier ones alone; or it is whole, where the encoder cannot, or no longer has it. 0 names none.
[CODEC-LOST]

13.9 The bytes of a sequence are untrusted (§3.12): what is no sequence makes the one picture fail, and nothing else. A provider reads them
in a process that serves one user. [CODEC-UNTRUSTED]

| No. | Message | From | Fields |
|---|---|---|---|
| 192 | can | P | device u32, form string, way u32 (0 encodes, 1 decodes), kinds u32 (1 eight bits with colours halved both ways, 2 eight bits whole, 4 ten bits halved, 8 ten bits whole), width u32, height u32, pictures a second u32 (0: not known), hardware u8 |
| 193 | open | U | coder u32, device u32 (0: any), way u32, form string, kind u32 (one of these), width u32, height u32, pictures a second u32 (in thousandths), bits a second u64 (0: no limit), quality u32 |
| 194 | code | U | coder u32, number u64 (not 0, each greater than the one before), whole u8, picture: memory u32, offset u64, stride u32, its bytes: memory u32, offset u64, bytes u32 |
| 195 | coded | P | coder u32, number u64, whole u8, bytes u32, reason string (empty: it is) |
| 196 | pace | U | coder u32, pictures a second u32, bits a second u64, quality u32 |
| 197 | lost | U | coder u32, number u64 |
| 198 | close | U | coder u32 |
| 199 | closed | P | coder u32, reason string |
| 200 | read | P | coder u32, number u64 |

## 14. Power (0.8.3)

14.1 What a computer runs by, and what is left of it. The class is `openhal.power@0.8`. It is read and changes nothing: a user has no
message of this class, and one that it sends does not fit (§3.12). Two parts (§3.8) are given apart: `supply`, of the computer as a whole, and
`batteries`, of each there is. How full a battery is, from one minute to the next, tells one computer from another; a program
that does less where the computer saves needs `supply` alone. [POWER-CONNECTION]

14.2 `supply` says whether the computer runs by what comes from outside, and whether it saves: a person, or the system for them, asked it to
do less for longer. Each is yes, no, or not known, and what is not known is never said as no. What a user does about it is its own to choose: that the
computer runs by a battery is not that it was asked to save. A computer without a battery runs from outside. It is said once after the hello, and again when it is other than it was. [POWER-SUPPLY]

14.3 A battery is a device of the kind `power`. `battery` says of it whether the computer runs by it or it is another device's, as a mouse's or a
headset's; what it does; how much of what it holds is left, in hundredths; in how many seconds it is empty, or full, as the system reckons;
and where it stands. All of them are told of after the hello; one of device 0 says that there are no more. [POWER-BATTERY]

14.4 **Where a battery stands is the system's word.** Where low begins is set there, for everyone, and a user does not reckon it from the hundredths.
Some batteries say where they stand and nothing else: then the charge is not known. One that is `kept` is neither used nor charged: it is
full, or the system stops before it is, so that it lasts longer.

14.5 **Nobody is woken for what did not change.** A battery is said again when it does something else, stands elsewhere or has come to another
hundredth; the time left goes on by itself and is no reason. A provider is told of a change by its system. Where a system does not
tell, the provider looks every half minute at most, and not at all without a user. [POWER-QUIET]

14.6 Over a stream (§3.13) both are of the computer whose devices they are.

| No. | Message | From | Fields |
|---|---|---|---|
| 224 | supply | P | outside u32, saves u32 (each: 0 not known, 1 no, 2 yes) |
| 225 | battery | P | device u32 (0: no more of them), feeds u8 (the computer runs by it), does u32 (0 not known, 1 used, 2 charged, 3 kept), charge u32 (0 to 100; 255: not known), left u32 (seconds; 0: not known), stands u32 (0 not known, 1 enough, 2 low, 3 critical) |
