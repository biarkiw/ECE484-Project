# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-src")
  file(MAKE_DIRECTORY "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-src")
endif()
file(MAKE_DIRECTORY
  "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-build"
  "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-subbuild/pico_extras-populate-prefix"
  "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-subbuild/pico_extras-populate-prefix/tmp"
  "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-subbuild/pico_extras-populate-prefix/src/pico_extras-populate-stamp"
  "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-subbuild/pico_extras-populate-prefix/src"
  "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-subbuild/pico_extras-populate-prefix/src/pico_extras-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-subbuild/pico_extras-populate-prefix/src/pico_extras-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/home/biarki/Documents/git-repos/ECE484-Project/Pico_dev/Pico2_Audio/build-arm-float/_deps/pico_extras-subbuild/pico_extras-populate-prefix/src/pico_extras-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
