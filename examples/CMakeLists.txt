foreach(example flash make_usb_image list_drives)
    add_executable(example_${example} ${example}.cpp)
    target_link_libraries(example_${example} PRIVATE bootforge::core)
endforeach()
