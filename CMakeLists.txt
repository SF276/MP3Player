cmake_minimum_required(VERSION 3.14)
set(CMAKE_C_STANDARD 11)

set(ENVSDK $ENV{PLAYDATE_SDK_PATH})

if (NOT ${ENVSDK} STREQUAL "")
	# Convert path from Windows
	file(TO_CMAKE_PATH ${ENVSDK} SDK)
else()
	execute_process(
			COMMAND bash -c "egrep '^\\s*SDKRoot' $HOME/.Playdate/config"
			COMMAND head -n 1
			COMMAND cut -c9-
			OUTPUT_VARIABLE SDK
			OUTPUT_STRIP_TRAILING_WHITESPACE
	)
endif()

if (NOT EXISTS ${SDK})
	message(FATAL_ERROR "SDK Path not found; set ENV value PLAYDATE_SDK_PATH")
	return()
endif()

set(CMAKE_CONFIGURATION_TYPES "Debug;Release")
set(CMAKE_XCODE_GENERATE_SCHEME TRUE)

# Game Name Customization
set(PLAYDATE_GAME_NAME MP3Player)
set(PLAYDATE_GAME_DEVICE MP3Player_DEVICE)

project(${PLAYDATE_GAME_NAME} C ASM)

set(SOURCE_FILES
	src/main.c
	src/pd_globals.c
	src/id3.c
	src/library.c
	src/player.c
	src/ui_common.c
	src/ui_albums.c
	src/ui_tracks.c
	src/ui_playing.c
)

if (TOOLCHAIN STREQUAL "armgcc")
	add_executable(${PLAYDATE_GAME_DEVICE} ${SOURCE_FILES})
else()
	add_library(${PLAYDATE_GAME_NAME} SHARED ${SOURCE_FILES})
endif()

include(${SDK}/C_API/buildsupport/playdate_game.cmake)
