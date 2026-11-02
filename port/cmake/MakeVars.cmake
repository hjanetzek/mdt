# MakeVars.cmake - reads the port's source lists (*.mk, also used by the
# Circle build) into CMake variables: plain assignments VAR = ..., VAR += ...,
# VAR ?= ..., VAR := ..., with backslash continuations and $(VAR) references
# to variables read before (or set in CMake beforehand, e.g. PORT). Comments
# and everything else (rules, conditionals) are ignored.
#
#   mk_read(FILE)                       defines each VAR as a CMake list
#   mk_sources(OUT OBJECTS DIRS)        the source of each object (foo.o ->
#                                       foo.cpp or foo.c, first match in DIRS,
#                                       like make's VPATH)
#   mk_flag_values(OUT FLAG FLAGS)      the values of FLAG in a list of flags,
#                                       e.g. the directories of "-I DIR"

function(mk_read FILE)
	# a changed source list re-runs CMake
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FILE}")
	file(READ "${FILE}" TEXT)
	string(REGEX REPLACE "\\\\\n" " " TEXT "${TEXT}")		# continuations
	string(REPLACE ";" "\\;" TEXT "${TEXT}")
	string(REPLACE "\n" ";" LINES "${TEXT}")
	foreach(LINE IN LISTS LINES)
		string(REGEX REPLACE "#.*$" "" LINE "${LINE}")
		if(NOT LINE MATCHES "^([A-Za-z_][A-Za-z0-9_]*)[ \t]*([+?:]?=)(.*)$")
			continue()
		endif()
		set(NAME "${CMAKE_MATCH_1}")
		set(OP "${CMAKE_MATCH_2}")
		set(VALUE "${CMAKE_MATCH_3}")
		# $(VAR) references
		while(VALUE MATCHES "\\$\\(([A-Za-z_][A-Za-z0-9_]*)\\)")
			set(REF "${CMAKE_MATCH_1}")
			list(JOIN ${REF} " " REFVALUE)
			string(REPLACE "$(${REF})" "${REFVALUE}" VALUE "${VALUE}")
		endwhile()
		string(STRIP "${VALUE}" VALUE)
		separate_arguments(VALUE UNIX_COMMAND "${VALUE}")
		if(OP STREQUAL "+=")
			list(APPEND ${NAME} ${VALUE})
		elseif(OP STREQUAL "?=")
			if(NOT DEFINED ${NAME})
				set(${NAME} ${VALUE})
			endif()
		else()
			set(${NAME} ${VALUE})
		endif()
		set(${NAME} "${${NAME}}" PARENT_SCOPE)
	endforeach()
endfunction()

function(mk_sources OUT OBJECTS DIRS)
	set(SOURCES)
	foreach(OBJECT IN LISTS OBJECTS)
		string(REGEX REPLACE "\\.o$" "" STEM "${OBJECT}")
		set(FOUND)
		foreach(DIR IN LISTS DIRS)
			foreach(EXT cpp c)
				if(NOT FOUND AND EXISTS "${DIR}/${STEM}.${EXT}")
					get_filename_component(FOUND "${DIR}/${STEM}.${EXT}" ABSOLUTE)
				endif()
			endforeach()
		endforeach()
		if(NOT FOUND)
			message(FATAL_ERROR "mk_sources: no source for ${OBJECT}")
		endif()
		list(APPEND SOURCES "${FOUND}")
	endforeach()
	set(${OUT} ${SOURCES} PARENT_SCOPE)
endfunction()

function(mk_flag_values OUT FLAG FLAGS)
	set(VALUES)
	set(NEXT FALSE)
	foreach(ITEM IN LISTS FLAGS)
		if(NEXT)
			get_filename_component(ITEM "${ITEM}" ABSOLUTE)
			list(APPEND VALUES "${ITEM}")
			set(NEXT FALSE)
		elseif(ITEM STREQUAL "${FLAG}")
			set(NEXT TRUE)
		elseif(ITEM MATCHES "^${FLAG}(.+)$")
			get_filename_component(VALUE "${CMAKE_MATCH_1}" ABSOLUTE)
			list(APPEND VALUES "${VALUE}")
		endif()
	endforeach()
	set(${OUT} ${VALUES} PARENT_SCOPE)
endfunction()
