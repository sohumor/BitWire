#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <bitwire/bitwire.hpp>

namespace telemetry {
	struct message {
		std::uint32_t sequence{ };
		float voltage{ };
		std::string_view sensor_name;
		std::span< const std::byte > samples;
	};

	using message_packet = bitwire::packet<
		message,
		bitwire::constant_field< bitwire::uint16< bitwire::endian::big >, 0xb17e >,
		bitwire::field<
			&message::sequence,
			bitwire::uint32< bitwire::endian::little >
		>,
		bitwire::field<
			&message::voltage,
			bitwire::float32< bitwire::endian::big >
		>,
		bitwire::field<
			&message::sensor_name,
			bitwire::length_prefixed_string< bitwire::uint8<>, 32 >
		>,
		bitwire::field<
			&message::samples,
			bitwire::length_prefixed_bytes<
				bitwire::uint16< bitwire::endian::big >,
				512
			>
		>
	>;
}

int main() {
	constexpr std::array samples{
		std::byte{ 0x18 },
		std::byte{ 0x2a },
		std::byte{ 0x31 }
	};
	telemetry::message outgoing{ 42, 12.5f, "bus_voltage", samples };

	std::array< std::byte, 128 > storage{ };
	auto encoded = telemetry::message_packet::encode( outgoing, storage );

	if ( !encoded )
		return 1;

	auto packet_bytes = std::span< const std::byte >{ storage }.first( encoded.value() );
	telemetry::message incoming{ };
	auto decoded = telemetry::message_packet::decode_exact( packet_bytes, incoming );

	if ( !decoded )
		return 2;

	if ( incoming.sequence != outgoing.sequence )
		return 3;

	if ( incoming.sensor_name != outgoing.sensor_name )
		return 4;

	if ( incoming.samples.size() != outgoing.samples.size() )
		return 5;

	return 0;
}

