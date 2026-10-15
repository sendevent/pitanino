# Small pure helpers of the screens; also built on the host for unit tests (test/host).
idf_component_register(
    SRCS "uiutil.c"
    INCLUDE_DIRS "include"
    REQUIRES music
)
