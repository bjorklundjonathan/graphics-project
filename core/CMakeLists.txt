add_library (bonobo)
target_sources (
	bonobo
	PUBLIC
		[[ShaderProgramManager.hpp]]
		[[opengl.hpp]]
		[[Log.h]]
		[[various.hpp]]
	PRIVATE
		[[ShaderProgramManager.cpp]]
		[[opengl.cpp]]
		[[Log.cpp]]
		[[various.cpp]]
)

target_include_directories (
	bonobo
	PUBLIC
		"${CMAKE_SOURCE_DIR}"
		"${CMAKE_BINARY_DIR}"
)

target_link_libraries (
	bonobo
	PUBLIC
		glfw
		glad
		$<$<NOT:$<BOOL:${WIN32}>>:dl>
)

install (TARGETS bonobo DESTINATION lib)
