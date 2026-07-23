# bitwire

`bitwire` is a zero-allocation, dependency-free C++20 library for describing and
encoding binary network protocols.

The central rule is simple:

> **bitwire never owns memory.**

Schemas borrow caller-owned message objects and operate on caller-owned
`std::span<std::byte>` buffers. Decoded strings and variable-length byte fields
are views into the input buffer. There is no heap allocation, exception-based
control flow, code generation, socket API, or required macro.

## quick start

```cpp
#include <array>
#include <bitwire/bitwire.hpp>

struct ping_message {
	std::uint32_t sequence;
	std::span< const std::byte > payload;
};

using ping_packet = bitwire::packet<
	ping_message,
	bitwire::constant_field< bitwire::uint16< bitwire::endian::big >, 0xb17e >,
	bitwire::field<
		&ping_message::sequence,
		bitwire::uint32< bitwire::endian::little >
	>,
	bitwire::field<
		&ping_message::payload,
		bitwire::length_prefixed_bytes<
			bitwire::uint16< bitwire::endian::big >,
			1024
		>
	>
>;

std::array payload{
	std::byte{ 0xde },
	std::byte{ 0xad }
};
ping_message outgoing{ 7, payload };
std::array< std::byte, 128 > buffer{ };

auto encoded = ping_packet::encode( outgoing, buffer );

if ( !encoded )
	return static_cast< int >( encoded.error_value().code() );

ping_message incoming{ };
auto packet_bytes = std::span< const std::byte >{ buffer }.first( encoded.value() );
auto decoded = ping_packet::decode_exact( packet_bytes, incoming );
```

`ping_packet` is a type, not a runtime registry. Its fields are expanded with a
C++20 fold expression, so there is no recursive template walker and no virtual
dispatch. The object-oriented boundary lives in the cursor, codec, field, and
packet classes; composition is resolved at compile time.

## measurable guarantees

| promise | how this repository checks it |
| --- | --- |
| no allocation during encode or decode | the test executable replaces global `new` and checks the allocation counter around protocol operations |
| bounds-checked decoding | truncated fixed and variable packets are tested at exact failure offsets |
| explicit endianness | golden byte sequences cover big- and little-endian integers and IEEE-754 values |
| compile-time fixed sizes | `static_assert` checks packet sizes and performs a complete constexpr round trip |
| no exception-based errors | public operations are `noexcept` and return `bitwire::result` or `bitwire::status` |
| no external dependencies | the library target contains headers only and links no libraries |
| no hidden ownership | decoded variable data uses `std::span<const std::byte>` or `std::string_view` |

The tests also cover invalid constants, invalid booleans, non-canonical varints,
trailing bytes, nested packets, size limits, and output preflight behavior.

## schema pieces

The built-in codecs are:

- fixed-width signed and unsigned integers from 8 to 64 bits;
- 32-bit and 64-bit IEEE-754 floating-point values;
- strict booleans encoded as `0` or `1`;
- enum values backed by an integer codec;
- unsigned base-128 varints with canonical-form validation;
- copied fixed-size byte arrays;
- borrowed fixed-size byte views;
- bounded, length-prefixed byte and string views; and
- nested packet objects.

Packets can also contain `constant_field` values and validated
`reserved_field` padding. All public identifiers follow lowercase and
underscore casing.

For a fixed packet:

```cpp
static_assert( my_packet::is_fixed_size );
static_assert( my_packet::fixed_size == 24 );
```

For a variable packet, `fixed_size` is `bitwire::dynamic_size` and
`encoded_size( object )` calculates the exact size without writing or
allocating. `minimum_size` is always available.

## errors and cursor behavior

Every operation returns a small value-or-error object:

```cpp
auto decoded = my_packet::decode( input, object );

if ( !decoded ) {
	auto code = decoded.error_value().code();
	auto byte_offset = decoded.error_value().offset();
}
```

`decode` accepts a packet prefix and returns the number of consumed bytes.
`decode_exact` additionally rejects trailing bytes. This makes `decode`
appropriate for framed streams while keeping strict datagram validation
explicit.

Encoding calculates and validates the complete output size before writing.
Decoding updates fields as it progresses; if a later field fails, earlier
fields may already have changed. Avoiding an implicit scratch object is part of
the no-ownership contract.

`read_cursor` and `write_cursor` are public for custom codecs. Each cursor
stores only a borrowed span and a position. Their byte, integral, view, copy,
fill, and skip operations check the remaining buffer before access.

## lifetime rules

`fixed_bytes<n>` copies into a caller-owned `std::array`. The view codecs do not
copy:

- `fixed_bytes_view<n>` points into the input buffer;
- `length_prefixed_bytes` points into the input buffer; and
- `length_prefixed_string` points into the input buffer.

The caller must keep the input buffer alive and unchanged for as long as those
decoded views are used.

## integration

With CMake:

```cmake
add_subdirectory( path/to/bitwire )
target_link_libraries( your_target PRIVATE bitwire::bitwire )
```

Or copy `include/bitwire` into an include path and include
`<bitwire/bitwire.hpp>`.

To build the repository directly:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Set `BITWIRE_BUILD_TESTS=OFF` or `BITWIRE_BUILD_EXAMPLES=OFF` when those targets
are not wanted. Both default to off when `bitwire` is included as a
subdirectory.

The complete caller-owned-buffer example is in
[`examples/telemetry.cpp`](examples/telemetry.cpp).
