if ( NOT DEFINED BITWIRE_INCLUDE_DIR )
	message( FATAL_ERROR "BITWIRE_INCLUDE_DIR is required" )
endif()

file(
	GLOB_RECURSE bitwire_headers
	LIST_DIRECTORIES false
	"${BITWIRE_INCLUDE_DIR}/*.hpp"
)

set(
	forbidden_patterns
	"(malloc|calloc|realloc|aligned_alloc|_aligned_malloc|_malloca|HeapAlloc|VirtualAlloc)[ \t\r\n]*\\("
	"(^|[^A-Za-z0-9_])new[ \t\r\n]+[A-Za-z_:]"
	"#[ \t]*include[ \t]*<[ \t]*(vector|string|deque|list|map|unordered_map|memory_resource)[ \t]*>"
	"std::(vector|string|deque|list|map|unordered_map|pmr::)[ \t\r\n]*[<{]"
)

foreach ( header IN LISTS bitwire_headers )
	file( READ "${header}" contents )

	foreach ( pattern IN LISTS forbidden_patterns )
		string( REGEX MATCH "${pattern}" forbidden_match "${contents}" )

		if ( forbidden_match )
			message(
				FATAL_ERROR
				"allocation policy violation in ${header}: ${forbidden_match}"
			)
		endif()
	endforeach()
endforeach()

message( STATUS "bitwire headers contain no forbidden allocation APIs or owning containers" )

