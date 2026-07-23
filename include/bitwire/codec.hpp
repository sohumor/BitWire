#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <type_traits>

#include "cursor.hpp"

namespace bitwire {
	inline constexpr std::size_t dynamic_size = std::numeric_limits< std::size_t >::max();

	template < typename type_t, endian order_v >
	class integer final {
		static_assert( std::is_integral_v< type_t > );
		static_assert( !std::is_same_v< std::remove_cv_t< type_t >, bool > );

	public:
		using value_type = type_t;

		static constexpr endian byte_order = order_v;
		static constexpr std::size_t static_size = sizeof( value_type );
		static constexpr std::size_t minimum_size = static_size;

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

	class boolean final {
	public:
		using value_type = bool;

		static constexpr std::size_t static_size = 1;
		static constexpr std::size_t minimum_size = static_size;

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
		static_assert( std::is_integral_v< typename integer_codec_t::value_type > );

	public:
		using value_type = enum_t;
		using underlying_type = typename integer_codec_t::value_type;

		static constexpr std::size_t static_size = integer_codec_t::static_size;
		static constexpr std::size_t minimum_size = integer_codec_t::minimum_size;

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

	template < std::size_t size_v >
	class fixed_bytes final {
	public:
		using value_type = std::array< std::byte, size_v >;

		static constexpr std::size_t static_size = size_v;
		static constexpr std::size_t minimum_size = static_size;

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
		static_assert( std::is_integral_v< typename length_codec_t::value_type > );
		static_assert( std::is_unsigned_v< typename length_codec_t::value_type > );
		static_assert( length_codec_t::static_size != dynamic_size );

	public:
		using value_type = std::span< const std::byte >;
		using length_type = typename length_codec_t::value_type;

		static constexpr std::size_t static_size = dynamic_size;
		static constexpr std::size_t minimum_size = length_codec_t::static_size;
		static constexpr std::size_t max_size = max_size_v;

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

