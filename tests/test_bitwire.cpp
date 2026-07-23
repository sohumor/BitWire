#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <new>
#include <span>
#include <string_view>

#include <bitwire/bitwire.hpp>

#if defined( _MSC_VER )
#include <malloc.h>
#endif

namespace {
	std::size_t allocation_count{ };
	int failure_count{ };

	template < typename result_t, typename fallback_t >
	concept supports_value_or = requires(
		const result_t& value,
		fallback_t&& fallback
	) {
		value.value_or( static_cast< fallback_t&& >( fallback ) );
	};

	void check( bool condition ) noexcept {
		if ( !condition )
			++failure_count;
	}

	void* allocate_memory( std::size_t size ) noexcept {
		++allocation_count;
		return std::malloc( size == 0 ? 1 : size );
	}

	void* allocate_aligned_memory(
		std::size_t size,
		std::size_t alignment
	) noexcept {
		++allocation_count;

#if defined( _MSC_VER )
		return _aligned_malloc( size == 0 ? alignment : size, alignment );
#else
		auto adjusted_size = size == 0 ? alignment : size;
		auto remainder = adjusted_size % alignment;

		if ( remainder != 0 ) {
			auto padding = alignment - remainder;

			if ( adjusted_size > std::numeric_limits< std::size_t >::max() - padding )
				return nullptr;

			adjusted_size += padding;
		}

		return std::aligned_alloc( alignment, adjusted_size );
#endif
	}

	void free_aligned_memory( void* memory ) noexcept {
#if defined( _MSC_VER )
		_aligned_free( memory );
#else
		std::free( memory );
#endif
	}

	enum class message_kind : std::uint8_t {
		ping = 1,
		data = 2
	};

	struct throwing_fallback {
		operator int() const noexcept( false );
	};

	struct incomplete_codec {
		using value_type = std::uint8_t;

		static constexpr std::size_t static_size = 1;
		static constexpr std::size_t minimum_size = 1;
	};

	constexpr bool is_known_message_kind( message_kind value ) noexcept {
		return value == message_kind::ping || value == message_kind::data;
	}

	struct fixed_message {
		std::uint32_t sequence{ };
		std::int16_t temperature{ };
		bool active{ };
		message_kind kind{ };
		std::array< std::byte, 3 > node{ };
	};

	using fixed_packet = bitwire::packet<
		fixed_message,
		bitwire::constant_field< bitwire::uint16< bitwire::endian::big >, 0xb17e >,
		bitwire::field<
			&fixed_message::sequence,
			bitwire::uint32< bitwire::endian::little >
		>,
		bitwire::field<
			&fixed_message::temperature,
			bitwire::int16< bitwire::endian::big >
		>,
		bitwire::field< &fixed_message::active, bitwire::boolean >,
		bitwire::field<
			&fixed_message::kind,
			bitwire::validated_enum<
				message_kind,
				bitwire::uint8<>,
				is_known_message_kind
			>
		>,
		bitwire::field< &fixed_message::node, bitwire::fixed_bytes< 3 > >,
		bitwire::reserved_field< 2 >
	>;

	struct envelope {
		std::uint16_t channel{ };
		std::string_view topic;
		std::span< const std::byte > payload;
	};

	using envelope_packet = bitwire::packet<
		envelope,
		bitwire::constant_field< bitwire::uint8<>, 3 >,
		bitwire::field<
			&envelope::channel,
			bitwire::uint16< bitwire::endian::little >
		>,
		bitwire::field<
			&envelope::topic,
			bitwire::length_prefixed_string< bitwire::uint8<>, 16 >
		>,
		bitwire::field<
			&envelope::payload,
			bitwire::length_prefixed_bytes<
				bitwire::uint16< bitwire::endian::big >,
				1024
			>
		>
	>;

	struct compact_metrics {
		float load{ };
		std::uint64_t requests{ };
	};

	using compact_metrics_packet = bitwire::packet<
		compact_metrics,
		bitwire::field<
			&compact_metrics::load,
			bitwire::float32< bitwire::endian::little >
		>,
		bitwire::field< &compact_metrics::requests, bitwire::var_uint< std::uint64_t > >
	>;

	struct point {
		std::int16_t x{ };
		std::int16_t y{ };
	};

	using point_packet = bitwire::packet<
		point,
		bitwire::field< &point::x, bitwire::int16< bitwire::endian::big > >,
		bitwire::field< &point::y, bitwire::int16< bitwire::endian::big > >
	>;

	struct entity_position {
		std::uint8_t id{ };
		point location;
	};

	using entity_position_packet = bitwire::packet<
		entity_position,
		bitwire::field< &entity_position::id, bitwire::uint8<> >,
		bitwire::field< &entity_position::location, bitwire::nested_object< point_packet > >
	>;

	struct fixed_view_message {
		std::span< const std::byte > value;
	};

	using fixed_view_packet = bitwire::packet<
		fixed_view_message,
		bitwire::constant_field< bitwire::uint8<>, 0x55 >,
		bitwire::field< &fixed_view_message::value, bitwire::fixed_bytes_view< 4 > >
	>;

	consteval bool compile_time_round_trip() {
		fixed_message source{
			0x11223344,
			static_cast< std::int16_t >( -300 ),
			true,
			message_kind::data,
			{ std::byte{ 0xaa }, std::byte{ 0xbb }, std::byte{ 0xcc } }
		};
		std::array< std::byte, fixed_packet::fixed_size > buffer{ };
		auto encoded = fixed_packet::encode( source, buffer );

		if ( !encoded || encoded.value() != buffer.size() )
			return false;

		fixed_message decoded{ };
		auto decoded_size = fixed_packet::decode_exact( buffer, decoded );

		return decoded_size
			&& decoded.sequence == source.sequence
			&& decoded.temperature == source.temperature
			&& decoded.active == source.active
			&& decoded.kind == source.kind
			&& decoded.node == source.node;
	}

	static_assert( fixed_packet::is_fixed_size );
	static_assert( fixed_packet::fixed_size == 15 );
	static_assert( fixed_packet::minimum_size == fixed_packet::fixed_size );
	static_assert( !envelope_packet::is_fixed_size );
	static_assert( envelope_packet::fixed_size == bitwire::dynamic_size );
	static_assert( envelope_packet::minimum_size == 6 );
	static_assert( compact_metrics_packet::minimum_size == 5 );
	static_assert( entity_position_packet::fixed_size == 5 );
	static_assert( fixed_packet::supports_atomic_decode );
	static_assert( compile_time_round_trip() );
	static_assert( supports_value_or< bitwire::result< int >, short > );
	static_assert(
		!supports_value_or< bitwire::result< int >, throwing_fallback >
	);
	static_assert( bitwire::wire_codec< bitwire::uint32<> > );
	static_assert( !bitwire::wire_codec< incomplete_codec > );
	static_assert(
		bitwire::detail::constant_is_representable< std::uint8_t, 255 >()
	);
	static_assert(
		!bitwire::detail::constant_is_representable< std::uint8_t, 300 >()
	);
	static_assert(
		!bitwire::detail::constant_is_representable< bool, 2 >()
	);

	void test_result_state_changes() {
		bitwire::result< int > value{ 42 };
		bitwire::result< int > failure{
			bitwire::error{ bitwire::error_code::invalid_value, 7 }
		};

		failure = value;
		check( failure && failure.value() == 42 );

		value = bitwire::result< int >{
			bitwire::error{ bitwire::error_code::trailing_data, 9 }
		};
		check( !value );
		check( value.error_value().code() == bitwire::error_code::trailing_data );
		check( value.error_value().offset() == 9 );
		check( value.value_or( 11 ) == 11 );
	}

	void test_allocation_instrumentation() {
		auto before = allocation_count;
		auto ordinary = ::operator new( 8, std::nothrow );
		check( ordinary != nullptr );
		check( allocation_count == before + 1 );
		::operator delete( ordinary );

		before = allocation_count;
		auto aligned = ::operator new(
			32,
			std::align_val_t{ 32 },
			std::nothrow
		);
		check( aligned != nullptr );
		check( allocation_count == before + 1 );
		::operator delete( aligned, std::align_val_t{ 32 } );
	}

	void test_fixed_packet() {
		fixed_message source{
			0x11223344,
			static_cast< std::int16_t >( -300 ),
			true,
			message_kind::data,
			{ std::byte{ 0xaa }, std::byte{ 0xbb }, std::byte{ 0xcc } }
		};
		std::array< std::byte, fixed_packet::fixed_size > buffer{ };
		auto before = allocation_count;
		auto encoded = fixed_packet::encode( source, buffer );

		check( allocation_count == before );
		check( encoded && encoded.value() == buffer.size() );

		constexpr std::array expected{
			std::byte{ 0xb1 }, std::byte{ 0x7e },
			std::byte{ 0x44 }, std::byte{ 0x33 }, std::byte{ 0x22 }, std::byte{ 0x11 },
			std::byte{ 0xfe }, std::byte{ 0xd4 },
			std::byte{ 0x01 },
			std::byte{ 0x02 },
			std::byte{ 0xaa }, std::byte{ 0xbb }, std::byte{ 0xcc },
			std::byte{ 0x00 }, std::byte{ 0x00 }
		};
		check( buffer == expected );

		fixed_message decoded{ };
		auto consumed = fixed_packet::decode_exact( buffer, decoded );

		check( consumed && consumed.value() == buffer.size() );
		check( decoded.sequence == source.sequence );
		check( decoded.temperature == source.temperature );
		check( decoded.active == source.active );
		check( decoded.kind == source.kind );
		check( decoded.node == source.node );
		check( allocation_count == before );
	}

	void test_bounds_and_validation() {
		fixed_message source{ };
		source.kind = message_kind::ping;
		std::array< std::byte, fixed_packet::fixed_size - 1 > short_output{ };
		short_output.fill( std::byte{ 0x5a } );
		auto encoded = fixed_packet::encode( source, short_output );

		check( !encoded );
		check( encoded.error_value().code() == bitwire::error_code::insufficient_output );
		check( encoded.error_value().offset() == 0 );

		for ( auto value : short_output )
			check( value == std::byte{ 0x5a } );

		std::array< std::byte, fixed_packet::fixed_size > valid{ };
		check( fixed_packet::encode( source, valid ).has_value() );

		fixed_message decoded{ };
		auto truncated = fixed_packet::decode(
			std::span< const std::byte >{ valid }.first( 5 ),
			decoded
		);
		check( !truncated );
		check(
			truncated.error_value().code()
			== bitwire::error_code::unexpected_end_of_input
		);
		check( truncated.error_value().offset() == 2 );

		auto invalid_magic = valid;
		invalid_magic[ 0 ] = std::byte{ 0 };
		auto bad_magic = fixed_packet::decode( invalid_magic, decoded );
		check( !bad_magic );
		check( bad_magic.error_value().code() == bitwire::error_code::invalid_value );
		check( bad_magic.error_value().offset() == 0 );

		auto invalid_bool = valid;
		invalid_bool[ 8 ] = std::byte{ 2 };
		auto bad_bool = fixed_packet::decode( invalid_bool, decoded );
		check( !bad_bool );
		check( bad_bool.error_value().code() == bitwire::error_code::invalid_value );
		check( bad_bool.error_value().offset() == 8 );

		fixed_message unchanged{
			0xdeadbeef,
			123,
			false,
			message_kind::data,
			{ std::byte{ 1 }, std::byte{ 2 }, std::byte{ 3 } }
		};
		auto before_atomic = unchanged;
		auto atomic_failure = fixed_packet::decode_atomic( invalid_bool, unchanged );
		check( !atomic_failure );
		check( unchanged.sequence == before_atomic.sequence );
		check( unchanged.temperature == before_atomic.temperature );
		check( unchanged.active == before_atomic.active );
		check( unchanged.kind == before_atomic.kind );
		check( unchanged.node == before_atomic.node );

		auto atomic_success = fixed_packet::decode_exact( valid, unchanged );
		check( atomic_success.has_value() );
		auto atomic_buffer = valid;
		atomic_buffer[ 2 ] = std::byte{ 0x78 };
		auto allocation_before_atomic = allocation_count;
		auto atomic_update = fixed_packet::decode_exact_atomic(
			atomic_buffer,
			unchanged
		);
		check( atomic_update.has_value() );
		check( unchanged.sequence == 0x00000078 );
		check( allocation_count == allocation_before_atomic );

		auto invalid_enum = valid;
		invalid_enum[ 9 ] = std::byte{ 0xff };
		auto bad_enum = fixed_packet::decode( invalid_enum, decoded );
		check( !bad_enum );
		check( bad_enum.error_value().code() == bitwire::error_code::invalid_value );
		check( bad_enum.error_value().offset() == 9 );

		constexpr std::array unknown_enum{ std::byte{ 0xff } };
		bitwire::read_cursor enum_cursor{ unknown_enum };
		auto permissive_enum = bitwire::enum_value<
			message_kind,
			bitwire::uint8<>
		>::decode( enum_cursor );
		check( permissive_enum.has_value() );
		check(
			static_cast< std::uint8_t >( permissive_enum.value() )
			== 0xff
		);

		std::array< std::byte, fixed_packet::fixed_size + 1 > trailing{ };

		for ( std::size_t index = 0; index < valid.size(); ++index )
			trailing[ index ] = valid[ index ];

		auto exact = fixed_packet::decode_exact( trailing, decoded );
		check( !exact );
		check( exact.error_value().code() == bitwire::error_code::trailing_data );
		check( exact.error_value().offset() == fixed_packet::fixed_size );

		constexpr std::array wrong_size{
			std::byte{ 1 },
			std::byte{ 2 },
			std::byte{ 3 }
		};
		fixed_view_message invalid_view{ wrong_size };
		std::array< std::byte, fixed_view_packet::fixed_size > view_output{ };
		view_output.fill( std::byte{ 0xa5 } );
		auto invalid_view_result = fixed_view_packet::encode( invalid_view, view_output );
		check( !invalid_view_result );
		check(
			invalid_view_result.error_value().code()
			== bitwire::error_code::invalid_value
		);

		for ( auto value : view_output )
			check( value == std::byte{ 0xa5 } );
	}

	void test_variable_packet() {
		constexpr std::array payload{
			std::byte{ 0xde },
			std::byte{ 0xad },
			std::byte{ 0xbe },
			std::byte{ 0xef }
		};
		envelope source{ 0x1234, "rpc", payload };
		std::array< std::byte, 64 > buffer{ };
		auto calculated = envelope_packet::encoded_size( source );
		auto before = allocation_count;
		auto encoded = envelope_packet::encode( source, buffer );

		check( calculated && calculated.value() == 13 );
		check( encoded && encoded.value() == calculated.value() );
		check( allocation_count == before );

		envelope decoded{ };
		auto consumed = envelope_packet::decode(
			std::span< const std::byte >{ buffer }.first( encoded.value() ),
			decoded
		);

		check( consumed && consumed.value() == encoded.value() );
		check( decoded.channel == source.channel );
		check( decoded.topic == source.topic );
		check( decoded.payload.size() == source.payload.size() );
		check( decoded.payload.data() == buffer.data() + 9 );

		for ( std::size_t index = 0; index < payload.size(); ++index )
			check( decoded.payload[ index ] == payload[ index ] );

		check( allocation_count == before );

		envelope oversized{ 1, "this topic is much too long", payload };
		auto rejected = envelope_packet::encode( oversized, buffer );
		check( !rejected );
		check( rejected.error_value().code() == bitwire::error_code::size_limit_exceeded );

		auto truncated = envelope_packet::decode(
			std::span< const std::byte >{ buffer }.first( 12 ),
			decoded
		);
		check( !truncated );
		check(
			truncated.error_value().code()
			== bitwire::error_code::unexpected_end_of_input
		);
		check( truncated.error_value().offset() == 9 );
	}

	void test_compact_and_nested_codecs() {
		compact_metrics source{ 1.0f, 300 };
		std::array< std::byte, 16 > buffer{ };
		auto encoded = compact_metrics_packet::encode( source, buffer );

		check( encoded && encoded.value() == 6 );
		check( buffer[ 0 ] == std::byte{ 0x00 } );
		check( buffer[ 1 ] == std::byte{ 0x00 } );
		check( buffer[ 2 ] == std::byte{ 0x80 } );
		check( buffer[ 3 ] == std::byte{ 0x3f } );
		check( buffer[ 4 ] == std::byte{ 0xac } );
		check( buffer[ 5 ] == std::byte{ 0x02 } );

		compact_metrics decoded{ };
		auto consumed = compact_metrics_packet::decode(
			std::span< const std::byte >{ buffer }.first( encoded.value() ),
			decoded
		);
		check( consumed && consumed.value() == encoded.value() );
		check( decoded.load == source.load );
		check( decoded.requests == source.requests );

		constexpr std::array non_canonical{
			std::byte{ 0x80 },
			std::byte{ 0x00 }
		};
		bitwire::read_cursor cursor{ non_canonical };
		auto rejected = bitwire::var_uint< std::uint64_t >::decode( cursor );
		check( !rejected );
		check( rejected.error_value().code() == bitwire::error_code::invalid_value );

		entity_position position{ 7, { -10, 20 } };
		std::array< std::byte, entity_position_packet::fixed_size > nested_buffer{ };
		auto nested_size = entity_position_packet::encode( position, nested_buffer );
		entity_position nested_decoded{ };
		auto nested_consumed = entity_position_packet::decode_exact(
			nested_buffer,
			nested_decoded
		);
		check( nested_size && nested_size.value() == nested_buffer.size() );
		check( nested_consumed && nested_consumed.value() == nested_buffer.size() );
		check( nested_decoded.id == position.id );
		check( nested_decoded.location.x == position.location.x );
		check( nested_decoded.location.y == position.location.y );
	}
}

void* operator new( std::size_t size ) {
	auto memory = allocate_memory( size );

	if ( !memory )
		throw std::bad_alloc{ };

	return memory;
}

void* operator new[]( std::size_t size ) {
	auto memory = allocate_memory( size );

	if ( !memory )
		throw std::bad_alloc{ };

	return memory;
}

void* operator new( std::size_t size, const std::nothrow_t& ) noexcept {
	return allocate_memory( size );
}

void* operator new[]( std::size_t size, const std::nothrow_t& ) noexcept {
	return allocate_memory( size );
}

void* operator new( std::size_t size, std::align_val_t alignment ) {
	auto memory = allocate_aligned_memory(
		size,
		static_cast< std::size_t >( alignment )
	);

	if ( !memory )
		throw std::bad_alloc{ };

	return memory;
}

void* operator new[]( std::size_t size, std::align_val_t alignment ) {
	auto memory = allocate_aligned_memory(
		size,
		static_cast< std::size_t >( alignment )
	);

	if ( !memory )
		throw std::bad_alloc{ };

	return memory;
}

void* operator new(
	std::size_t size,
	std::align_val_t alignment,
	const std::nothrow_t&
) noexcept {
	return allocate_aligned_memory(
		size,
		static_cast< std::size_t >( alignment )
	);
}

void* operator new[](
	std::size_t size,
	std::align_val_t alignment,
	const std::nothrow_t&
) noexcept {
	return allocate_aligned_memory(
		size,
		static_cast< std::size_t >( alignment )
	);
}

void operator delete( void* memory ) noexcept {
	std::free( memory );
}

void operator delete[]( void* memory ) noexcept {
	std::free( memory );
}

void operator delete( void* memory, std::size_t ) noexcept {
	std::free( memory );
}

void operator delete[]( void* memory, std::size_t ) noexcept {
	std::free( memory );
}

void operator delete( void* memory, const std::nothrow_t& ) noexcept {
	std::free( memory );
}

void operator delete[]( void* memory, const std::nothrow_t& ) noexcept {
	std::free( memory );
}

void operator delete( void* memory, std::align_val_t ) noexcept {
	free_aligned_memory( memory );
}

void operator delete[]( void* memory, std::align_val_t ) noexcept {
	free_aligned_memory( memory );
}

void operator delete( void* memory, std::size_t, std::align_val_t ) noexcept {
	free_aligned_memory( memory );
}

void operator delete[]( void* memory, std::size_t, std::align_val_t ) noexcept {
	free_aligned_memory( memory );
}

void operator delete(
	void* memory,
	std::align_val_t,
	const std::nothrow_t&
) noexcept {
	free_aligned_memory( memory );
}

void operator delete[](
	void* memory,
	std::align_val_t,
	const std::nothrow_t&
) noexcept {
	free_aligned_memory( memory );
}

int main() {
	test_allocation_instrumentation();
	test_result_state_changes();
	test_fixed_packet();
	test_bounds_and_validation();
	test_variable_packet();
	test_compact_and_nested_codecs();
	return failure_count;
}
