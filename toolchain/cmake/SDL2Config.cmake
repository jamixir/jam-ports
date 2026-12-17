# What find_package(SDL2) finds
get_filename_component(root ${CMAKE_CURRENT_LIST_DIR}/../../.. ABSOLUTE)
set(SDL2_INCLUDE_DIR ${root}/include/SDL2)
set(SDL2_INCLUDE_DIRS ${SDL2_INCLUDE_DIR})
set(SDL2_LIBRARY ${root}/lib/libSDL2.a)
set(SDL2_LIBRARIES ${SDL2_LIBRARY})
if(NOT TARGET SDL2::SDL2)
	foreach(name SDL2 SDL2-static)
		add_library(SDL2::${name} STATIC IMPORTED)
		set_target_properties(SDL2::${name} PROPERTIES
			IMPORTED_LOCATION ${SDL2_LIBRARY} INTERFACE_INCLUDE_DIRECTORIES ${SDL2_INCLUDE_DIR})
	endforeach()
	add_library(SDL2::SDL2main INTERFACE IMPORTED)
endif()
