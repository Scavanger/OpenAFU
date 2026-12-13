# Writes a file's bytes as a C++ array: cmake -DIN=<file> -DOUT=<source> -DNAME=<symbol> -P embed_file.cmake
file(READ "${IN}" hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" bytes "${bytes}")
file(WRITE "${OUT}" "// Made by embed_file.cmake from ${IN}\nextern \"C\" const unsigned char ${NAME}[] = {\n${bytes}};\nextern \"C\" const unsigned int ${NAME}_size = sizeof ${NAME};\n")
