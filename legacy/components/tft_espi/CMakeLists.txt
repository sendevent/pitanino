idf_component_register(
    SRCS "tft_espi_wrapper.cpp"
    INCLUDE_DIRS "/home/denis/Arduino/libraries/TFT_eSPI" 
                 "/home/denis/Arduino/libraries/TFT_eSPI/Extensions"
    PRIV_INCLUDE_DIRS "/home/denis/Arduino/libraries/TFT_eSPI"
                      "/home/denis/Arduino/libraries/TFT_eSPI/Extensions"
    REQUIRES arduino-esp32
)

# Add TFT_eSPI source file (Touch.cpp is automatically included when TOUCH_CS is defined)
target_sources(${COMPONENT_LIB} PRIVATE
    "/home/denis/Arduino/libraries/TFT_eSPI/TFT_eSPI.cpp"
)

# Set compile options to suppress warnings (including #warning directives)
target_compile_options(${COMPONENT_LIB} PRIVATE 
    -Wno-unused-variable 
    -Wno-unused-but-set-variable
    -Wno-format
    -Wno-error
    -Wno-cpp
    -w
)
