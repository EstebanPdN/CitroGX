file(READ "${input}" binary HEX)
string(REGEX REPLACE "(..)" "0x\\1," bytes "${binary}")
file(WRITE "${output}" "alignas(4) static unsigned char quadShader[] = {${bytes}};\n")
