cmake_minimum_required( VERSION 3.20 )

project(
	bitwire
	VERSION 0.1.0
	DESCRIPTION "zero-allocation binary protocol schemas for c++20"
	LANGUAGES CXX
)

add_library( bitwire INTERFACE )
add_library( bitwire::bitwire ALIAS bitwire )

target_compile_features( bitwire INTERFACE cxx_std_20 )
target_include_directories(
	bitwire
	INTERFACE
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
		$<INSTALL_INTERFACE:include>
)

