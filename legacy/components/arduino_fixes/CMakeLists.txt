idf_component_register(
    SRCS "dummy.c"
    INCLUDE_DIRS "."
)

# Disable stringop-truncation warnings for Arduino component
idf_build_set_property(COMPILE_OPTIONS "-Wno-error=stringop-truncation" APPEND)


