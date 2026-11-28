add_library(devbridge STATIC
    src/devbridge.c
)

target_include_directories(devbridge PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

if(WIN32)
    target_link_libraries(devbridge PUBLIC ws2_32)
else()
    target_link_libraries(devbridge PUBLIC pthread)
endif()

# Installation rules
install(TARGETS devbridge
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)
install(DIRECTORY include/ DESTINATION include)
