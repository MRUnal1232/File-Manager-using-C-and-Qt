function(qfm_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE fmcore Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

qfm_add_test(tst_navigationcontroller)
qfm_add_test(tst_fileopsservice)
