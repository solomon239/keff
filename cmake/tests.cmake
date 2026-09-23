function(keff_program name library)
    add_executable(${name} tests/${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE ${library})
endfunction()

keff_program(geometry_test keffcore)
keff_program(model_test keffcore)
keff_program(nuclide_probe keffcore)
keff_program(benchmark keffcore)
keff_program(transport_test keffcore)
keff_program(thermal_test keffcore)
keff_program(keff_case keffcore)
keff_program(performance_bench keffcore)
keff_program(ui_behavior keffapp)

add_test(NAME geometry COMMAND geometry_test)
add_test(NAME model COMMAND model_test)
add_test(NAME transport COMMAND transport_test)
add_test(NAME thermal COMMAND thermal_test)
find_program(XVFB_RUN xvfb-run)
set(GL_TEST_RUNNER "")
if(XVFB_RUN)
    set(GL_TEST_RUNNER ${XVFB_RUN} -a -s "-screen 0 1920x1080x24")
endif()

get_property(keff_tests DIRECTORY PROPERTY TESTS)
set_tests_properties(${keff_tests} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(XVFB_RUN)
    
endif()

if(NOT DEFINED ENV{KEFF_TEST_DATA})
    
endif()
