# What find_package(SDL2_mixer) finds
get_filename_component(root ${CMAKE_CURRENT_LIST_DIR}/../../.. ABSOLUTE)
set(SDL2_MIXER_INCLUDE_DIR ${root}/include/SDL2)
set(SDL2_MIXER_INCLUDE_DIRS ${SDL2_MIXER_INCLUDE_DIR})
set(SDL2_MIXER_LIBRARY ${root}/lib/libSDL2_mixer.a)
set(SDL2_MIXER_LIBRARIES ${SDL2_MIXER_LIBRARY})
if(NOT TARGET SDL2_mixer::SDL2_mixer)
	find_package(SDL2 REQUIRED)
	foreach(name SDL2_mixer SDL2_mixer-static)
		add_library(SDL2_mixer::${name} STATIC IMPORTED)
		set_target_properties(SDL2_mixer::${name} PROPERTIES
			IMPORTED_LOCATION ${SDL2_MIXER_LIBRARY} INTERFACE_LINK_LIBRARIES SDL2::SDL2)
	endforeach()
endif()
