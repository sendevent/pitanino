# Platform-independent music logic: song model, ABC/MIDI parsers, practice engine.
# Also built on the host for unit tests (test/host).
idf_component_register(
    SRCS "song.c" "abc.c" "midi.c" "practice.c" "notation.c" "history.c"
    INCLUDE_DIRS "include"
)
