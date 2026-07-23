#pragma once

#include <cstddef>
#include <string_view>

namespace bitwire {
	enum class error_code {
		none,
		unexpected_end_of_input,
		insufficient_output,
		invalid_value,
		size_limit_exceeded,
		integer_overflow,
		trailing_data
	};

	constexpr std::string_view error_message( error_code code ) noexcept {
		switch ( code ) {
		case error_code::none:
			return "no error";
		case error_code::unexpected_end_of_input:
			return "unexpected end of input";
		case error_code::insufficient_output:
			return "output buffer is too small";
		case error_code::invalid_value:
			return "invalid encoded value";
		case error_code::size_limit_exceeded:
			return "configured size limit exceeded";
		case error_code::integer_overflow:
			return "integer overflow";
		case error_code::trailing_data:
			return "trailing input data";
		}

		return "unknown error";
	}

	class error final {
	public:
		constexpr error() noexcept = default;

		constexpr error( error_code code, std::size_t offset ) noexcept
			: m_code( code ), m_offset( offset ) {
		}

		[[nodiscard]] constexpr error_code code() const noexcept {
			return m_code;
		}

		[[nodiscard]] constexpr std::size_t offset() const noexcept {
			return m_offset;
		}

		[[nodiscard]] constexpr std::string_view message() const noexcept {
			return error_message( m_code );
		}

		[[nodiscard]] constexpr explicit operator bool() const noexcept {
			return m_code != error_code::none;
		}

		[[nodiscard]] friend constexpr bool operator==( const error&, const error& ) noexcept = default;

	private:
		error_code m_code{ error_code::none };
		std::size_t m_offset{ };
	};
}

