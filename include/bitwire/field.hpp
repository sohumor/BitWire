#pragma once

#include <cstddef>
#include <type_traits>
#include <utility>

#include "codec.hpp"

namespace bitwire {
	namespace detail {
		template < typename type_t >
		struct member_pointer;

		template < typename object_t, typename member_t >
		struct member_pointer< member_t object_t::* > {
			using object_type = object_t;
			using member_type = member_t;
		};
	}

	template < auto member_v, typename codec_t >
	class field final {
		using member_pointer_t = detail::member_pointer< decltype( member_v ) >;

	public:
		using object_type = typename member_pointer_t::object_type;
		using member_type = typename member_pointer_t::member_type;
		using codec_type = codec_t;

		static constexpr std::size_t static_size = codec_type::static_size;
		static constexpr std::size_t minimum_size = codec_type::minimum_size;

		static_assert( wire_codec< codec_type >, "field requires a bitwire codec" );
		static_assert(
			std::is_nothrow_assignable_v< member_type&, typename codec_type::value_type >,
			"decoded fields must be nothrow assignable"
		);

		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			const object_type& object
		) noexcept {
			return codec_type::encode( output, object.*member_v );
		}

		[[nodiscard]] static constexpr status decode(
			read_cursor& input,
			object_type& object
		) noexcept {
			auto value = codec_type::decode( input );

			if ( !value )
				return value.error_value();

			object.*member_v = std::move( value ).value();
			return { };
		}

		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			const object_type& object
		) noexcept {
			return codec_type::encoded_size( object.*member_v );
		}
	};

	template < typename codec_t, auto value_v >
	class constant_field final {
	public:
		using codec_type = codec_t;
		using value_type = typename codec_type::value_type;

		static constexpr std::size_t static_size = codec_type::static_size;
		static constexpr std::size_t minimum_size = codec_type::minimum_size;
		static constexpr value_type value = static_cast< value_type >( value_v );

		static_assert( wire_codec< codec_type >, "constant_field requires a bitwire codec" );

		template < typename object_t >
		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			const object_t&
		) noexcept {
			return codec_type::encode( output, value );
		}

		template < typename object_t >
		[[nodiscard]] static constexpr status decode(
			read_cursor& input,
			object_t&
		) noexcept {
			auto offset = input.position();
			auto decoded = codec_type::decode( input );

			if ( !decoded )
				return decoded.error_value();

			if ( decoded.value() != value )
				return error{ error_code::invalid_value, offset };

			return { };
		}

		template < typename object_t >
		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			const object_t&
		) noexcept {
			return static_size;
		}
	};

	template < std::size_t size_v, std::byte value_v = std::byte{ 0 } >
	class reserved_field final {
	public:
		static constexpr std::size_t static_size = size_v;
		static constexpr std::size_t minimum_size = static_size;
		static constexpr std::byte value = value_v;

		template < typename object_t >
		[[nodiscard]] static constexpr status encode(
			write_cursor& output,
			const object_t&
		) noexcept {
			return output.fill( value, static_size );
		}

		template < typename object_t >
		[[nodiscard]] static constexpr status decode(
			read_cursor& input,
			object_t&
		) noexcept {
			for ( std::size_t index = 0; index < static_size; ++index ) {
				auto offset = input.position();
				auto byte_value = input.read_byte();

				if ( !byte_value )
					return byte_value.error_value();

				if ( byte_value.value() != value )
					return error{ error_code::invalid_value, offset };
			}

			return { };
		}

		template < typename object_t >
		[[nodiscard]] static constexpr result< std::size_t > encoded_size(
			const object_t&
		) noexcept {
			return static_size;
		}
	};
}
