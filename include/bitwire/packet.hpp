#pragma once

#include <cstddef>
#include <span>
#include <type_traits>
#include <utility>

#include "field.hpp"

namespace bitwire {
	template < typename object_t, typename... field_ts >
	class packet final {
	public:
		using object_type = object_t;

		static constexpr std::size_t field_count = sizeof...( field_ts );
		static constexpr bool is_fixed_size = ( ( field_ts::static_size != dynamic_size ) && ... );
		static constexpr std::size_t fixed_size = []() consteval {
			if constexpr ( is_fixed_size )
				return ( field_ts::static_size + ... + std::size_t{ } );
			else
				return dynamic_size;
		}();
		static constexpr std::size_t minimum_size = (
			field_ts::minimum_size + ... + std::size_t{ }
		);
		static constexpr bool supports_atomic_decode = (
			std::is_trivially_copy_constructible_v< object_type >
			&& std::is_trivially_move_assignable_v< object_type >
		);

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			const object_type& object
		) noexcept {
			result< std::size_t > total{ std::size_t{ } };

			( [&]() constexpr {
				if ( !total )
					return;

				auto field_size = field_ts::encoded_size( object );

				if ( !field_size ) {
					total = field_size.error_value();
					return;
				}

				if ( field_size.value() > dynamic_size - total.value() ) {
					total = error{ error_code::integer_overflow, total.value() };
					return;
				}

				total = total.value() + field_size.value();
			}(), ... );

			return total;
		}

		[[nodiscard]] static constexpr result< std::size_t > encode(
			const object_type& object,
			std::span< std::byte > output
		) noexcept {
			write_cursor cursor{ output };
			auto state = encode_to( object, cursor );

			if ( !state )
				return state.error_value();

			return cursor.position();
		}

		[[nodiscard]] static constexpr status encode_to(
			const object_type& object,
			write_cursor& output
		) noexcept {
			auto size = encoded_size( object );

			if ( !size )
				return size.error_value();

			if ( output.remaining() < size.value() )
				return error{ error_code::insufficient_output, output.position() };

			status state{ };

			( [&]() constexpr {
				if ( state )
					state = field_ts::encode( output, object );
			}(), ... );

			return state;
		}

		[[nodiscard]] static constexpr result< std::size_t > decode(
			std::span< const std::byte > input,
			object_type& object
		) noexcept {
			read_cursor cursor{ input };
			auto state = decode_from( cursor, object );

			if ( !state )
				return state.error_value();

			return cursor.position();
		}

		[[nodiscard]] static constexpr result< std::size_t > decode_exact(
			std::span< const std::byte > input,
			object_type& object
		) noexcept {
			read_cursor cursor{ input };
			auto state = decode_from( cursor, object );

			if ( !state )
				return state.error_value();

			if ( cursor.remaining() != 0 )
				return error{ error_code::trailing_data, cursor.position() };

			return cursor.position();
		}

		[[nodiscard]] static constexpr result< std::size_t > decode_atomic(
			std::span< const std::byte > input,
			object_type& object
		) noexcept
			requires supports_atomic_decode {
			object_type candidate{ object };
			auto decoded = decode( input, candidate );

			if ( !decoded )
				return decoded.error_value();

			object = std::move( candidate );
			return decoded;
		}

		[[nodiscard]] static constexpr result< std::size_t > decode_exact_atomic(
			std::span< const std::byte > input,
			object_type& object
		) noexcept
			requires supports_atomic_decode {
			object_type candidate{ object };
			auto decoded = decode_exact( input, candidate );

			if ( !decoded )
				return decoded.error_value();

			object = std::move( candidate );
			return decoded;
		}

		[[nodiscard]] static constexpr status decode_from(
			read_cursor& input,
			object_type& object
		) noexcept {
			status state{ };

			( [&]() constexpr {
				if ( state )
					state = field_ts::decode( input, object );
			}(), ... );

			return state;
		}
	};

	template < typename packet_t >
	class nested_object final {
	public:
		using value_type = typename packet_t::object_type;

		static constexpr std::size_t static_size = packet_t::fixed_size;
		static constexpr std::size_t minimum_size = packet_t::minimum_size;
		static constexpr bool preflight_safe = true;

		static_assert( std::is_nothrow_default_constructible_v< value_type > );

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			const value_type& value
		) noexcept {
			return packet_t::encode_to( value, output );
		}

		[[nodiscard]] static constexpr result< value_type > decode(
			read_cursor& input
		) noexcept {
			value_type value{ };
			auto state = packet_t::decode_from( input, value );

			if ( !state )
				return state.error_value();

			return value;
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			const value_type& value
		) noexcept {
			return packet_t::encoded_size( value );
		}
	};
}
