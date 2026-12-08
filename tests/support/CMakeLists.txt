# TSan owns strong allocation replacements. Windows DLLs resolve allocation in their own
# runtime; an executable's replacement cannot inject faults into a separate implementation.
# Behavior cases still run on both. Fault-injection cases require process-wide interposition.
if(ENABLE_TSAN OR (WIN32 AND BUILD_SHARED_LIBS))
    add_library(wiola_test_allocation_failure INTERFACE)

    target_compile_definitions(
        wiola_test_allocation_failure
        INTERFACE WIOLA_TEST_ALLOCATOR_REPLACEMENT=0
    )
else()
    # Replacement operators must be defined by each test process, not hidden behind a DSO.
    add_library(wiola_test_allocation_failure OBJECT allocation_failure.cpp)

    wiola_apply_build_controls(wiola_test_allocation_failure)

    target_compile_definitions(
        wiola_test_allocation_failure
        INTERFACE WIOLA_TEST_ALLOCATOR_REPLACEMENT=1
    )
endif()

target_include_directories(
    wiola_test_allocation_failure
    INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}"
)
