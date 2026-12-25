# foundling

Small shared building blocks used across the doctea Arduino music libraries
([midihelpers](https://github.com/doctea/midihelpers), [parameters](https://github.com/doctea/parameters),
[seqlib](https://github.com/doctea/seqlib), [mymenu](https://github.com/doctea/mymenu),
[saveloadlib](https://github.com/doctea/saveloadlib)) and the firmware built on them.
It sits at the bottom of the dependency tree and has no dependencies of its own.

| Header | What it gives you |
|---|---|
| `GenericList.h` | `GenericList<T>`, a small flat-array list, mainly for pointers. Uses less RAM than a linked list. |
| `shared_debug.h` | `Serial_print*`, `Debug_print*`, `Warn_print*` and `Serial_flush` macros that compile away cleanly and can be routed through a multicore-safe queue |
| `serial_output.h` | The queue behind those macros, plus `SerialPacket` for framing binary data (used by mymenu's remote viewer) |
| `warning_log.h` | Keeps the most recent warnings in RAM so they can be read back later, e.g. on a menu page |
| `direct_controls.h` | A way for objects to expose plain editable values to menus and hardware controllers through one interface. No Arduino dependency. |

Runs on Teensy 4.x and RP2040/RP2350. `GenericList.h` and `direct_controls.h` also build on a desktop compiler.

## Installing

PlatformIO:

```ini
lib_deps =
    https://github.com/doctea/foundling
```

Arduino IDE: download this repository as a zip and use *Sketch → Include Library → Add .ZIP Library*.

## Build flags

All optional. Define them for the whole project (e.g. `build_flags` in `platformio.ini`) so
every translation unit agrees.

| Flag | Effect |
|---|---|
| `ENABLE_SERIAL_OUTPUT_QUEUE` | Route the print macros through `foundling::serial_output()` instead of `Serial` directly |
| `FOUNDLING_SERIAL_QUEUE_CAPACITY` | Size of the text queue in bytes (default 2048) |
| `ENABLE_DEBUG_SERIAL` | Make `Debug_print*` print. Without it they compile to nothing. |
| `ENABLE_WARNING_LOG` | Keep recent `Warn_printf` messages in RAM |
| `FOUNDLING_WARNING_LOG_CAPACITY`, `FOUNDLING_WARNING_MESSAGE_SIZE` | Warning log size (default 8 entries of 96 bytes) |

# GenericList

```cpp
#include <GenericList.h>

GenericList<Page*> pages;
pages.add(new Page("Clock"));
pages.add(0, new Page("Home"));       // insert at position 0
for (Page *page : pages) page->draw();
pages.remove(1);
```

`add()`, `add(position, item)`, `get()`, `operator[]`, `size()`, `empty()`, `remove()`, `clear()`,
`shrink_to_fit()`, and range-for via `begin()`/`end()`. `get()` returns `nullptr` when the index is
out of range, so use it with pointer types. Lists can't be copied. Allocation uses
`new (std::nothrow)`: if the list can't grow, `add()` does nothing rather than crashing.

# Shared serial output

`shared_debug.h` provides the existing `Serial_print`, `Serial_println`,
`Serial_printf`, `Debug_print*`, and `Serial_flush` macros. Define
`ENABLE_SERIAL_OUTPUT_QUEUE` consistently across a project's translation units
to route these macros through `foundling::serial_output()`. Without it, their
existing direct-Serial behavior is retained.

The shared output object derives from Arduino `Print`, so normal values, flash
strings, and the platform's `printf` support remain available. Call
`foundling::serial_output().begin()` from core 0 before enabling producers on
other cores, and call `foundling::serial_output().drain()` from core 0's loop.
The wrappers refresh the connection state in foreground code on core 0, so a
host connecting during setup receives subsequent startup diagnostics even
before the first loop drain. Interrupts and secondary cores use the cached
state from `begin()`, `drain()`, or a foreground wrapper call; they never query
the USB driver. Text emitted while disconnected is not retained by the wrappers.

## Text and binary packets

Text uses a fixed FIFO, 2 KiB by default. Set
`FOUNDLING_SERIAL_QUEUE_CAPACITY` consistently across translation units to
change its size. Each write is accepted in full or dropped in full when the
queue lacks room. On RP2040/RP2350, all producers only enqueue and the core 0
loop drains. With TinyUSB, the drain uses DTR to avoid a yielding connection
check and kicks transfers for short writes. Other platforms retain their
existing foreground drain-on-write behavior and depend on the serial driver's
backpressure contract.

On RP2040/RP2350, the queue uses a Pico SDK critical section, which combines a
hardware spinlock with local interrupt masking. Host builds use a mutex, and
single-core Cortex-M targets retain interrupt masking. Call `begin()` before
starting producers on other cores so the queue and its lock are initialized
before concurrent use. This protects the queue; it does not make arbitrary
application state or the USB driver safe to access from multiple cores.

During a packet, text is only queued: even a wrapper flush cannot write into
the packet. `SerialPacket` must be created and written from core 0 in normal
main context with interrupts enabled.

Use `foundling::SerialPacket` for binary framing:

```cpp
#include <serial_output.h>

foundling::SerialPacket packet;
if (packet) {
    packet.print("==START-FRAME==");
    packet.write(payload, payload_size);
    packet.print("==END-FRAME==");
    packet.finish();
}
```

Create and write packets from normal main context with interrupts enabled, not
inside an interrupt handler or an interrupt-disabled critical section.

Packet writes use chunks of at most 512 bytes, advance by the actual accepted
byte count, and retry positive partial writes. Bulk chunks are flushed separately
to avoid accumulating a multi-packet transfer in Teensy's 2 KiB transmit buffers.
Zero writes, disconnection, or a 250 ms packet deadline fail the packet;
subsequent writes (including a trailer) are suppressed. On RP2040/RP2350 a
packet also fails as soon as the TX FIFO is full rather than waiting for the
host. A large viewer frame may therefore arrive incomplete. On Teensy, the
driver's own blocking call can overshoot the packet deadline. Destruction
releases the packet lock even if the sender exits early.
`finish()` records successful acceptance by the driver, not acknowledgement by
the host or proof of framebuffer consistency.

Queue overflow drops excess bytes, sets the output object's write-error flag,
and counts the loss. Short writes and failed packets are also counted.
`stats()` exposes these counters; the next available drain emits a bounded
`SERIAL-OUTPUT ...` diagnostic when they change. Draining preserves unwritten
text across short writes. `flush()` attempts a bounded drain and driver flush;
it does not wait indefinitely for a stalled host.

**Direct `Serial.print/write/printf/flush` calls bypass this protection.**
Projects should migrate relevant diagnostic producers to the shared macros;
binary protocol output must use the packet API, not the text macros.

# Direct controls

`direct_controls.h` lets objects expose plain values (not modulated
Parameters) for menus, hardware controllers and, later, Session to read and
edit through one path. It has no Arduino dependency.

- `DirectControlHost`: an object with editable values, e.g. a pattern. Lists
  its controls by index or key and names itself with
  `get_direct_control_host_label()` (e.g. "Kick").
- `DirectControl`: describes one value. A single static instance is shared by
  every host; every call takes the host. Values pass as `double`, which holds
  any 32-bit integer or float exactly.
- `TypedDirectControl<Host, Value>`: subclass this. Implement typed
  get/set/min/max (and `step_value` for non-integers); `set()` rejects
  out-of-range, NaN and fractional-for-integer values before narrowing.
  Ranges are virtual and receive the host, so a maximum can follow e.g. the
  time signature. Override `format_value()` for units or names.

An optional `group` label keeps related controls together when a consumer
spreads them over banks; list each group's controls contiguously. Hosts must
inherit `DirectControlHost` non-virtually. See `EuclidianPattern` in seqlib
for a real example; `test/direct_controls_host_test.py` covers the contract.

## Retained warnings

`Warn_printf`, `Warn_print`, and `Warn_println` emit text through the same
wrappers. Define `ENABLE_WARNING_LOG` project-wide to also retain recent
warnings in RAM, including when no host is connected. On multicore targets,
call `foundling::warning_log()` before starting other producers. Use warnings
for infrequent problems, not from interrupt or audio sample code. With retention
enabled, interrupt warnings are ignored.

The default is eight entries of 96 bytes each, including the terminator. Set
`FOUNDLING_WARNING_LOG_CAPACITY` and `FOUNDLING_WARNING_MESSAGE_SIZE` to tune that
cost. Messages that don't fit are truncated and new entries overwrite the oldest.
Use `foundling::warning_log().size()` and `read(index, buffer)` (oldest first,
with a `char[foundling::WarningLog::MESSAGE_SIZE]` buffer) to retrieve copies.
The log is volatile; it isn't replayed on connection or written to flash.

# Tests

The host tests compile small C++ programs against the headers and run them:

```sh
python test/serial_output_host_test.py
python test/direct_controls_host_test.py
```

On Windows it uses Visual Studio's `vcvars64.bat` (override its path with
`VCVARS64`). Elsewhere it uses `CXX` or `g++`. All generated files are kept in
a temporary test directory and removed afterward.

# Examples

- [`examples/direct_controls_host`](examples/direct_controls_host): a pattern-like object exposing
  two controls, edited through the generic interface. Builds on a desktop compiler:
  `g++ -std=c++17 -Iinclude examples/direct_controls_host/main.cpp && ./a.out`
- [`examples/serial_output`](examples/serial_output): an Arduino sketch using the print macros,
  the queue, a retained warning and `SerialPacket`. Build it with `-DENABLE_SERIAL_OUTPUT_QUEUE
  -DENABLE_WARNING_LOG -DENABLE_DEBUG_SERIAL`.

The host tests and the direct controls example run on every push (see `.github/workflows/host-tests.yml`).

# Licence

Copyright (c) Tristan Rowley.

Licensed under the [Mozilla Public License 2.0](LICENSE). In short: you can use this library in
any project, open or closed, commercial or not. If you distribute a modified version of this
library's own files (for example in firmware for a product you sell), you must make those modified
files available under the same licence. Your own code that uses the library stays yours.
