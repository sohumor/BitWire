#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "result.hpp"

namespace bitwire {
	enum class endian {
		little,
		big
	};

	class read_cursor final {
	public:
		constexpr explicit read_cursor( std::span< const std::byte > buffer ) noexcept
			: m_buffer( buffer ) {
		}

		[[nodiscard]] constexpr std::size_t position() const noexcept {
			return m_position;
		}

		[[nodiscard]] constexpr std::size_t remaining() const noexcept {
			return m_buffer.size() - m_position;
		}

		[[nodiscard]] constexpr std::span< const std::byte > remaining_bytes() const noexcept {
			return m_buffer.subspan( m_position );
		}

		[[nodiscard]] constexpr result< std::byte > read_byte() noexcept {
			if ( remaining() < 1 )
				return error{ error_code::unexpected_end_of_input, m_position };

			return m_buffer[ m_position++ ];
		}

		template < typename type_t, endian order_v >
		[[nodiscard]] constexpr result< type_t > read_integral() noexcept {
			static_assert( std::is_integral_v< type_t > );
			static_assert( !std::is_same_v< std::remove_cv_t< type_t >, bool > );

			if ( remaining() < sizeof( type_t ) )
				return error{ error_code::unexpected_end_of_input, m_position };

			using unsigned_t = std::make_unsigned_t< type_t >;
			unsigned_t raw_value{ };

			if constexpr ( order_v == endian::little ) {
				for ( std::size_t index = 0; index < sizeof( type_t ); ++index ) {
					auto byte_value = static_cast< unsigned_t >(
						std::to_integer< std::uint8_t >( m_buffer[ m_position + index ] )
					);
					raw_value |= byte_value << ( index * 8 );
				}
			} else {
				for ( std::size_t index = 0; index < sizeof( type_t ); ++index ) {
					auto byte_value = static_cast< unsigned_t >(
						std::to_integer< std::uint8_t >( m_buffer[ m_position + index ] )
					);
					raw_value = static_cast< unsigned_t >( ( raw_value << 8 ) | byte_value );
				}
			}

			m_position += sizeof( type_t );

			if constexpr ( std::is_signed_v< type_t > )
				return std::bit_cast< type_t >( raw_value );
			else
				return raw_value;
		}

		[[nodiscard]] constexpr status read_bytes( std::span< std::byte > destination ) noexcept {
			if ( remaining() < destination.size() )
				return error{ error_code::unexpected_end_of_input, m_position };

			for ( std::size_t index = 0; index < destination.size(); ++index )
				destination[ index ] = m_buffer[ m_position + index ];

			m_position += destination.size();
			return { };
		}

		[[nodiscard]] constexpr result< std::span< const std::byte > > read_view(
			std::size_t size
		) noexcept {
			if ( remaining() < size )
				return error{ error_code::unexpected_end_of_input, m_position };

			auto view = m_buffer.subspan( m_position, size );
			m_position += size;
			return view;
		}

		[[nodiscard]] constexpr status skip( std::size_t size ) noexcept {
			if ( remaining() < size )
				return error{ error_code::unexpected_end_of_input, m_position };

			m_position += size;
			return { };
		}

	private:
		std::span< const std::byte > m_buffer;
		std::size_t m_position{ };
	};

	class write_cursor final {
	public:
		constexpr explicit write_cursor( std::span< std::byte > buffer ) noexcept
			: m_buffer( buffer ) {
		}

		[[nodiscard]] constexpr std::size_t position() const noexcept {
			return m_position;
		}

		[[nodiscard]] constexpr std::size_t remaining() const noexcept {
			return m_buffer.size() - m_position;
		}

		[[nodiscard]] constexpr std::span< std::byte > written_bytes() const noexcept {
			return m_buffer.first( m_position );
		}

		[[nodiscard]] constexpr status write_byte( std::byte value ) noexcept {
			if ( remaining() < 1 )
				return error{ error_code::insufficient_output, m_position };

			m_buffer[ m_position++ ] = value;
			return { };
		}

		template < typename type_t, endian order_v >
		[[nodiscard]] constexpr status write_integral( type_t value ) noexcept {
			static_assert( std::is_integral_v< type_t > );
			static_assert( !std::is_same_v< std::remove_cv_t< type_t >, bool > );

			if ( remaining() < sizeof( type_t ) )
				return error{ error_code::insufficient_output, m_position };

			using unsigned_t = std::make_unsigned_t< type_t >;
			unsigned_t raw_value{ };

			if constexpr ( std::is_signed_v< type_t > )
				raw_value = std::bit_cast< unsigned_t >( value );
			else
				raw_value = value;

			for ( std::size_t index = 0; index < sizeof( type_t ); ++index ) {
				std::size_t shift{ };

				if constexpr ( order_v == endian::little )
					shift = index * 8;
				else
					shift = ( sizeof( type_t ) - index - 1 ) * 8;

				m_buffer[ m_position + index ] = static_cast< std::byte >(
					( raw_value >> shift ) & static_cast< unsigned_t >( 0xff )
				);
			}

			m_position += sizeof( type_t );
			return { };
		}

		[[nodiscard]] constexpr status write_bytes(
			std::span< const std::byte > source
		) noexcept {
			if ( remaining() < source.size() )
				return error{ error_code::insufficient_output, m_position };

			for ( std::size_t index = 0; index < source.size(); ++index )
				m_buffer[ m_position + index ] = source[ index ];

			m_position += source.size();
			return { };
		}

		[[nodiscard]] constexpr status fill( std::byte value, std::size_t size ) noexcept {
			if ( remaining() < size )
				return error{ error_code::insufficient_output, m_position };

			for ( std::size_t index = 0; index < size; ++index )
				m_buffer[ m_position + index ] = value;

			m_position += size;
			return { };
		}

	private:
		std::span< std::byte > m_buffer;
		std::size_t m_position{ };
	};
}

