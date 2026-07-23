cmake_minimum_required( VERSION 3.20 )

project(
	bitwire
	VERSION 0.1.0
	DESCRIPTION "zero-allocation binary protocol schemas for c++20"
	LANGUAGES CXX
)

include( GNUInstallDirs )

add_library( bitwire INTERFACE )
add_library( bitwire::bitwire ALIAS bitwire )

target_compile_features( bitwire INTERFACE cxx_std_20 )
target_include_directories(
	bitwire
	INTERFACE
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
		$<INSTALL_INTERFACE:include>
)

if ( CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR )
	set( bitwire_is_top_level ON )
else()
	set( bitwire_is_top_level OFF )
endif()

option( BITWIRE_BUILD_TESTS "build the bitwire tests" ${bitwire_is_top_level} )
option( BITWIRE_BUILD_EXAMPLES "build the bitwire examples" ${bitwire_is_top_level} )

if ( BITWIRE_BUILD_TESTS )
	enable_testing()

	add_executable( bitwire_tests tests/test_bitwire.cpp )
	target_link_libraries( bitwire_tests PRIVATE bitwire::bitwire )

	if ( MSVC )
		target_compile_options( bitwire_tests PRIVATE /W4 /WX /permissive- )
	else()
		target_compile_options( bitwire_tests PRIVATE -Wall -Wextra -Wpedantic -Werror )
	endif()

	add_test( NAME bitwire_tests COMMAND bitwire_tests )
	add_test(
		NAME bitwire_no_allocation_apis
		COMMAND
			${CMAKE_COMMAND}
			-DBITWIRE_INCLUDE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/include
			-P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/check-no-allocations.cmake
	)
endif()

if ( BITWIRE_BUILD_EXAMPLES )
	add_executable( bitwire_telemetry_example examples/telemetry.cpp )
	target_link_libraries( bitwire_telemetry_example PRIVATE bitwire::bitwire )
endif()

install( TARGETS bitwire EXPORT bitwire_targets )
install(
	DIRECTORY include/
	DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(
	EXPORT bitwire_targets
	FILE bitwire-targets.cmake
	NAMESPACE bitwire::
	DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/bitwire
)

include( CMakePackageConfigHelpers )

write_basic_package_version_file(
	${CMAKE_CURRENT_BINARY_DIR}/bitwire-config-version.cmake
	VERSION ${PROJECT_VERSION}
	COMPATIBILITY SameMajorVersion
)
configure_package_config_file(
	cmake/bitwire-config.cmake.in
	${CMAKE_CURRENT_BINARY_DIR}/bitwire-config.cmake
	INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/bitwire
)
install(
	FILES
		${CMAKE_CURRENT_BINARY_DIR}/bitwire-config.cmake
		${CMAKE_CURRENT_BINARY_DIR}/bitwire-config-version.cmake
	DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/bitwire
)
