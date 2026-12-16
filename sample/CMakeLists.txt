set(SAMPLE_NAMES
    stack_sample
)
#list_sample

foreach(sample_name ${SAMPLE_NAMES})
    add_executable(${sample_name} ${sample_name}.cpp)
    target_link_libraries(${sample_name} PRIVATE my_libcpp)
endforeach()