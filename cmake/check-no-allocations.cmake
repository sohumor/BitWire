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
	"(malloc|calloc|realloc|aligned_alloc|posix_memalign|memalign|valloc|pvalloc|_aligned_malloc|_malloca|HeapAlloc|LocalAlloc|GlobalAlloc|CoTaskMemAlloc|VirtualAlloc|VirtualAlloc2|NtAllocateVirtualMemory|mmap|mremap|brk|sbrk)[ \t\r\n]*\\("
	"(^|[^A-Za-z0-9_])new[ \t\r\n]+[A-Za-z_:]"
	"operator[ \t\r\n]+new"
	"#[ \t]*include[ \t]*<[ \t]*(vector|string|deque|list|map|set|unordered_map|unordered_set|memory_resource|any)[ \t]*>"
	"std::(vector|basic_string|string|deque|list|map|multimap|set|multiset|unordered_map|unordered_set|pmr::|any|function)[ \t\r\n]*[<{]"
	"std::(make_unique|make_shared|allocate_shared|allocator)[ \t\r\n]*[<(]"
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
