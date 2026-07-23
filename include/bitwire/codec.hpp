#pragma once

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>

#include "cursor.hpp"

namespace bitwire {
	inline constexpr std::size_t dynamic_size = std::numeric_limits< std::size_t >::max();

	template < typename codec_t >
	concept wire_codec = requires(
		write_cursor& output,
		read_cursor& input,
		const typename codec_t::value_type& value
	) {
		typename codec_t::value_type;
		{ codec_t::static_size } -> std::convertible_to< std::size_t >;
		{ codec_t::minimum_size } -> std::convertible_to< std::size_t >;
		{ codec_t::preflight_safe } -> std::convertible_to< bool >;
		requires codec_t::preflight_safe;
		{ codec_t::encode( output, value ) } noexcept -> std::same_as< status >;
		{
			codec_t::decode( input )
		} noexcept -> std::same_as< result< typename codec_t::value_type > >;
		{
			codec_t::encoded_size( value )
		} noexcept -> std::same_as< result< std::size_t > >;
	};

	template < typename type_t, endian order_v >
	class integer final {
		static_assert( std::is_integral_v< type_t > );
		static_assert( !std::is_same_v< std::remove_cv_t< type_t >, bool > );

	public:
		using value_type = type_t;

		static constexpr endian byte_order = order_v;
		static constexpr std::size_t static_size = sizeof( value_type );
		static constexpr std::size_t minimum_size = static_size;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			return output.template write_integral< value_type, byte_order >( value );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			return input.template read_integral< value_type, byte_order >();
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type
		) noexcept {
			return static_size;
		}
	};

	template < endian order_v = endian::big >
	using int8 = integer< std::int8_t, order_v >;

	template < endian order_v = endian::big >
	using uint8 = integer< std::uint8_t, order_v >;

	template < endian order_v = endian::big >
	using int16 = integer< std::int16_t, order_v >;

	template < endian order_v = endian::big >
	using uint16 = integer< std::uint16_t, order_v >;

	template < endian order_v = endian::big >
	using int32 = integer< std::int32_t, order_v >;

	template < endian order_v = endian::big >
	using uint32 = integer< std::uint32_t, order_v >;

	template < endian order_v = endian::big >
	using int64 = integer< std::int64_t, order_v >;

	template < endian order_v = endian::big >
	using uint64 = integer< std::uint64_t, order_v >;

	template < typename type_t, endian order_v >
	class floating_point final {
		static_assert( std::is_floating_point_v< type_t > );
		static_assert( sizeof( type_t ) == 4 || sizeof( type_t ) == 8 );
		static_assert( std::numeric_limits< type_t >::is_iec559 );

	public:
		using value_type = type_t;
		using storage_type = std::conditional_t<
			sizeof( value_type ) == 4,
			std::uint32_t,
			std::uint64_t
		>;
		using storage_codec = integer< storage_type, order_v >;

		static constexpr endian byte_order = order_v;
		static constexpr std::size_t static_size = sizeof( value_type );
		static constexpr std::size_t minimum_size = static_size;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			return storage_codec::encode( output, std::bit_cast< storage_type >( value ) );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			auto storage = storage_codec::decode( input );

			if ( !storage )
				return storage.error_value();

			return std::bit_cast< value_type >( storage.value() );
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type
		) noexcept {
			return static_size;
		}
	};

	template < endian order_v = endian::big >
	using float32 = floating_point< float, order_v >;

	template < endian order_v = endian::big >
	using float64 = floating_point< double, order_v >;

	template <
		typename type_t,
		std::size_t max_bytes_v = ( std::numeric_limits< type_t >::digits + 6 ) / 7
	>
	class var_uint final {
		static_assert( std::is_integral_v< type_t > );
		static_assert( std::is_unsigned_v< type_t > );
		static_assert( max_bytes_v > 0 );

	public:
		using value_type = type_t;

		static constexpr std::size_t static_size = dynamic_size;
		static constexpr std::size_t minimum_size = 1;
		static constexpr std::size_t max_bytes = max_bytes_v;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			auto size = encoded_size( value );

			if ( !size )
				return size.error_value();

			if ( output.remaining() < size.value() )
				return error{ error_code::insufficient_output, output.position() };

			do {
				auto byte_value = static_cast< std::uint8_t >( value & 0x7f );
				value >>= 7;

				if ( value != 0 )
					byte_value |= 0x80;

				auto state = output.write_byte( static_cast< std::byte >( byte_value ) );

				if ( !state )
					return state;
			} while ( value != 0 );

			return { };
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			auto start_offset = input.position();
			value_type value{ };

			for ( std::size_t index = 0; index < max_bytes; ++index ) {
				auto encoded_byte = input.read_byte();

				if ( !encoded_byte )
					return encoded_byte.error_value();

				auto byte_value = std::to_integer< std::uint8_t >( encoded_byte.value() );
				auto payload = static_cast< value_type >( byte_value & 0x7f );
				auto shift = index * 7;

				if ( shift >= std::numeric_limits< value_type >::digits )
					return error{ error_code::invalid_value, start_offset };

				if ( payload > ( std::numeric_limits< value_type >::max() >> shift ) )
					return error{ error_code::invalid_value, start_offset };

				value |= static_cast< value_type >( payload << shift );

				if ( ( byte_value & 0x80 ) == 0 ) {
					if ( index != 0 && payload == 0 )
						return error{ error_code::invalid_value, start_offset };

					return value;
				}
			}

			return error{ error_code::invalid_value, start_offset };
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type value
		) noexcept {
			std::size_t size = 1;

			while ( value >= 0x80 ) {
				value >>= 7;
				++size;
			}

			if ( size > max_bytes )
				return error{ error_code::size_limit_exceeded, 0 };

			return size;
		}
	};

	class boolean final {
	public:
		using value_type = bool;

		static constexpr std::size_t static_size = 1;
		static constexpr std::size_t minimum_size = static_size;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			return output.write_byte( value ? std::byte{ 1 } : std::byte{ 0 } );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			auto offset = input.position();
			auto value = input.read_byte();

			if ( !value )
				return value.error_value();

			if ( value.value() == std::byte{ 0 } )
				return false;

			if ( value.value() == std::byte{ 1 } )
				return true;

			return error{ error_code::invalid_value, offset };
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type
		) noexcept {
			return static_size;
		}
	};

	template < typename enum_t, typename integer_codec_t >
	class enum_value final {
		static_assert( std::is_enum_v< enum_t > );
		static_assert( wire_codec< integer_codec_t > );
		static_assert( std::is_integral_v< typename integer_codec_t::value_type > );

	public:
		using value_type = enum_t;
		using underlying_type = typename integer_codec_t::value_type;

		static constexpr std::size_t static_size = integer_codec_t::static_size;
		static constexpr std::size_t minimum_size = integer_codec_t::minimum_size;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			return integer_codec_t::encode( output, static_cast< underlying_type >( value ) );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			auto value = integer_codec_t::decode( input );

			if ( !value )
				return value.error_value();

			return static_cast< value_type >( value.value() );
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type
		) noexcept {
			return static_size;
		}
	};

	template < typename enum_t, typename integer_codec_t, auto validator_v >
	class validated_enum final {
		static_assert( std::is_enum_v< enum_t > );
		static_assert(
			std::is_nothrow_invocable_r_v< bool, decltype( validator_v ), enum_t >,
			"validated_enum requires a noexcept bool validator"
		);

	public:
		using value_type = enum_t;
		using base_codec = enum_value< value_type, integer_codec_t >;

		static constexpr std::size_t static_size = base_codec::static_size;
		static constexpr std::size_t minimum_size = base_codec::minimum_size;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			if ( !std::invoke( validator_v, value ) )
				return error{ error_code::invalid_value, output.position() };

			return base_codec::encode( output, value );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			auto offset = input.position();
			auto value = base_codec::decode( input );

			if ( !value )
				return value.error_value();

			if ( !std::invoke( validator_v, value.value() ) )
				return error{ error_code::invalid_value, offset };

			return value;
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type value
		) noexcept {
			if ( !std::invoke( validator_v, value ) )
				return error{ error_code::invalid_value, 0 };

			return static_size;
		}
	};

	template < std::size_t size_v >
	class fixed_bytes final {
	public:
		using value_type = std::array< std::byte, size_v >;

		static constexpr std::size_t static_size = size_v;
		static constexpr std::size_t minimum_size = static_size;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			const value_type& value
		) noexcept {
			return output.write_bytes( std::span< const std::byte >{ value } );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			value_type value{ };
			auto state = input.read_bytes( std::span< std::byte >{ value } );

			if ( !state )
				return state.error_value();

			return value;
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			const value_type&
		) noexcept {
			return static_size;
		}
	};

	template < std::size_t size_v >
	class fixed_bytes_view final {
	public:
		using value_type = std::span< const std::byte >;

		static constexpr std::size_t static_size = size_v;
		static constexpr std::size_t minimum_size = static_size;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			if ( value.size() != static_size )
				return error{ error_code::invalid_value, output.position() };

			return output.write_bytes( value );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			return input.read_view( static_size );
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type value
		) noexcept {
			if ( value.size() != static_size )
				return error{ error_code::invalid_value, 0 };

			return static_size;
		}
	};

	template <
		typename length_codec_t = uint16< endian::big >,
		std::size_t max_size_v = dynamic_size
	>
	class length_prefixed_bytes final {
		static_assert( wire_codec< length_codec_t > );
		static_assert( std::is_integral_v< typename length_codec_t::value_type > );
		static_assert( std::is_unsigned_v< typename length_codec_t::value_type > );
		static_assert( length_codec_t::static_size != dynamic_size );

	public:
		using value_type = std::span< const std::byte >;
		using length_type = typename length_codec_t::value_type;

		static constexpr std::size_t static_size = dynamic_size;
		static constexpr std::size_t minimum_size = length_codec_t::static_size;
		static constexpr std::size_t max_size = max_size_v;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			auto size = encoded_size( value );

			if ( !size )
				return size.error_value();

			if ( output.remaining() < size.value() )
				return error{ error_code::insufficient_output, output.position() };

			auto prefix_state = length_codec_t::encode(
				output,
				static_cast< length_type >( value.size() )
			);

			if ( !prefix_state )
				return prefix_state;

			return output.write_bytes( value );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			auto offset = input.position();
			auto encoded_length = length_codec_t::decode( input );

			if ( !encoded_length )
				return encoded_length.error_value();

			if constexpr ( sizeof( length_type ) > sizeof( std::size_t ) ) {
				if ( encoded_length.value() > std::numeric_limits< std::size_t >::max() )
					return error{ error_code::size_limit_exceeded, offset };
			}

			auto size = static_cast< std::size_t >( encoded_length.value() );

			if ( size > max_size )
				return error{ error_code::size_limit_exceeded, offset };

			return input.read_view( size );
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type value
		) noexcept {
			constexpr auto largest_prefix = std::numeric_limits< length_type >::max();

			if ( value.size() > max_size )
				return error{ error_code::size_limit_exceeded, 0 };

			if ( value.size() > static_cast< std::size_t >( largest_prefix ) )
				return error{ error_code::size_limit_exceeded, 0 };

			if ( value.size() > dynamic_size - length_codec_t::static_size )
				return error{ error_code::integer_overflow, 0 };

			return length_codec_t::static_size + value.size();
		}
	};

	template <
		typename length_codec_t = uint16< endian::big >,
		std::size_t max_size_v = dynamic_size
	>
	class length_prefixed_string final {
	public:
		using value_type = std::string_view;
		using bytes_codec = length_prefixed_bytes< length_codec_t, max_size_v >;

		static constexpr std::size_t static_size = dynamic_size;
		static constexpr std::size_t minimum_size = bytes_codec::minimum_size;
		static constexpr std::size_t max_size = max_size_v;
		static constexpr bool preflight_safe = true;

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			value_type value
		) noexcept {
			auto characters = std::span< const char >{ value.data(), value.size() };
			return bytes_codec::encode( output, std::as_bytes( characters ) );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			auto bytes = bytes_codec::decode( input );

			if ( !bytes )
				return bytes.error_value();

			return value_type{
				reinterpret_cast< const char* >( bytes.value().data() ),
				bytes.value().size()
			};
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			value_type value
		) noexcept {
			auto characters = std::span< const char >{ value.data(), value.size() };
			return bytes_codec::encoded_size( std::as_bytes( characters ) );
		}
	};
}
