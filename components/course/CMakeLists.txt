# The course (piano from the very beginning): lessons and task checking; also built on
# the host for unit tests (test/host).
idf_component_register(
    SRCS "course.c"
    INCLUDE_DIRS "include"
    REQUIRES i18n
)
