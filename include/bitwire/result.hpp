#pragma once

#include <memory>
#include <type_traits>
#include <utility>

#include "error.hpp"

namespace bitwire {
	template < typename type_t >
	class [[nodiscard]] result final {
		static_assert( !std::is_reference_v< type_t >, "result cannot contain a reference" );
		static_assert(
			std::is_nothrow_move_constructible_v< type_t >,
			"result values must be nothrow move constructible"
		);
		static_assert(
			std::is_nothrow_destructible_v< type_t >,
			"result values must be nothrow destructible"
		);

	public:
		constexpr result( const type_t& value ) noexcept
			requires std::is_nothrow_copy_constructible_v< type_t >
			: m_storage( value ), m_has_value( true ) {
		}

		constexpr result( type_t&& value ) noexcept
			: m_storage( std::move( value ) ), m_has_value( true ) {
		}

		constexpr result( bitwire::error value ) noexcept
			: m_storage( value ), m_has_value( false ) {
		}

		constexpr result( const result& other ) noexcept
			requires std::is_nothrow_copy_constructible_v< type_t >
			: m_has_value( other.m_has_value ) {
			if ( m_has_value )
				std::construct_at( &m_storage.m_value, other.m_storage.m_value );
			else
				std::construct_at( &m_storage.m_error, other.m_storage.m_error );
		}

		constexpr result( result&& other ) noexcept
			: m_has_value( other.m_has_value ) {
			if ( m_has_value )
				std::construct_at( &m_storage.m_value, std::move( other.m_storage.m_value ) );
			else
				std::construct_at( &m_storage.m_error, other.m_storage.m_error );
		}

		constexpr result& operator=( const result& other ) noexcept
			requires(
				std::is_nothrow_copy_constructible_v< type_t >
				&& std::is_nothrow_copy_assignable_v< type_t >
			) {
			if ( this == &other )
				return *this;

			if ( m_has_value && other.m_has_value ) {
				m_storage.m_value = other.m_storage.m_value;
			} else if ( !m_has_value && !other.m_has_value ) {
				m_storage.m_error = other.m_storage.m_error;
			} else if ( m_has_value ) {
				std::destroy_at( &m_storage.m_value );
				std::construct_at( &m_storage.m_error, other.m_storage.m_error );
				m_has_value = false;
			} else {
				std::destroy_at( &m_storage.m_error );
				std::construct_at( &m_storage.m_value, other.m_storage.m_value );
				m_has_value = true;
			}

			return *this;
		}

		constexpr result& operator=( result&& other ) noexcept
			requires std::is_nothrow_move_assignable_v< type_t > {
			if ( this == &other )
				return *this;

			if ( m_has_value && other.m_has_value ) {
				m_storage.m_value = std::move( other.m_storage.m_value );
			} else if ( !m_has_value && !other.m_has_value ) {
				m_storage.m_error = other.m_storage.m_error;
			} else if ( m_has_value ) {
				std::destroy_at( &m_storage.m_value );
				std::construct_at( &m_storage.m_error, other.m_storage.m_error );
				m_has_value = false;
			} else {
				std::destroy_at( &m_storage.m_error );
				std::construct_at( &m_storage.m_value, std::move( other.m_storage.m_value ) );
				m_has_value = true;
			}

			return *this;
		}

		constexpr ~result() {
			destroy();
		}

		[[nodiscard]] constexpr bool has_value() const noexcept {
			return m_has_value;
		}

		[[nodiscard]] constexpr explicit operator bool() const noexcept {
			return has_value();
		}

		[[nodiscard]] constexpr type_t& value() & noexcept {
			return m_storage.m_value;
		}

		[[nodiscard]] constexpr const type_t& value() const& noexcept {
			return m_storage.m_value;
		}

		[[nodiscard]] constexpr type_t&& value() && noexcept {
			return std::move( m_storage.m_value );
		}

		[[nodiscard]] constexpr bitwire::error error_value() const noexcept {
			return m_storage.m_error;
		}

		template < typename fallback_t >
		[[nodiscard]] constexpr type_t value_or( fallback_t&& fallback ) const& noexcept
			requires(
				std::is_nothrow_copy_constructible_v< type_t >
				&& std::is_nothrow_constructible_v< type_t, fallback_t&& >
			) {
			if ( m_has_value )
				return m_storage.m_value;

			return type_t( std::forward< fallback_t >( fallback ) );
		}

	private:
		union storage_t {
			constexpr storage_t( const type_t& value )
				: m_value( value ) {
			}

			constexpr storage_t( type_t&& value )
				: m_value( std::move( value ) ) {
			}

			constexpr storage_t( bitwire::error value )
				: m_error( value ) {
			}

			constexpr storage_t() noexcept
				: m_empty{ } {
			}

			constexpr ~storage_t() {
			}

			char m_empty;
			type_t m_value;
			bitwire::error m_error;
		};

		constexpr void destroy() noexcept {
			if ( m_has_value )
				std::destroy_at( &m_storage.m_value );
			else
				std::destroy_at( &m_storage.m_error );
		}

		storage_t m_storage;
		bool m_has_value;
	};

	template <>
	class [[nodiscard]] result< void > final {
	public:
		constexpr result() noexcept = default;

		constexpr result( bitwire::error value ) noexcept
			: m_error( value ) {
		}

		[[nodiscard]] constexpr bool has_value() const noexcept {
			return !m_error;
		}

		[[nodiscard]] constexpr explicit operator bool() const noexcept {
			return has_value();
		}

		[[nodiscard]] constexpr bitwire::error error_value() const noexcept {
			return m_error;
		}

	private:
		bitwire::error m_error{ };
	};

	using status = result< void >;
}
